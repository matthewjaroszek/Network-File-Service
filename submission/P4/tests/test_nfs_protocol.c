#include "nfs_protocol.h"

#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    int fd;
    const unsigned char *data;
    size_t length;
    size_t chunk_size;
} writer_args_t;

static void write_all(int fd, const unsigned char *data, size_t length) {
    size_t sent = 0;
    while (sent < length) {
        ssize_t result = write(fd, data + sent, length - sent);
        assert(result > 0);
        sent += (size_t)result;
    }
}

static void *write_chunks(void *argument) {
    writer_args_t *args = argument;
    size_t offset = 0;
    while (offset < args->length) {
        size_t chunk = args->length - offset;
        if (chunk > args->chunk_size) chunk = args->chunk_size;
        write_all(args->fd, args->data + offset, chunk);
        offset += chunk;
        struct timespec delay = {0, 1000000};
        nanosleep(&delay, NULL);
    }
    assert(shutdown(args->fd, SHUT_WR) == 0);
    return NULL;
}

static void feed_and_shutdown(int fd, const unsigned char *data, size_t length) {
    if (length != 0) write_all(fd, data, length);
    assert(shutdown(fd, SHUT_WR) == 0);
}

static nfs_receive_result_t receive_one(int fd, nfs_request_t *request) {
    nfs_reader_t *reader = nfs_reader_create(fd);
    assert(reader != NULL);
    nfs_receive_result_t result = nfs_receive_request(reader, request);
    nfs_reader_destroy(reader);
    return result;
}

static void test_pipeline_and_binary_write(void) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    static const unsigned char wire[] =
        "LI|OP|R|00042|file|CL|42|RE|42|0003|WR|9|4|a|\0b|";
    feed_and_shutdown(sockets[0], wire, sizeof(wire) - 1);

    nfs_reader_t *reader = nfs_reader_create(sockets[1]);
    assert(reader != NULL);
    nfs_request_t request;

    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_REQUEST);
    assert(request.kind == NFS_REQUEST_LIST);
    nfs_request_destroy(&request);

    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_REQUEST);
    assert(request.kind == NFS_REQUEST_OPEN);
    assert(request.mode == NFS_MODE_READ);
    assert(request.id == 42);
    assert(strcmp(request.name, "file") == 0);
    nfs_request_destroy(&request);

    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_REQUEST);
    assert(request.kind == NFS_REQUEST_CLOSE && request.id == 42);
    nfs_request_destroy(&request);

    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_REQUEST);
    assert(request.kind == NFS_REQUEST_READ && request.id == 42);
    assert(request.count == 3);
    nfs_request_destroy(&request);

    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_REQUEST);
    assert(request.kind == NFS_REQUEST_WRITE && request.id == 9);
    assert(request.count == 4 && request.body.length == 4);
    static const unsigned char expected[] = {'a', '|', '\0', 'b'};
    assert(memcmp(request.body.data, expected, sizeof(expected)) == 0);
    nfs_request_destroy(&request);

    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_EOF);
    nfs_reader_destroy(reader);
    close(sockets[0]);
    close(sockets[1]);
}

static void test_fragmented_and_large_requests(void) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    static const unsigned char fragmented[] = "OP|W|0007|frag|";
    writer_args_t fragment_args = {
        sockets[0], fragmented, sizeof(fragmented) - 1, 1
    };
    pthread_t writer;
    assert(pthread_create(&writer, NULL, write_chunks, &fragment_args) == 0);

    nfs_reader_t *reader = nfs_reader_create(sockets[1]);
    assert(reader != NULL);
    nfs_request_t request;
    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_REQUEST);
    assert(request.kind == NFS_REQUEST_OPEN);
    assert(request.mode == NFS_MODE_WRITE && request.id == 7);
    assert(strcmp(request.name, "frag") == 0);
    nfs_request_destroy(&request);
    assert(pthread_join(writer, NULL) == 0);
    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_EOF);
    nfs_reader_destroy(reader);
    close(sockets[0]);
    close(sockets[1]);

    size_t body_length = 20000;
    size_t wire_length = body_length + 32;
    unsigned char *wire = malloc(wire_length);
    assert(wire != NULL);
    int prefix_length = snprintf((char *)wire, wire_length, "WR|1|%zu|",
                                 body_length);
    assert(prefix_length > 0);
    for (size_t i = 0; i < body_length; i++) {
        wire[(size_t)prefix_length + i] = (unsigned char)(i % 251);
    }
    wire[(size_t)prefix_length + body_length] = '|';
    size_t actual_length = (size_t)prefix_length + body_length + 1;

    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    feed_and_shutdown(sockets[0], wire, actual_length);
    reader = nfs_reader_create(sockets[1]);
    assert(reader != NULL);
    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_REQUEST);
    assert(request.kind == NFS_REQUEST_WRITE);
    assert(request.body.length == body_length);
    assert(memcmp(request.body.data, wire + prefix_length, body_length) == 0);
    nfs_request_destroy(&request);
    assert(nfs_receive_request(reader, &request) == NFS_RECEIVE_EOF);
    nfs_reader_destroy(reader);
    close(sockets[0]);
    close(sockets[1]);
    free(wire);
}

