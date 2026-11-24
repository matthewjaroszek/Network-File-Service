#include "nfs_protocol.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

struct nfs_reader {
    int socket_fd;
    unsigned char *buffer;
    size_t length;
    size_t capacity;
};

typedef enum {
    PARSE_NEED_MORE,
    PARSE_COMPLETE,
    PARSE_INVALID,
    PARSE_OUT_OF_MEMORY
} parse_result_t;

static int find_field_end(const unsigned char *data, size_t length,
                          size_t start, size_t *end) {
    for (size_t i = start; i < length; i++) {
        if (data[i] == '|') {
            *end = i;
            return 1;
        }
    }
    return 0;
}

static int parse_decimal(const unsigned char *data, size_t length,
                         uintmax_t maximum, uintmax_t *value) {
    if (length == 0) return 0;

    uintmax_t result = 0;
    for (size_t i = 0; i < length; i++) {
        if (data[i] < '0' || data[i] > '9') return 0;
        uintmax_t digit = (uintmax_t)(data[i] - '0');
        if (result > (maximum - digit) / 10) return 0;
        result = result * 10 + digit;
    }

    *value = result;
    return 1;
}

static int field_equals(const unsigned char *data, size_t length,
                        const char *expected) {
    size_t expected_length = strlen(expected);
    return length == expected_length &&
           memcmp(data, expected, expected_length) == 0;
}

static parse_result_t parse_request(const unsigned char *data, size_t length,
                                    nfs_request_t *out, size_t *consumed) {
    size_t end;
    if (!find_field_end(data, length, 0, &end)) return PARSE_NEED_MORE;
    if (end != 2) return PARSE_INVALID;

    size_t position = end + 1;
    if (field_equals(data, end, "LI")) {
        out->kind = NFS_REQUEST_LIST;
        *consumed = end + 1;
        return PARSE_COMPLETE;
    }

    if (field_equals(data, end, "OP")) {
        if (!find_field_end(data, length, position, &end)) {
            return PARSE_NEED_MORE;
        }
        if (end - position != 1 ||
            (data[position] != NFS_MODE_READ &&
             data[position] != NFS_MODE_WRITE)) {
            return PARSE_INVALID;
        }
        out->mode = (nfs_mode_t)data[position];
        position = end + 1;

        if (!find_field_end(data, length, position, &end)) {
            return PARSE_NEED_MORE;
        }
        uintmax_t id;
        if (!parse_decimal(data + position, end - position, UINTMAX_MAX, &id)) {
            return PARSE_INVALID;
        }
        out->id = (nfs_file_id_t)id;
        position = end + 1;

        if (!find_field_end(data, length, position, &end)) {
            return PARSE_NEED_MORE;
        }
        size_t name_length = end - position;
        if (name_length == 0 || name_length == SIZE_MAX ||
            memchr(data + position, '\0', name_length) != NULL) {
            return PARSE_INVALID;
        }
        out->name = malloc(name_length + 1);
        if (out->name == NULL) return PARSE_OUT_OF_MEMORY;
        memcpy(out->name, data + position, name_length);
        out->name[name_length] = '\0';
        out->kind = NFS_REQUEST_OPEN;
        *consumed = end + 1;
        return PARSE_COMPLETE;
    }

    if (field_equals(data, end, "CL") ||
        field_equals(data, end, "RE") ||
        field_equals(data, end, "WR")) {
        int is_close = field_equals(data, end, "CL");
        int is_read = field_equals(data, end, "RE");
        uintmax_t id;

        if (!find_field_end(data, length, position, &end)) {
            return PARSE_NEED_MORE;
        }
        if (!parse_decimal(data + position, end - position, UINTMAX_MAX, &id)) {
            return PARSE_INVALID;
        }
        out->id = (nfs_file_id_t)id;

        if (is_close) {
            out->kind = NFS_REQUEST_CLOSE;
            *consumed = end + 1;
            return PARSE_COMPLETE;
        }

        position = end + 1;
        if (!find_field_end(data, length, position, &end)) {
            return PARSE_NEED_MORE;
        }
        uintmax_t count;
        if (!parse_decimal(data + position, end - position,
                           (uintmax_t)SIZE_MAX, &count)) {
            return PARSE_INVALID;
        }
        out->count = (size_t)count;
        position = end + 1;

        if (is_read) {
            out->kind = NFS_REQUEST_READ;
            *consumed = end + 1;
            return PARSE_COMPLETE;
        }

        if (position == SIZE_MAX ||
            out->count > SIZE_MAX - position - 1) {
            return PARSE_INVALID;
        }
        size_t trailer = position + out->count;
        if (trailer >= length) return PARSE_NEED_MORE;
        if (data[trailer] != '|') return PARSE_INVALID;

        if (out->count != 0) {
            out->body.data = malloc(out->count);
            if (out->body.data == NULL) return PARSE_OUT_OF_MEMORY;
            memcpy(out->body.data, data + position, out->count);
        }
        out->body.length = out->count;
        out->kind = NFS_REQUEST_WRITE;
        *consumed = trailer + 1;
        return PARSE_COMPLETE;
    }

    return PARSE_INVALID;
}

