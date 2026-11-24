#include "nfs_server.h"
#include "nfs_client.h"
#include "nfs_files.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct nfs_worker {
    pthread_t thread;
    int socket_fd;
    int shutdown_fd;
    nfs_server_t *server;
    struct nfs_worker *next;
} nfs_worker_t;

struct nfs_server {
    struct pollfd *listeners;
    nfds_t listener_count;
    int running;
    nfs_file_service_t *service;
    pthread_mutex_t mutex;
    pthread_cond_t clients_done;
    nfs_worker_t *workers;
};

// Flag is only modified by signal handlers 
static volatile sig_atomic_t stop_requested = 0;

static void handle_stop(int signal_number) {
    (void)signal_number;
    stop_requested = 1;
}

static int create_listener(const struct addrinfo *address) {
    int sockfd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
    if (sockfd == -1) return -1;

    int reuse = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
        goto fail;
    }

    // Keep IPV4 and IPV6 addresses seperate
    if (address->ai_family == AF_INET6) {
        int ipv6_only = 1;
        if (setsockopt(sockfd, IPPROTO_IPV6, IPV6_V6ONLY, &ipv6_only, sizeof(ipv6_only)) == -1) {
            goto fail;
        }
    }

    if (bind(sockfd, address->ai_addr, address->ai_addrlen) == -1) {
        goto fail;
    }

    if (listen(sockfd, SOMAXCONN) == -1) goto fail;

    int flags = fcntl(sockfd, F_GETFL);
    if (flags == -1 || fcntl(sockfd, F_SETFL, flags | O_NONBLOCK) == -1) {
        goto fail;
    }

    return sockfd;

    fail : {
        int saved_errno = errno;
        close(sockfd);
        errno = saved_errno;
        return -1;
    }
}

static int create_listeners(nfs_server_t *server, int port) {
    char service[6];
    snprintf(service, sizeof(service), "%d", port);

    struct addrinfo hints = {0};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE | AI_NUMERICSERV;

    struct addrinfo *list;
    int error = getaddrinfo(NULL, service, &hints, &list);
    if (error != 0) {
        int saved_errno = errno;
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(error));
        
        switch (error) {
            case (EAI_SYSTEM) : errno = saved_errno; break;
            case (EAI_MEMORY) : errno = ENOMEM; break;
            case (EAI_AGAIN)  : errno = EAGAIN; break;
            default           : errno = EADDRNOTAVAIL;
        }

        return -1;
    }

    size_t count = 0;
    for (struct addrinfo *address = list; address != NULL; address = address->ai_next) {
        count++;
    }

    if (count == 0) {
        freeaddrinfo(list);
        errno = EADDRNOTAVAIL;
        return -1;
    }

    server->listeners = calloc(count, sizeof *server->listeners);
    if (server->listeners == NULL) {
        int saved_errno = errno;
        freeaddrinfo(list);
        errno = saved_errno;
        return -1;
    }

    int saved_errno = EADDRNOTAVAIL;
    for (struct addrinfo *address = list; address != NULL;
         address = address->ai_next) {
        int fd = create_listener(address);
        if (fd == -1) {
            saved_errno = errno;
            continue; /* One unsupported/busy family need not prevent another. */
        }

        server->listeners[server->listener_count].fd = fd;
        server->listeners[server->listener_count].events = POLLIN;
        server->listener_count++;
    }
    freeaddrinfo(list);

    if (server->listener_count == 0) {
        free(server->listeners);
        server->listeners = NULL;
        errno = saved_errno;
        return -1;
    }
    
    return 0;
}

static int close_listeners(nfs_server_t *server) {
    int saved_errno = 0;

    for (nfds_t i = 0; i < server->listener_count; i++) {
        if (close(server->listeners[i].fd) == -1 && saved_errno == 0) {
            saved_errno = errno;
        }
    }

    free(server->listeners);
    server->listeners = NULL;
    server->listener_count = 0;

    if (saved_errno != 0) {
        errno = saved_errno;
        return -1;
    }

    return 0;
}

static void *run_client(void *argument) {
    nfs_worker_t *worker = argument;
    nfs_server_t *server = worker->server;

    (void)nfs_client_run(worker->socket_fd, server->service);

    pthread_mutex_lock(&server->mutex);

    nfs_worker_t **entry = &server->workers;
    while (*entry != worker) {
        entry = &(*entry)->next;
    }

    *entry = worker->next;

    close(worker->shutdown_fd);
    free(worker);
    pthread_cond_signal(&server->clients_done);
    pthread_mutex_unlock(&server->mutex);

    return NULL;
}

static int start_client(nfs_server_t *server, int socket_fd, const pthread_attr_t *attributes) {
    int saved_errno;
    int flags = fcntl(socket_fd, F_GETFL);

    if (flags == -1 || fcntl(socket_fd, F_SETFL, flags & ~O_NONBLOCK) == -1) {
        saved_errno = errno;
        close(socket_fd);
        errno = saved_errno;
        return -1;
    }

    nfs_worker_t *worker = calloc (1, sizeof(*worker));
    if (worker == NULL) {
        saved_errno = errno;
        close(socket_fd);
        errno = saved_errno;
        return -1;
    }

    worker->shutdown_fd = dup(socket_fd);
    if (worker->shutdown_fd == -1) {
        saved_errno = errno;
        close(socket_fd);
        free(worker);
        errno = saved_errno;
        return -1;
    }

    worker->socket_fd = socket_fd;
    worker->server = server;

    pthread_mutex_lock(&server->mutex);
    worker->next = server->workers;
    server->workers = worker;

    int error = pthread_create(&worker->thread, attributes, run_client, worker);
    if (error != 0) {
        server->workers = worker->next;
    }
    pthread_mutex_unlock(&server->mutex);

    if (error != 0) {
        close(worker->shutdown_fd);
        close(socket_fd);
        free(worker);
        errno = error;
        return -1;
    }

    return 0;
}

