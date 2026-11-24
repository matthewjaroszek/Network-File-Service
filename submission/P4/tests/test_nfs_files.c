#include "nfs_files.h"

#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    nfs_client_files_t *files;
    nfs_error_t result;
} open_thread_arg_t;

static void *open_writer(void *argument) {
    open_thread_arg_t *arg = argument;
    arg->result = nfs_files_open(arg->files, 200, NFS_MODE_WRITE, "race");
    return NULL;
}

static void write_file(const char *path, const unsigned char *data,
                       size_t length) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    assert(fd != -1);
    size_t written = 0;
    while (written < length) {
        ssize_t result = write(fd, data + written, length - written);
        assert(result > 0);
        written += (size_t)result;
    }
    assert(close(fd) == 0);
}

static void expect_read(nfs_client_files_t *files, nfs_file_id_t id,
                        const unsigned char *expected, size_t length) {
    nfs_bytes_t result = {NULL, 0};
    assert(nfs_files_read(files, id, length + 8, &result) == NFS_SUCCESS);
    assert(result.length == length);
    if (length != 0) assert(memcmp(result.data, expected, length) == 0);
    free(result.data);
}

static void test_empty_list(nfs_file_service_t *service) {
    nfs_bytes_t list = {NULL, 0};
    assert(nfs_files_list(service, &list) == NFS_SUCCESS);
    assert(list.data == NULL);
    assert(list.length == 0);
}

static void assert_listing(nfs_file_service_t *service,
                           const char *const *expected_lines,
                           size_t line_count, size_t expected_length) {
    nfs_bytes_t list = {NULL, 0};
    assert(nfs_files_list(service, &list) == NFS_SUCCESS);
    assert(list.length == expected_length);

    int matched_lines[line_count];
    memset(matched_lines, 0, sizeof(matched_lines));
    size_t found = 0;
    size_t offset = 0;
    while (offset < list.length) {
        size_t end = offset;
        while (end < list.length && list.data[end] != '\n') end++;
        assert(end < list.length);

        int matched = 0;
        for (size_t i = 0; i < line_count; i++) {
            size_t expected_length = strlen(expected_lines[i]);
            if (end - offset + 1 == expected_length &&
                memcmp(list.data + offset, expected_lines[i],
                       expected_length) == 0) {
                assert(!matched_lines[i]);
                matched_lines[i] = 1;
                matched = 1;
                break;
            }
        }
        assert(matched);
        found++;
        offset = end + 1;
    }

    assert(found == line_count);
    free(list.data);
}

