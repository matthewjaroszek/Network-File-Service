#ifndef P4_NFSD_H
#define P4_NFSD_H

/* Borrowed argv strings; do not free them. No owned resources in this struct. */
typedef struct {
    const char *port;
    const char *directory;
} nfsd_config_t;

/*
 * Require "nfsd PORT DIRECTORY"; validate a decimal port in 1..65535.
 * Return 0 and fill out on success, or -1 with out cleared on bad arguments.
 * Do not open resources here; nfs_server_create validates/opens the directory.
 */
int nfsd_parse_arguments(int argc, char *argv[], nfsd_config_t *out);

/* Print "Usage: <program> PORT DIRECTORY\n" to stderr; no process exit. */
void nfsd_print_usage(const char *program);

/*
 * Parse arguments, create/run/destroy the server, and report failures to stderr.
 * Return EXIT_SUCCESS or EXIT_FAILURE; include stdlib.h in nfsd.c.
 * main's prototype is optional in normal projects, included here as requested.
 */
int main(int argc, char *argv[]);

/* nfsd.c includes this header and nfs_server.h; no .c files are included. */

#endif
