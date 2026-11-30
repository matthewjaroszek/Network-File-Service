#include "nfs_files.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct nfs_open_claim {
    char *name;
    size_t readers;
    int writer;
    struct nfs_open_claim *next;
} nfs_open_claim_t;

typedef struct {
    nfs_file_id_t id;
    int fd;
    nfs_mode_t mode;
    char *name;
} nfs_client_file_t;

struct nfs_file_service {
    int directory_fd;
    pthread_mutex_t mutex;
    nfs_open_claim_t *claims;
};

struct nfs_client_files {
    nfs_file_service_t *service;
    nfs_client_file_t *entries;
    size_t count;
    size_t capacity;
};

static nfs_open_claim_t **find_claim_link(nfs_file_service_t *service,
                                           const char *name) {
    nfs_open_claim_t **link = &service->claims;
    while (*link != NULL && strcmp((*link)->name, name) != 0) {
        link = &(*link)->next;
    }
    return link;
}

static nfs_client_file_t *find_client_file(nfs_client_files_t *files,
                                            nfs_file_id_t id) {
    for (size_t i = 0; i < files->count; i++) {
        if (files->entries[i].id == id) return &files->entries[i];
    }
    return NULL;
}

static int valid_name(const char *name) {
    return name != NULL && name[0] != '\0' &&
           strcmp(name, ".") != 0 && strcmp(name, "..") != 0 &&
           strchr(name, '/') == NULL && strchr(name, '\\') == NULL;
}

static int ensure_client_capacity(nfs_client_files_t *files) {
    if (files->count < files->capacity) return 0;

    size_t capacity = files->capacity == 0 ? 8 : files->capacity * 2;
    if (capacity < files->capacity ||
        capacity > SIZE_MAX / sizeof(*files->entries)) {
        errno = ENOMEM;
        return -1;
    }

    nfs_client_file_t *entries =
        realloc(files->entries, capacity * sizeof(*entries));
    if (entries == NULL) return -1;

    files->entries = entries;
    files->capacity = capacity;
    return 0;
}

static void release_claim_locked(nfs_file_service_t *service,
                                 const char *name, nfs_mode_t mode) {
    nfs_open_claim_t **link = find_claim_link(service, name);
    nfs_open_claim_t *claim = *link;
    if (claim == NULL) return;

    if (mode == NFS_MODE_READ) {
        if (claim->readers != 0) claim->readers--;
    } else {
        claim->writer = 0;
    }

    if (claim->readers == 0 && !claim->writer) {
        *link = claim->next;
        free(claim->name);
        free(claim);
    }
}

static int open_for_write(nfs_file_service_t *service, const char *name,
                          int *created) {
    int fd = openat(service->directory_fd, name,
                    O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW |
                        O_NONBLOCK,
                    0666);
    if (fd != -1) {
        *created = 1;
        return fd;
    }

    if (errno != EEXIST) return -1;

    fd = openat(service->directory_fd, name,
                O_WRONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd != -1) *created = 0;
    return fd;
}

static void remove_created_file(nfs_file_service_t *service, const char *name,
                                int fd) {
    struct stat opened, current;
    if (fstat(fd, &opened) == 0 &&
        fstatat(service->directory_fd, name, &current,
                AT_SYMLINK_NOFOLLOW) == 0 &&
        opened.st_dev == current.st_dev && opened.st_ino == current.st_ino) {
        (void)unlinkat(service->directory_fd, name, 0);
    }
}

static int append_bytes(nfs_bytes_t *buffer, size_t *capacity,
                        const void *bytes, size_t length) {
    if (length > SIZE_MAX - buffer->length) {
        errno = ENOMEM;
        return -1;
    }

    size_t required = buffer->length + length;
    if (required > *capacity) {
        size_t next = *capacity == 0 ? 256 : *capacity;
        while (next < required) {
            if (next > SIZE_MAX / 2) {
                next = required;
                break;
            }
            next *= 2;
        }

        unsigned char *data = realloc(buffer->data, next);
        if (data == NULL) return -1;
        buffer->data = data;
        *capacity = next;
    }

    if (length != 0) {
        memcpy(buffer->data + buffer->length, bytes, length);
        buffer->length = required;
    }
    return 0;
}

