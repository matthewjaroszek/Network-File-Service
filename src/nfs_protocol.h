#ifndef P4_NFS_PROTOCOL_H
#define P4_NFS_PROTOCOL_H

#include "nfs_types.h"

/*
 * Use LI and RE as defined in section 3; the handout also says LS/RD elsewhere.
 * Confirm those apparent typos with course staff; aliases are not assumed here.
 */
typedef enum {
    NFS_REQUEST_LIST,
    NFS_REQUEST_OPEN,
    NFS_REQUEST_CLOSE,
    NFS_REQUEST_READ,
    NFS_REQUEST_WRITE
} nfs_request_kind_t;

/*
 * Only fields relevant to kind are used:
 * LIST: none; OPEN: mode/id/name; CLOSE: id; READ: id/count;
 * WRITE: id/count/body, with body.length == count.
 * name is an owned NUL-terminated string; body owns its binary bytes.
 */
typedef struct {
    nfs_request_kind_t kind;
    nfs_file_id_t id;
    nfs_mode_t mode;
    char *name;
    size_t count;
    nfs_bytes_t body;
} nfs_request_t;

typedef enum {
    NFS_RESPONSE_OK,
    NFS_RESPONSE_TEXT,
    NFS_RESPONSE_ERROR
} nfs_response_kind_t;

/* TEXT owns body; ERROR uses error; OK has no fields. Initialize to {0}. */
typedef struct {
    nfs_response_kind_t kind;
    nfs_error_t error;
    nfs_bytes_t body;
} nfs_response_t;

/* Per-connection socket input buffer and incremental parser state. */
typedef struct nfs_reader nfs_reader_t;

typedef enum {
    NFS_RECEIVE_REQUEST,
    NFS_RECEIVE_EOF,
    NFS_RECEIVE_MALFORMED,
    NFS_RECEIVE_IO_ERROR,
    NFS_RECEIVE_NO_MEMORY
} nfs_receive_result_t;

/* Allocate a reader borrowing socket_fd; NULL on failure; never closes the fd. */
nfs_reader_t *nfs_reader_create(int socket_fd);

/* Free buffered input and parser state; accepts NULL and leaves the fd open. */
void nfs_reader_destroy(nfs_reader_t *reader);

/*
 * Return one request, preserving surplus bytes for pipelined requests; the
 * result is an nfs_receive_result_t value (not an allocated pointer).
 * Block only for missing bytes; handle short reads/EINTR and grow as needed.
 * Parse WR body by byte count, including embedded '|' and NUL bytes.
 * Accept leading-zero decimal fields; reject invalid/overflowed values.
 * EOF with a partial request is MALFORMED; clean EOF is RECEIVE_EOF.
 * Output starts zeroed and is destroyable on every return. On malformed input,
 * return RECEIVE_MALFORMED; the caller attempts ER|01| and disconnects rather
 * than guessing a framing boundary.
 */
nfs_receive_result_t nfs_receive_request(nfs_reader_t *reader,
                                         nfs_request_t *out);

/* Free a received request's name/body and reset it; does not free request. */
void nfs_request_destroy(nfs_request_t *request);

/*
 * Send exactly OK|, ER|cc|, or TX|length|<binary body>|; no extra newline.
 * Handle short writes/EINTR and avoid SIGPIPE termination; 0 or -1 on I/O error.
 * Borrows response/body for this call; a zero-length TEXT sends TX|0||.
 */
int nfs_send_response(int socket_fd, const nfs_response_t *response);

/* Free an owned response body and reset it; does not free response. */
void nfs_response_destroy(nfs_response_t *response);

#endif
