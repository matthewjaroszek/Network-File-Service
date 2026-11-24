#include "nfs_client.h"

#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int socket_fd;
    nfs_file_service_t *service;
    int result;
} client_thread_args_t;

static void *run_client_thread(void *argument) {
    client_thread_args_t *args = argument;
    args->result = nfs_client_run(args->socket_fd, args->service);
    return NULL;
}

static void write_all(int fd, const unsigned char *data, size_t length) {
    size_t sent = 0;
    while (sent < length) {
        ssize_t result = write(fd, data + sent, length - sent);
        assert(result > 0);
        sent += (size_t)result;
    }
}

static size_t read_to_eof(int fd, unsigned char *buffer, size_t capacity) {
    size_t length = 0;
    for (;;) {
        assert(length < capacity);
        ssize_t result = read(fd, buffer + length, capacity - length);
        if (result == 0) return length;
        assert(result > 0);
        length += (size_t)result;
    }
}

static void run_exchange(nfs_file_service_t *service,
                         const unsigned char *request, size_t request_length,
                         const unsigned char *expected, size_t expected_length,
                         int expected_result) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);

    client_thread_args_t args = {sockets[1], service, -99};
    pthread_t thread;
    assert(pthread_create(&thread, NULL, run_client_thread, &args) == 0);

    if (request_length != 0) write_all(sockets[0], request, request_length);
    assert(shutdown(sockets[0], SHUT_WR) == 0);

    unsigned char response[65536];
    size_t response_length = read_to_eof(sockets[0], response,
                                         sizeof(response));
    if (response_length != expected_length) {
        fprintf(stderr, "response length: %zu expected: %zu\n",
                response_length, expected_length);
        fwrite(response, 1, response_length, stderr);
        fputc('\n', stderr);
    }
    assert(response_length == expected_length);
    assert(memcmp(response, expected, expected_length) == 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(args.result == expected_result);
    close(sockets[0]);
}

static void test_command_dispatch(nfs_file_service_t *service,
                                  const char *path) {
    static const unsigned char request[] =
        "LI|"
        "OP|R|1|data|"
        "OP|R|1|data|"
        "RE|1|2|"
        "RE|1|99|"
        "RE|1|1|"
        "WR|1|1|X|"
        "CL|1|"
        "CL|1|"
        "OP|W|2|data|"
        "WR|2|5|A|\0B||"
        "CL|2|"
        "OP|R|3|data|"
        "RE|3|5|"
        "CL|3|";
    static const unsigned char expected[] =
        "TX|7|- data\n|"
        "OK|"
        "ER|01|"
        "TX|2|he|"
        "TX|3|llo|"
        "TX|0||"
        "ER|12|"
        "OK|"
        "ER|12|"
        "OK|"
        "OK|"
        "OK|"
        "OK|"
        "TX|5|A|\0B||"
        "OK|";

    run_exchange(service, request, sizeof(request) - 1,
                 expected, sizeof(expected) - 1, 0);

    int fd = open(path, O_RDONLY);
    assert(fd != -1);
    unsigned char body[5];
    assert(read(fd, body, sizeof(body)) == (ssize_t)sizeof(body));
    static const unsigned char expected_body[] = {'A', '|', '\0', 'B', '|'};
    assert(memcmp(body, expected_body, sizeof(body)) == 0);
    assert(close(fd) == 0);
}

static void test_malformed_disconnect(nfs_file_service_t *service) {
    static const unsigned char malformed[] = "ZZ|";
    static const unsigned char expected[] = "ER|01|";
    run_exchange(service, malformed, sizeof(malformed) - 1,
                 expected, sizeof(expected) - 1, -1);
}

static void test_disconnect_releases_claim(nfs_file_service_t *service) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    client_thread_args_t args = {sockets[1], service, -99};
    pthread_t thread;
    assert(pthread_create(&thread, NULL, run_client_thread, &args) == 0);

    static const unsigned char request[] = "OP|W|20|data|";
    static const unsigned char expected[] = "OK|";
    write_all(sockets[0], request, sizeof(request) - 1);

    unsigned char response[3];
    size_t total = 0;
    while (total < sizeof(response)) {
        ssize_t result = read(sockets[0], response + total,
                             sizeof(response) - total);
        assert(result > 0);
        total += (size_t)result;
    }
    assert(memcmp(response, expected, sizeof(expected) - 1) == 0);
    assert(shutdown(sockets[0], SHUT_WR) == 0);
    unsigned char extra;
    assert(read(sockets[0], &extra, 1) == 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(args.result == 0);
    close(sockets[0]);

    nfs_client_files_t *files = nfs_client_files_create(service);
    assert(files != NULL);
    assert(nfs_files_open(files, 21, NFS_MODE_READ, "data") == NFS_SUCCESS);
    assert(nfs_files_close(files, 21) == NFS_SUCCESS);
    nfs_client_files_destroy(files);
}

int main(void) {
    char directory[] = "/tmp/nfs-client-test-XXXXXX";
    assert(mkdtemp(directory) != NULL);
    char path[256];
    assert(snprintf(path, sizeof(path), "%s/data", directory) > 0);

    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    assert(fd != -1);
    write_all(fd, (const unsigned char *)"hello", 5);
    assert(close(fd) == 0);

    nfs_file_service_t *service = nfs_file_service_create(directory);
    assert(service != NULL);

    test_command_dispatch(service, path);
    test_malformed_disconnect(service);
    test_disconnect_releases_claim(service);

    nfs_file_service_destroy(service);
    assert(unlink(path) == 0);
    assert(rmdir(directory) == 0);
    puts("nfs_client tests passed");
    return 0;
}