nfs_file_service_t *nfs_file_service_create(const char *directory) {
    if (directory == NULL || directory[0] == '\0') {
        errno = EINVAL;
        return NULL;
    }

    if (mkdir(directory, 0755) == -1 && errno != EEXIST) {
        return NULL;
    }

    int directory_fd = open(directory, O_RDONLY | O_CLOEXEC);
    if (directory_fd == -1) return NULL;

    struct stat status;
    if (fstat(directory_fd, &status) == -1) {
        int saved_errno = errno;
        close(directory_fd);
        errno = saved_errno;
        return NULL;
    }
    if (!S_ISDIR(status.st_mode)) {
        close(directory_fd);
        errno = ENOTDIR;
        return NULL;
    }

    nfs_file_service_t *service = calloc(1, sizeof(*service));
    if (service == NULL) {
        int saved_errno = errno;
        close(directory_fd);
        errno = saved_errno;
        return NULL;
    }

    int error = pthread_mutex_init(&service->mutex, NULL);
    if (error != 0) {
        close(directory_fd);
        free(service);
        errno = error;
        return NULL;
    }

    service->directory_fd = directory_fd;
    return service;
}

void nfs_file_service_destroy(nfs_file_service_t *service) {
    if (service == NULL) return;

    nfs_open_claim_t *claim = service->claims;
    while (claim != NULL) {
        nfs_open_claim_t *next = claim->next;
        free(claim->name);
        free(claim);
        claim = next;
    }

    close(service->directory_fd);
    pthread_mutex_destroy(&service->mutex);
    free(service);
}

nfs_client_files_t *nfs_client_files_create(nfs_file_service_t *service) {
    if (service == NULL) {
        errno = EINVAL;
        return NULL;
    }

    nfs_client_files_t *files = calloc(1, sizeof(*files));
    if (files == NULL) return NULL;
    files->service = service;
    return files;
}

void nfs_client_files_destroy(nfs_client_files_t *files) {
    if (files == NULL) return;

    for (size_t i = 0; i < files->count; i++) {
        nfs_client_file_t *entry = &files->entries[i];
        close(entry->fd);
        pthread_mutex_lock(&files->service->mutex);
        release_claim_locked(files->service, entry->name, entry->mode);
        pthread_mutex_unlock(&files->service->mutex);
        free(entry->name);
    }

    free(files->entries);
    free(files);
}

nfs_error_t nfs_files_list(nfs_file_service_t *service, nfs_bytes_t *out) {
    if (out == NULL) return NFS_ERR_UNKNOWN;
    out->data = NULL;
    out->length = 0;
    if (service == NULL) return NFS_ERR_UNKNOWN;

    int directory_fd = openat(service->directory_fd, ".",
                              O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory_fd == -1) return NFS_ERR_FILE;

    DIR *directory = fdopendir(directory_fd);
    if (directory == NULL) {
        int saved_errno = errno;
        close(directory_fd);
        errno = saved_errno;
        return NFS_ERR_FILE;
    }

    nfs_bytes_t result = {NULL, 0};
    size_t capacity = 0;
    nfs_error_t error = NFS_SUCCESS;
    pthread_mutex_lock(&service->mutex);

    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(directory);
        if (entry == NULL) {
            if (errno != 0) error = NFS_ERR_FILE;
            break;
        }
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        struct stat status;
        if (fstatat(service->directory_fd, entry->d_name, &status,
                    AT_SYMLINK_NOFOLLOW) == -1) {
            if (errno == ENOENT) continue;
            error = NFS_ERR_FILE;
            break;
        }
        if (!S_ISREG(status.st_mode)) continue;

        nfs_open_claim_t *claim = *find_claim_link(service, entry->d_name);
        unsigned char state = '-';
        if (claim != NULL) {
            if (claim->writer) state = 'w';
            else if (claim->readers != 0) state = 'r';
        }

        size_t name_length = strlen(entry->d_name);
        unsigned char space = ' ';
        unsigned char newline = '\n';
        if (append_bytes(&result, &capacity, &state, 1) == -1 ||
            append_bytes(&result, &capacity, &space, 1) == -1 ||
            append_bytes(&result, &capacity, entry->d_name, name_length) == -1 ||
            append_bytes(&result, &capacity, &newline, 1) == -1) {
            error = NFS_ERR_UNKNOWN;
            break;
        }
    }

    pthread_mutex_unlock(&service->mutex);
    if (closedir(directory) == -1 && error == NFS_SUCCESS) {
        error = NFS_ERR_FILE;
    }

    if (error != NFS_SUCCESS) {
        free(result.data);
        return error;
    }

    *out = result;
    return NFS_SUCCESS;
}