static void stop_clients(nfs_server_t *server) {
    pthread_mutex_lock(&server->mutex);
    for (nfs_worker_t *worker = server->workers; worker != NULL; worker = worker->next) {
        (void)shutdown(worker->shutdown_fd, SHUT_RDWR);
    }

    while (server->workers != NULL) {
        pthread_cond_wait(&server->clients_done, &server->mutex);
    }

    pthread_mutex_unlock(&server->mutex);
}

nfs_server_t *nfs_server_create(nfsd_config_t *config) {
    //parse_args should already check for config conditinos rights?

    nfs_server_t *server = calloc(1, sizeof(*server));
    if (server == NULL) return NULL;

    int error = pthread_mutex_init(&server->mutex, NULL);
    if (error != 0) {
        free(server);
        errno = error;
        return NULL;
    }

    error = pthread_cond_init(&server->clients_done, NULL);
    if (error != 0) {
        pthread_mutex_destroy(&server->mutex);
        free(server);
        errno = error;
        return NULL;
    }

    server->service = nfs_file_service_create(config->directory);
    if (server->service == NULL) goto fail;

    if (create_listeners(server, config->port) == -1) goto fail;

    return server;

    fail : {
        int saved_errno = errno;
        if (server->service != NULL) {
            nfs_file_service_destroy(server->service);
        }

        pthread_cond_destroy(&server->clients_done);
        pthread_mutex_destroy(&server->mutex);
        free(server);
        errno = saved_errno;
        return NULL;
    }
}

int nfs_server_run(nfs_server_t *server) {
    if (server == NULL || server->listener_count == 0 || server->running) {
        errno = EINVAL;
        return -1;
    }

    pthread_attr_t attributes;
    int error = pthread_attr_init(&attributes);
    if (error != 0) {
        errno = error;
        return -1;
    }
    error = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    if (error != 0) {
        pthread_attr_destroy(&attributes);
        errno = error;
        return -1;
    }

    struct sigaction action = {0};
    struct sigaction old_int, old_term, old_pipe;
    int have_int = 0, have_term = 0, have_pipe = 0;
    int saved_errno = 0;

    stop_requested = 0;
    server->running = 1;
    action.sa_handler = handle_stop;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, &old_int) == -1) goto signal_fail;
    have_int = 1;

    if (sigaction(SIGTERM, &action, &old_term) == -1) goto signal_fail;
    have_term = 1;

    action.sa_handler = SIG_IGN;
    if (sigaction(SIGPIPE, &action, &old_pipe) == -1) goto signal_fail;
    have_pipe = 1;

    while (!stop_requested) {
        int ready = poll(server->listeners, server->listener_count, 200);
        if (ready == -1) {
            if (errno == EINTR) continue;
            saved_errno = errno;
            break;
        }

        if (stop_requested) break;
        if (ready == 0) continue;

        for (nfds_t i = 0; i < server->listener_count; i++) {
            if (stop_requested) break;
            struct pollfd *listener = &server->listeners[i];

            if (listener->revents & (POLLERR | POLLHUP | POLLNVAL)) {
                saved_errno = EIO;
                break;
            }

            if (!(listener->revents & POLLIN)) continue;

            struct sockaddr_storage remote;
            socklen_t remote_length = sizeof(remote);
            int socket_fd = accept(listener->fd, (struct sockaddr *)&remote, &remote_length);

            if (socket_fd == -1) {
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED) {
                    continue;
                }

                saved_errno = errno;
                break;
            }

            if (start_client(server, socket_fd, &attributes) == -1) {
                saved_errno = errno;
                break;
            }
        }
        if (saved_errno != 0) break;
    }

    goto cleanup;

    signal_fail : {
        saved_errno = errno;
    }

    cleanup : {
        if (close_listeners(server) == -1 && saved_errno == 0) {
            saved_errno = errno;
        }

        stop_clients(server);
        error = pthread_attr_destroy(&attributes);
        if (error != 0 && saved_errno == 0) saved_errno = error;

        if (have_pipe && sigaction(SIGPIPE, &old_pipe, NULL) == -1 && saved_errno == 0) {
            saved_errno = errno;
        }

        if (have_term && sigaction(SIGTERM, &old_term, NULL) == -1 && saved_errno == 0) {
            saved_errno = errno;
        }

        if (have_int && sigaction(SIGINT, &old_int, NULL) == -1 && saved_errno == 0) {
            saved_errno = errno;
        }

        server->running = 0;
        if (saved_errno != 0) {
            errno = saved_errno;
            return -1;
        }

        return 0;
    }
}

int nfs_server_destroy(nfs_server_t *server) {
    if (server == NULL) return 0;
    if (server->running) {
        errno = EBUSY;
        return -1;
    }

    int saved_errno = 0;
    if (close_listeners(server) == -1) {
        saved_errno = errno;
    }

    nfs_file_service_destroy(server->service);

    int error = pthread_cond_destroy(&server->clients_done);
    if (error != 0 && saved_errno == 0) saved_errno = error;
    error = pthread_mutex_destroy(&server->mutex);
    if (error != 0 && saved_errno == 0) saved_errno = error;
    free(server);

    if (saved_errno != 0) {
        errno = saved_errno;
        return -1;
    }

    return 0;
}