static void expect_malformed(const unsigned char *wire, size_t length) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    feed_and_shutdown(sockets[0], wire, length);
    nfs_request_t request;
    assert(receive_one(sockets[1], &request) == NFS_RECEIVE_MALFORMED);
    nfs_request_destroy(&request);
    close(sockets[0]);
    close(sockets[1]);
}

static void test_invalid_and_truncated_requests(void) {
    static const unsigned char unknown[] = "XX|";
    static const unsigned char bad_command[] = "LIX|";
    static const unsigned char bad_mode[] = "OP|X|1|file|";
    static const unsigned char bad_id[] = "CL|1x|";
    static const unsigned char overflowing_id[] =
        "CL|18446744073709551616|";
    static const unsigned char overflowing_count[] =
        "RE|1|18446744073709551616|";
    static const unsigned char wrong_body_length[] = "WR|1|2|abc|";
    static const unsigned char missing_write_trailer[] = "WR|1|1|a";
    static const unsigned char partial_header[] = "OP|R|1";

    expect_malformed(unknown, sizeof(unknown) - 1);
    expect_malformed(bad_command, sizeof(bad_command) - 1);
    expect_malformed(bad_mode, sizeof(bad_mode) - 1);
    expect_malformed(bad_id, sizeof(bad_id) - 1);
    expect_malformed(overflowing_id, sizeof(overflowing_id) - 1);
    expect_malformed(overflowing_count, sizeof(overflowing_count) - 1);
    expect_malformed(wrong_body_length, sizeof(wrong_body_length) - 1);
    expect_malformed(missing_write_trailer, sizeof(missing_write_trailer) - 1);
    expect_malformed(partial_header, sizeof(partial_header) - 1);

    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    assert(shutdown(sockets[0], SHUT_WR) == 0);
    nfs_request_t request;
    assert(receive_one(sockets[1], &request) == NFS_RECEIVE_EOF);
    close(sockets[0]);
    close(sockets[1]);
}

static void expect_response(const nfs_response_t *response,
                            const unsigned char *expected, size_t length) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    assert(nfs_send_response(sockets[0], response) == 0);
    assert(shutdown(sockets[0], SHUT_WR) == 0);

    unsigned char *received = malloc(length + 1);
    assert(received != NULL);
    size_t total = 0;
    while (total < length + 1) {
        ssize_t result = read(sockets[1], received + total, length + 1 - total);
        if (result == 0) break;
        assert(result > 0);
        total += (size_t)result;
    }
    assert(total == length);
    assert(memcmp(received, expected, length) == 0);
    free(received);
    close(sockets[0]);
    close(sockets[1]);
}

static void test_response_encoding(void) {
    nfs_response_t response = {0};
    response.kind = NFS_RESPONSE_OK;
    expect_response(&response, (const unsigned char *)"OK|", 3);

    response.kind = NFS_RESPONSE_ERROR;
    response.error = NFS_ERR_MESSAGE;
    expect_response(&response, (const unsigned char *)"ER|01|", 6);

    response.error = NFS_ERR_NOT_FOUND;
    expect_response(&response, (const unsigned char *)"ER|11|", 6);

    response.kind = NFS_RESPONSE_TEXT;
    response.body.data = NULL;
    response.body.length = 0;
    expect_response(&response, (const unsigned char *)"TX|0||", 6);

    static unsigned char body[] = {'x', '|', '\0', 'y'};
    static const unsigned char wire[] = {'T', 'X', '|', '4', '|',
                                         'x', '|', '\0', 'y', '|'};
    response.body.data = body;
    response.body.length = sizeof(body);
    expect_response(&response, wire, sizeof(wire));

    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    close(sockets[1]);
    response.kind = NFS_RESPONSE_OK;
    assert(nfs_send_response(sockets[0], &response) == -1);
    close(sockets[0]);
}

int main(void) {
    test_pipeline_and_binary_write();
    test_fragmented_and_large_requests();
    test_invalid_and_truncated_requests();
    test_response_encoding();
    puts("nfs_protocol tests passed");
    return 0;
}