nfs_error_t nfs_files_open(nfs_client_files_t *files, nfs_file_id_t id,
                           nfs_mode_t mode, const char *name) {
    if (files == NULL || files->service == NULL) return NFS_ERR_UNKNOWN;
    if ((mode != NFS_MODE_READ && mode != NFS_MODE_WRITE) ||
        !valid_name(name) || find_client_file(files, id) != NULL) {
        return NFS_ERR_MESSAGE;
    }
    if (ensure_client_capacity(files) == -1) return NFS_ERR_UNKNOWN;

    char *client_name = strdup(name);
    if (client_name == NULL) return NFS_ERR_UNKNOWN;

    nfs_file_service_t *service = files->service;
    pthread_mutex_lock(&service->mutex);

    nfs_open_claim_t **claim_link = find_claim_link(service, name);
    nfs_open_claim_t *claim = *claim_link;
    if (claim != NULL) {
        if (mode == NFS_MODE_READ && claim->writer) {
            pthread_mutex_unlock(&service->mutex);
            free(client_name);
            return NFS_ERR_OPEN_FOR_WRITING;
        }
        if (mode == NFS_MODE_WRITE && claim->readers != 0) {
            pthread_mutex_unlock(&service->mutex);
            free(client_name);
            return NFS_ERR_OPEN_FOR_READING;
        }
        if (mode == NFS_MODE_WRITE && claim->writer) {
            pthread_mutex_unlock(&service->mutex);
            free(client_name);
            return NFS_ERR_OPEN_FOR_WRITING;
        }
    } else {
        claim = calloc(1, sizeof(*claim));
        if (claim == NULL) {
            pthread_mutex_unlock(&service->mutex);
            free(client_name);
            return NFS_ERR_UNKNOWN;
        }
        claim->name = strdup(name);
        if (claim->name == NULL) {
            free(claim);
            pthread_mutex_unlock(&service->mutex);
            free(client_name);
            return NFS_ERR_UNKNOWN;
        }
        claim->next = service->claims;
        service->claims = claim;
    }

    if (mode == NFS_MODE_READ) {
        if (claim->readers == SIZE_MAX) {
            pthread_mutex_unlock(&service->mutex);
            free(client_name);
            return NFS_ERR_UNKNOWN;
        }
        claim->readers++;
    } else {
        claim->writer = 1;
    }

    int created = 0;
    int fd = mode == NFS_MODE_READ
                 ? openat(service->directory_fd, name,
                          O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)
                 : open_for_write(service, name, &created);
    if (fd == -1) {
        int saved_errno = errno;
        release_claim_locked(service, name, mode);
        pthread_mutex_unlock(&service->mutex);
        free(client_name);
        errno = saved_errno;
        return mode == NFS_MODE_READ && saved_errno == ENOENT
                   ? NFS_ERR_NOT_FOUND
                   : NFS_ERR_FILE;
    }

    struct stat status;
    if (fstat(fd, &status) == -1) {
        int saved_errno = errno;
        if (created) remove_created_file(service, name, fd);
        close(fd);
        release_claim_locked(service, name, mode);
        pthread_mutex_unlock(&service->mutex);
        free(client_name);
        errno = saved_errno;
        return NFS_ERR_FILE;
    }
    if (!S_ISREG(status.st_mode)) {
        if (created) remove_created_file(service, name, fd);
        close(fd);
        release_claim_locked(service, name, mode);
        pthread_mutex_unlock(&service->mutex);
        free(client_name);
        errno = EINVAL;
        return NFS_ERR_FILE;
    }

    if (mode == NFS_MODE_WRITE && ftruncate(fd, 0) == -1) {
        int saved_errno = errno;
        if (created) remove_created_file(service, name, fd);
        close(fd);
        release_claim_locked(service, name, mode);
        pthread_mutex_unlock(&service->mutex);
        free(client_name);
        errno = saved_errno;
        return NFS_ERR_FILE;
    }

    pthread_mutex_unlock(&service->mutex);
    files->entries[files->count++] =
        (nfs_client_file_t){id, fd, mode, client_name};
    return NFS_SUCCESS;
}

