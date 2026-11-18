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
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != -1) {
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
        fprintf(stderr, "getaddringo: %s\n", gai_strerror(error));
        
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











