#ifndef P4_NFS_SERVER_H
#define P4_NFS_SERVER_H

/* Owns listener, shared file service, and active worker/socket bookkeeping. */
typedef struct nfs_server nfs_server_t;

/*
 * Validate decimal port (1..65535) and directory; bind/listen and initialize
 * shared state. Return NULL on failure, releasing partially acquired resources.
 * main(argc, argv) stays in nfsd.c: require exactly "nfsd PORT DIRECTORY".
 */
nfs_server_t *nfs_server_create(const char *port, const char *directory);

/*
 * Accept continuously and start one pthread worker per connection; do not join
 * each worker immediately, since that would serialize clients.
 * Each worker calls nfs_client_run(); clean up accepted fds on spawn failure.
 * Reap finished workers without leaking joinable threads. Retry interrupted
 * accepts; handle shutdown outside the signal handler using private helpers.
 * Before returning, stop accepting, shutdown active sockets to unblock workers,
 * and wait for every worker to finish. Return 0 on orderly shutdown, -1 on error.
 */
int nfs_server_run(nfs_server_t *server);

/* Free listener/service/bookkeeping after run has stopped and all workers exited. */
void nfs_server_destroy(nfs_server_t *server);

/*
 * Headers are a design scaffold, not a complete submission or credit guarantee.
 * Implement .c modules plus Makefile (compile/link with -pthread), README,
 * AUTHOR, and tests. Final submission uses a single top-level P4 directory.
 * Test concurrent clients and multiple IDs/client, shared readers/exclusive
 * writers, independent offsets, create/truncate, LI status/lengths, every error,
 * disconnect cleanup, fragmented/pipelined/large messages, binary WR/RE, and EOF.
 */

#endif