int main(void) {
    char directory[] = "/tmp/nfs-files-test-XXXXXX";
    assert(mkdtemp(directory) != NULL);

    char alpha_path[256];
    char present_path[256];
    char claim_path[256];
    char directory_path[256];
    assert(snprintf(alpha_path, sizeof(alpha_path), "%s/alpha", directory) > 0);
    assert(snprintf(present_path, sizeof(present_path), "%s/present", directory) > 0);
    assert(snprintf(claim_path, sizeof(claim_path), "%s/claim", directory) > 0);
    assert(snprintf(directory_path, sizeof(directory_path), "%s/not-a-file",
                    directory) > 0);

    nfs_file_service_t *service = nfs_file_service_create(directory);
    assert(service != NULL);
    test_empty_list(service);

    char foo_path[256];
    char bar_path[256];
    char baz_path[256];
    char quux_path[256];
    assert(snprintf(foo_path, sizeof(foo_path), "%s/foo", directory) > 0);
    assert(snprintf(bar_path, sizeof(bar_path), "%s/bar", directory) > 0);
    assert(snprintf(baz_path, sizeof(baz_path), "%s/baz", directory) > 0);
    assert(snprintf(quux_path, sizeof(quux_path), "%s/quux", directory) > 0);
    write_file(foo_path, (const unsigned char *)"f", 1);
    write_file(bar_path, (const unsigned char *)"b", 1);
    write_file(baz_path, (const unsigned char *)"z", 1);
    write_file(quux_path, (const unsigned char *)"q", 1);

    nfs_client_files_t *first = nfs_client_files_create(service);
    nfs_client_files_t *second = nfs_client_files_create(service);
    assert(first != NULL && second != NULL);

    const char *sample_lines[] = {"- foo\n", "r bar\n", "w baz\n", "- quux\n"};
    const char *closed_sample[] = {"- foo\n", "- bar\n", "- baz\n", "- quux\n"};
    const char *writer_sample[] = {"- foo\n", "- bar\n", "w baz\n", "- quux\n"};
    const char *readers_sample[] = {"- foo\n", "r bar\n", "w baz\n", "- quux\n"};
    assert(nfs_files_open(first, 50, NFS_MODE_READ, "bar") == NFS_SUCCESS);
    assert(nfs_files_open(first, 52, NFS_MODE_WRITE, "baz") == NFS_SUCCESS);
    assert_listing(service, sample_lines, 4, 25);
    assert(nfs_files_open(second, 51, NFS_MODE_READ, "bar") == NFS_SUCCESS);
    assert_listing(service, readers_sample, 4, 25);
    assert(nfs_files_close(first, 50) == NFS_SUCCESS);
    assert_listing(service, readers_sample, 4, 25);
    assert(nfs_files_close(second, 51) == NFS_SUCCESS);
    assert_listing(service, writer_sample, 4, 25);
    assert(nfs_files_close(first, 52) == NFS_SUCCESS);
    assert_listing(service, closed_sample, 4, 25);

    nfs_client_files_destroy(first);
    nfs_client_files_destroy(second);
    assert(unlink(foo_path) == 0);
    assert(unlink(bar_path) == 0);
    assert(unlink(baz_path) == 0);
    assert(unlink(quux_path) == 0);

    write_file(alpha_path, (const unsigned char *)"abcdef", 6);

    first = nfs_client_files_create(service);
    second = nfs_client_files_create(service);
    assert(first != NULL && second != NULL);

    assert(nfs_files_open(first, 1, NFS_MODE_READ, "alpha") == NFS_SUCCESS);
    assert(nfs_files_open(first, 1, NFS_MODE_READ, "alpha") == NFS_ERR_MESSAGE);
    assert(nfs_files_open(second, 2, NFS_MODE_READ, "alpha") == NFS_SUCCESS);
    assert(nfs_files_open(second, 3, NFS_MODE_WRITE, "alpha") ==
           NFS_ERR_OPEN_FOR_READING);

    nfs_bytes_t list = {NULL, 0};
    assert(nfs_files_list(service, &list) == NFS_SUCCESS);
    assert(list.length == 8);
    assert(memcmp(list.data, "r alpha\n", 8) == 0);
    free(list.data);

    nfs_bytes_t first_read = {NULL, 0};
    nfs_bytes_t second_read = {NULL, 0};
    assert(nfs_files_read(first, 1, 2, &first_read) == NFS_SUCCESS);
    assert(first_read.length == 2 && memcmp(first_read.data, "ab", 2) == 0);
    free(first_read.data);
    assert(nfs_files_read(second, 2, 3, &second_read) == NFS_SUCCESS);
    assert(second_read.length == 3 && memcmp(second_read.data, "abc", 3) == 0);
    free(second_read.data);
    expect_read(first, 1, (const unsigned char *)"cdef", 4);
    expect_read(second, 2, (const unsigned char *)"def", 3);
    assert(nfs_files_close(first, 1) == NFS_SUCCESS);
    assert(nfs_files_close(second, 2) == NFS_SUCCESS);
    assert(nfs_files_close(second, 2) == NFS_ERR_NOT_OPEN);

    assert(nfs_files_open(first, 4, NFS_MODE_WRITE, "created") == NFS_SUCCESS);
    assert(nfs_files_open(second, 5, NFS_MODE_READ, "created") ==
           NFS_ERR_OPEN_FOR_WRITING);
    const unsigned char binary[] = {'a', '|', '\0', 'b'};
    assert(nfs_files_write(first, 4, binary, sizeof(binary)) == NFS_SUCCESS);
    assert(nfs_files_read(first, 4, 1, &list) == NFS_ERR_NOT_OPEN);

    assert(nfs_files_list(service, &list) == NFS_SUCCESS);
    assert(list.length == 18);
    assert(memcmp(list.data, "w created\n- alpha\n", 18) == 0 ||
           memcmp(list.data, "- alpha\nw created\n", 18) == 0);
    free(list.data);

    assert(nfs_files_close(first, 4) == NFS_SUCCESS);
    assert(nfs_files_open(second, 6, NFS_MODE_READ, "created") == NFS_SUCCESS);
    nfs_bytes_t readback = {NULL, 0};
    assert(nfs_files_read(second, 6, sizeof(binary), &readback) == NFS_SUCCESS);
    assert(readback.length == sizeof(binary));
    assert(memcmp(readback.data, binary, sizeof(binary)) == 0);
    free(readback.data);
    expect_read(second, 6, NULL, 0);
    assert(nfs_files_close(second, 6) == NFS_SUCCESS);

    assert(nfs_files_open(first, 7, NFS_MODE_WRITE, "alpha") == NFS_SUCCESS);
    assert(nfs_files_open(second, 8, NFS_MODE_READ, "alpha") ==
           NFS_ERR_OPEN_FOR_WRITING);
    assert(nfs_files_write(first, 7, (const unsigned char *)"Z", 1) ==
           NFS_SUCCESS);
    assert(nfs_files_close(first, 7) == NFS_SUCCESS);
    assert(nfs_files_open(second, 9, NFS_MODE_READ, "alpha") == NFS_SUCCESS);
    expect_read(second, 9, (const unsigned char *)"Z", 1);
    assert(nfs_files_close(second, 9) == NFS_SUCCESS);

    assert(nfs_files_open(first, 10, NFS_MODE_READ, "missing") ==
           NFS_ERR_NOT_FOUND);
    assert(nfs_files_open(first, 10, NFS_MODE_WRITE, "missing") == NFS_SUCCESS);
    assert(nfs_files_close(first, 10) == NFS_SUCCESS);
    write_file(present_path, (const unsigned char *)"ok", 2);
    assert(nfs_files_open(first, 10, NFS_MODE_READ, "present") == NFS_SUCCESS);
    assert(nfs_files_close(first, 10) == NFS_SUCCESS);
    assert(nfs_files_open(first, 11, NFS_MODE_READ, "../outside") ==
           NFS_ERR_MESSAGE);
    assert(nfs_files_open(first, 12, NFS_MODE_READ, "sub/file") ==
           NFS_ERR_MESSAGE);
    assert(mkdir(directory_path, 0700) == 0);
    assert(nfs_files_open(first, 15, NFS_MODE_WRITE, "not-a-file") ==
           NFS_ERR_FILE);
    assert(nfs_files_open(first, 16, NFS_MODE_READ, "not-a-file") ==
           NFS_ERR_FILE);
    assert(rmdir(directory_path) == 0);

    assert(nfs_files_open(first, 13, NFS_MODE_WRITE, "claim") == NFS_SUCCESS);
    nfs_client_files_destroy(first);
    first = NULL;
    assert(nfs_files_open(second, 14, NFS_MODE_READ, "claim") == NFS_SUCCESS);
    assert(nfs_files_close(second, 14) == NFS_SUCCESS);

    nfs_client_files_t *racer_one = nfs_client_files_create(service);
    nfs_client_files_t *racer_two = nfs_client_files_create(service);
    assert(racer_one != NULL && racer_two != NULL);
    open_thread_arg_t args[] = {{racer_one, NFS_ERR_UNKNOWN},
                                {racer_two, NFS_ERR_UNKNOWN}};
    pthread_t threads[2];
    assert(pthread_create(&threads[0], NULL, open_writer, &args[0]) == 0);
    assert(pthread_create(&threads[1], NULL, open_writer, &args[1]) == 0);
    assert(pthread_join(threads[0], NULL) == 0);
    assert(pthread_join(threads[1], NULL) == 0);
    assert((args[0].result == NFS_SUCCESS &&
            args[1].result == NFS_ERR_OPEN_FOR_WRITING) ||
           (args[1].result == NFS_SUCCESS &&
            args[0].result == NFS_ERR_OPEN_FOR_WRITING));
    if (args[0].result == NFS_SUCCESS) {
        assert(nfs_files_close(racer_one, 200) == NFS_SUCCESS);
    } else {
        assert(nfs_files_close(racer_two, 200) == NFS_SUCCESS);
    }
    nfs_client_files_destroy(racer_one);
    nfs_client_files_destroy(racer_two);

    for (unsigned int i = 0; i < 40; i++) {
        char name[32];
        int length = snprintf(name, sizeof(name), "many-%u", i);
        assert(length > 0 && (size_t)length < sizeof(name));
        assert(nfs_files_open(second, 100 + i, NFS_MODE_WRITE, name) ==
               NFS_SUCCESS);
    }
    for (unsigned int i = 0; i < 40; i++) {
        assert(nfs_files_close(second, 100 + i) == NFS_SUCCESS);
    }

    nfs_client_files_destroy(second);
    nfs_file_service_destroy(service);

    assert(unlink(alpha_path) == 0);
    assert(unlink(present_path) == 0);
    assert(unlink(claim_path) == 0);
    char race_path[256];
    assert(snprintf(race_path, sizeof(race_path), "%s/race", directory) > 0);
    assert(unlink(race_path) == 0);
    char created_path[256];
    assert(snprintf(created_path, sizeof(created_path), "%s/created", directory) > 0);
    assert(unlink(created_path) == 0);
    char missing_path[256];
    assert(snprintf(missing_path, sizeof(missing_path), "%s/missing", directory) > 0);
    assert(unlink(missing_path) == 0);
    for (unsigned int i = 0; i < 40; i++) {
        char path[256];
        int length = snprintf(path, sizeof(path), "%s/many-%u", directory, i);
        assert(length > 0 && (size_t)length < sizeof(path));
        assert(unlink(path) == 0);
    }
    assert(rmdir(directory) == 0);
    puts("nfs_files tests passed");
    return 0;
}
