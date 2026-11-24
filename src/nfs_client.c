#include "nfs_client.h"

#include <sys/socket.h>
#include <unistd.h>

static void set_error_response(nfs_response_t *response, nfs_error_t error) {
    response->kind = NFS_RESPONSE_ERROR;
    response->error = error;
}

void nfs_client_dispatch(nfs_file_service_t *service,
                         nfs_client_files_t *files,
                         const nfs_request_t *request,
                         nfs_response_t *out) {
    if (out == NULL) return;
    *out = (nfs_response_t){0};
    if (service == NULL || files == NULL || request == NULL) {
        set_error_response(out, NFS_ERR_UNKNOWN);
        return;
    }

    nfs_error_t error;
    switch (request->kind) {
        case NFS_REQUEST_LIST:
            out->kind = NFS_RESPONSE_TEXT;
            error = nfs_files_list(service, &out->body);
            if (error != NFS_SUCCESS) {
                nfs_response_destroy(out);
                set_error_response(out, error);
            }
            return;

        case NFS_REQUEST_OPEN:
            error = nfs_files_open(files, request->id, request->mode,
                                   request->name);
            break;

        case NFS_REQUEST_CLOSE:
            error = nfs_files_close(files, request->id);
            break;

        case NFS_REQUEST_READ:
            out->kind = NFS_RESPONSE_TEXT;
            error = nfs_files_read(files, request->id, request->count,
                                   &out->body);
            if (error != NFS_SUCCESS) {
                nfs_response_destroy(out);
                set_error_response(out, error);
            }
            return;

        case NFS_REQUEST_WRITE:
            if (request->body.length != request->count) {
                set_error_response(out, NFS_ERR_MESSAGE);
                return;
            }
            error = nfs_files_write(files, request->id, request->body.data,
                                    request->body.length);
            break;

        default:
            set_error_response(out, NFS_ERR_MESSAGE);
            return;
    }

    if (error == NFS_SUCCESS) {
        out->kind = NFS_RESPONSE_OK;
    } else {
        set_error_response(out, error);
    }
}

int nfs_client_run(int socket_fd, nfs_file_service_t *service) {
    if (socket_fd < 0 || service == NULL) {
        if (socket_fd >= 0) close(socket_fd);
        return -1;
    }

    int result = 0;
    nfs_reader_t *reader = nfs_reader_create(socket_fd);
    nfs_client_files_t *files = nfs_client_files_create(service);
    if (reader == NULL || files == NULL) {
        result = -1;
        goto cleanup;
    }

    for (;;) {
        nfs_request_t request = {0};
        nfs_receive_result_t received = nfs_receive_request(reader, &request);
        if (received == NFS_RECEIVE_EOF) {
            nfs_request_destroy(&request);
            break;
        }
        if (received == NFS_RECEIVE_MALFORMED) {
            nfs_response_t malformed = {
                .kind = NFS_RESPONSE_ERROR,
                .error = NFS_ERR_MESSAGE
            };
            (void)nfs_send_response(socket_fd, &malformed);
            nfs_request_destroy(&request);
            result = -1;
            break;
        }
        if (received != NFS_RECEIVE_REQUEST) {
            if (received == NFS_RECEIVE_NO_MEMORY) {
                nfs_response_t failure = {
                    .kind = NFS_RESPONSE_ERROR,
                    .error = NFS_ERR_UNKNOWN
                };
                (void)nfs_send_response(socket_fd, &failure);
            }
            nfs_request_destroy(&request);
            result = -1;
            break;
        }

        nfs_response_t response = {0};
        nfs_client_dispatch(service, files, &request, &response);
        nfs_request_destroy(&request);
        if (nfs_send_response(socket_fd, &response) == -1) {
            nfs_response_destroy(&response);
            result = -1;
            break;
        }
        nfs_response_destroy(&response);
    }

cleanup:
    nfs_client_files_destroy(files);
    nfs_reader_destroy(reader);
    close(socket_fd);
    return result;
}
