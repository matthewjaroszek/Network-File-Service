#ifndef P4_NFS_CLIENT_H
#define P4_NFS_CLIENT_H

#include "nfs_files.h"
#include "nfs_protocol.h"

/*
 * Dispatch one valid request to the file service and build its owned response.
 * Initialize out; OP/CL/WR success -> OK, LI/RE success -> TEXT, failures -> ER.
 * Borrows request; emits no socket I/O. Keep per-command glue private.
 */
void nfs_client_dispatch(nfs_file_service_t *service,
                         nfs_client_files_t *files,
                         const nfs_request_t *request,
                         nfs_response_t *out);

/*
 * Serve requests in order until disconnect/fatal error; owns and closes socket_fd.
 * Create/destroy a reader and client file table; send each response immediately.
 * On malformed/truncated input, attempt ER|01| then disconnect; on every exit,
 * free messages and release ALL open files/claims, even after failed sends.
 * Return 0 for clean EOF, -1 for failure; service outlives this call.
 */
int nfs_client_run(int socket_fd, nfs_file_service_t *service);

#endif
