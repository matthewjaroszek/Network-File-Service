#include "nfs_server.h"
#include "nfs_client.h"
#include "nfs_files.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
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

static int create_listener(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) return -1;

    int reuse = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != -1) {
        goto fail;
    }

    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((unsigned short) port);

    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        goto fail;
    }

    if (listen(fd, SOMAXCONN) == -1) goto fail;

    int flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        goto fail;
    }

    return fd;

    fail : {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }
}