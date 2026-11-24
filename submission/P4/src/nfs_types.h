#ifndef P4_NFS_TYPES_H
#define P4_NFS_TYPES_H

#include <stddef.h>
#include <stdint.h>

/* Shared interface types only; implement private helpers as static .c functions. */

/* Client-chosen protocol ID, NOT the server's operating-system file descriptor. */
typedef uintmax_t nfs_file_id_t;

typedef enum {
    NFS_MODE_READ = 'R',
    NFS_MODE_WRITE = 'W'
} nfs_mode_t;

/* SUCCESS is internal only; encode errors with two digits (e.g., 01, not 1). */
typedef enum {
    NFS_SUCCESS = -1,
    NFS_ERR_UNKNOWN = 0,
    NFS_ERR_MESSAGE = 1,
    NFS_ERR_FILE = 10,
    NFS_ERR_NOT_FOUND = 11,
    NFS_ERR_NOT_OPEN = 12,
    NFS_ERR_OPEN_FOR_READING = 13,
    NFS_ERR_OPEN_FOR_WRITING = 14
} nfs_error_t;

/* Owned heap bytes, not necessarily NUL-terminated; {NULL, 0} is valid. */
typedef struct {
    unsigned char *data;
    size_t length;
} nfs_bytes_t;

#endif