static int grow_reader_buffer(nfs_reader_t *reader) {
    if (reader->capacity > SIZE_MAX / 2) {
        errno = ENOMEM;
        return -1;
    }

    size_t capacity = reader->capacity == 0 ? 4096 : reader->capacity * 2;
    unsigned char *buffer = realloc(reader->buffer, capacity);
    if (buffer == NULL) return -1;

    reader->buffer = buffer;
    reader->capacity = capacity;
    return 0;
}

nfs_reader_t *nfs_reader_create(int socket_fd) {
    nfs_reader_t *reader = calloc(1, sizeof(*reader));
    if (reader == NULL) return NULL;
    reader->socket_fd = socket_fd;
    return reader;
}

void nfs_reader_destroy(nfs_reader_t *reader) {
    if (reader == NULL) return;
    free(reader->buffer);
    free(reader);
}

nfs_receive_result_t nfs_receive_request(nfs_reader_t *reader,
                                         nfs_request_t *out) {
    if (reader == NULL || out == NULL) {
        errno = EINVAL;
        return NFS_RECEIVE_IO_ERROR;
    }
    memset(out, 0, sizeof(*out));

    for (;;) {
        size_t consumed = 0;
        parse_result_t parsed =
            parse_request(reader->buffer, reader->length, out, &consumed);
        if (parsed == PARSE_COMPLETE) {
            reader->length -= consumed;
            if (reader->length != 0) {
                memmove(reader->buffer, reader->buffer + consumed,
                        reader->length);
            }
            return NFS_RECEIVE_REQUEST;
        }
        if (parsed == PARSE_INVALID) return NFS_RECEIVE_MALFORMED;
        if (parsed == PARSE_OUT_OF_MEMORY) return NFS_RECEIVE_NO_MEMORY;

        if (reader->capacity == reader->length &&
            grow_reader_buffer(reader) == -1) {
            return NFS_RECEIVE_NO_MEMORY;
        }

        size_t available = reader->capacity - reader->length;
        if (available > (size_t)SSIZE_MAX) available = (size_t)SSIZE_MAX;
        ssize_t received = recv(reader->socket_fd,
                                reader->buffer + reader->length, available, 0);
        if (received > 0) {
            reader->length += (size_t)received;
            continue;
        }
        if (received == 0) {
            return reader->length == 0 ? NFS_RECEIVE_EOF
                                       : NFS_RECEIVE_MALFORMED;
        }
        if (errno == EINTR) continue;
        return NFS_RECEIVE_IO_ERROR;
    }
}

void nfs_request_destroy(nfs_request_t *request) {
    if (request == NULL) return;
    free(request->name);
    free(request->body.data);
    memset(request, 0, sizeof(*request));
}

static int send_all(int socket_fd, const unsigned char *data, size_t length) {
    size_t sent = 0;
    while (sent < length) {
        size_t remaining = length - sent;
        if (remaining > (size_t)SSIZE_MAX) remaining = (size_t)SSIZE_MAX;
        int flags = 0;
#ifdef MSG_NOSIGNAL
        flags = MSG_NOSIGNAL;
#endif
        ssize_t result = send(socket_fd, data + sent, remaining, flags);
        if (result > 0) {
            sent += (size_t)result;
        } else if (result == -1 && errno == EINTR) {
            continue;
        } else {
            if (result == 0) errno = EPIPE;
            return -1;
        }
    }
    return 0;
}

int nfs_send_response(int socket_fd, const nfs_response_t *response) {
    if (response == NULL) {
        errno = EINVAL;
        return -1;
    }

    char header[64];
    int header_length;
    switch (response->kind) {
        case NFS_RESPONSE_OK:
            return send_all(socket_fd, (const unsigned char *)"OK|", 3);
        case NFS_RESPONSE_ERROR: {
            unsigned int code = response->error >= NFS_ERR_UNKNOWN &&
                                        response->error <= NFS_ERR_OPEN_FOR_WRITING
                                    ? (unsigned int)response->error
                                    : (unsigned int)NFS_ERR_UNKNOWN;
            header_length = snprintf(header, sizeof(header), "ER|%02u|", code);
            if (header_length < 0 || (size_t)header_length >= sizeof(header)) {
                errno = EINVAL;
                return -1;
            }
            return send_all(socket_fd, (const unsigned char *)header,
                            (size_t)header_length);
        }
        case NFS_RESPONSE_TEXT:
            if (response->body.length != 0 && response->body.data == NULL) {
                errno = EINVAL;
                return -1;
            }
            header_length = snprintf(header, sizeof(header), "TX|%zu|",
                                     response->body.length);
            if (header_length < 0 || (size_t)header_length >= sizeof(header)) {
                errno = EINVAL;
                return -1;
            }
            if (send_all(socket_fd, (const unsigned char *)header,
                         (size_t)header_length) == -1) {
                return -1;
            }
            if (response->body.length != 0 &&
                send_all(socket_fd, response->body.data,
                         response->body.length) == -1) {
                return -1;
            }
            return send_all(socket_fd, (const unsigned char *)"|", 1);
        default:
            errno = EINVAL;
            return -1;
    }
}

void nfs_response_destroy(nfs_response_t *response) {
    if (response == NULL) return;
    free(response->body.data);
    memset(response, 0, sizeof(*response));
}