nfs_error_t nfs_files_close(nfs_client_files_t *files, nfs_file_id_t id) {
    if (files == NULL || files->service == NULL) return NFS_ERR_UNKNOWN;

    size_t index = 0;
    while (index < files->count && files->entries[index].id != id) index++;
    if (index == files->count) return NFS_ERR_NOT_OPEN;

    nfs_client_file_t entry = files->entries[index];
    files->count--;
    if (index != files->count) files->entries[index] = files->entries[files->count];

    int close_result = close(entry.fd);
    int saved_errno = errno;
    pthread_mutex_lock(&files->service->mutex);
    release_claim_locked(files->service, entry.name, entry.mode);
    pthread_mutex_unlock(&files->service->mutex);
    free(entry.name);

    if (close_result == -1) {
        errno = saved_errno;
        return NFS_ERR_FILE;
    }
    return NFS_SUCCESS;
}

nfs_error_t nfs_files_read(nfs_client_files_t *files, nfs_file_id_t id,
                           size_t count, nfs_bytes_t *out) {
    if (out == NULL) return NFS_ERR_UNKNOWN;
    out->data = NULL;
    out->length = 0;
    if (files == NULL || files->service == NULL) return NFS_ERR_UNKNOWN;

    nfs_client_file_t *entry = find_client_file(files, id);
    if (entry == NULL || entry->mode != NFS_MODE_READ) return NFS_ERR_NOT_OPEN;
    if (count == 0) return NFS_SUCCESS;

    unsigned char *data = malloc(count);
    if (data == NULL) return NFS_ERR_UNKNOWN;

    size_t total = 0;
    while (total < count) {
        size_t remaining = count - total;
        size_t chunk = remaining;
        if (chunk > (size_t)SSIZE_MAX) chunk = (size_t)SSIZE_MAX;

        ssize_t result = read(entry->fd, data + total, chunk);
        if (result > 0) {
            total += (size_t)result;
        } else if (result == 0) {
            break;
        } else if (errno != EINTR) {
            int saved_errno = errno;
            free(data);
            errno = saved_errno;
            return NFS_ERR_FILE;
        }
    }

    if (total == 0) {
        free(data);
        return NFS_SUCCESS;
    }

    out->data = data;
    out->length = total;
    return NFS_SUCCESS;
}

nfs_error_t nfs_files_write(nfs_client_files_t *files, nfs_file_id_t id,
                            const unsigned char *data, size_t count) {
    if (files == NULL || files->service == NULL) return NFS_ERR_UNKNOWN;
    if (count != 0 && data == NULL) return NFS_ERR_MESSAGE;

    nfs_client_file_t *entry = find_client_file(files, id);
    if (entry == NULL || entry->mode != NFS_MODE_WRITE) return NFS_ERR_NOT_OPEN;

    size_t total = 0;
    while (total < count) {
        size_t remaining = count - total;
        size_t chunk = remaining;
        if (chunk > (size_t)SSIZE_MAX) chunk = (size_t)SSIZE_MAX;

        ssize_t result = write(entry->fd, data + total, chunk);
        if (result > 0) {
            total += (size_t)result;
        } else if (result == -1 && errno == EINTR) {
            continue;
        } else {
            if (result == 0) errno = EIO;
            return NFS_ERR_FILE;
        }
    }

    return NFS_SUCCESS;
}
