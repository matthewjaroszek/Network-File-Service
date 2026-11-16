#include "nfs_server.h"
#include "nfs_client.h"
#include "nfs_files.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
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
    int listener;
    int running;
    nfs_file_service_t *service;
    pthread_mutex_t mutex;
    pthread_cond_t clients_done;
    nfs_worker_t *workers;
};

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

