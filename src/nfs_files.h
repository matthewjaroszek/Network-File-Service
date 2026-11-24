#ifndef P4_NFS_FILES_H
#define P4_NFS_FILES_H

#include "nfs_types.h"

/*
 * service: directory handle, shared open-file registry, and mutex(es).
 * files: one client's dynamically sized ID -> OS fd/mode table.
 * Keep structures private; each open OS fd maintains its own file position.
 * Service operations are thread-safe across clients. A client's table is used
 * serially by its worker, with no fixed one-file or small-table restriction.
 */
typedef struct nfs_file_service nfs_file_service_t;
typedef struct nfs_client_files nfs_client_files_t;

/* Open/validate the storage directory and initialize shared state; NULL on error. */
nfs_file_service_t *nfs_file_service_create(const char *directory);

/* Free shared state/directory fd after all client tables/workers are destroyed. */
void nfs_file_service_destroy(nfs_file_service_t *service);

/* Allocate an empty per-client table borrowing service; NULL on allocation failure. */
nfs_client_files_t *nfs_client_files_create(nfs_file_service_t *service);

/* Close EVERY client file, release all reader/writer claims, and free the table. */
void nfs_client_files_destroy(nfs_client_files_t *files);

/*
 * LI: allocate body lines "<status> <name>\n", status r/w/-; any order.
 * Omit directory pseudoentries; use byte length, not strlen of a wire message.
 * Return a consistent status snapshot; on error leave out as {NULL, 0}.
 * Caller owns out->data (transfer to a TEXT response or free it).
 */
nfs_error_t nfs_files_list(nfs_file_service_t *service, nfs_bytes_t *out);

/*
 * OP: atomically check duplicate client ID/access conflicts and open the file.
 * R permits multiple readers; W is exclusive, creates, and truncates.
 * Check conflicts BEFORE truncation; roll back reservations if opening fails.
 * Never queue/wait for a busy file to become available.
 * Resolve only direct children of the storage directory; reject unsafe names.
 * Duplicate ID -> MESSAGE; writer conflict -> OPEN_FOR_WRITING;
 * readers blocking W -> OPEN_FOR_READING; missing R target -> NOT_FOUND.
 */
nfs_error_t nfs_files_open(nfs_client_files_t *files, nfs_file_id_t id,
                           nfs_mode_t mode, const char *name);

/* CL: close this client's ID and release its claim; unknown ID -> NOT_OPEN. */
nfs_error_t nfs_files_close(nfs_client_files_t *files, nfs_file_id_t id);

/*
 * RE: allocate up to count bytes from this ID's current offset, advancing it.
 * EOF/zero count succeeds with an empty body; unknown/wrong-mode ID -> NOT_OPEN.
 * Handle EINTR; on error leave out empty; caller owns successful out->data.
 */
nfs_error_t nfs_files_read(nfs_client_files_t *files, nfs_file_id_t id,
                           size_t count, nfs_bytes_t *out);

/*
 * WR: write all count binary bytes at the current offset, advancing it.
 * Handle short writes/EINTR; unknown/wrong-mode ID -> NOT_OPEN.
 * Return FILE on filesystem failure (earlier partial writes may persist).
 */
nfs_error_t nfs_files_write(nfs_client_files_t *files, nfs_file_id_t id,
                            const unsigned char *data, size_t count);

/*
 * Operations return SUCCESS or a specified wire error; otherwise use FILE for
 * filesystem failures and UNKNOWN for internal failures. These are suggested
 * mappings where the handout requires ER without specifying a unique code.
 * Keep lookup, lock/refcount updates, errno mapping, and allocation helpers
 * private to nfs_files.c; never hold the shared mutex across socket I/O.
 */

#endif
