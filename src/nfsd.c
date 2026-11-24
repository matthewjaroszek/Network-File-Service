#include "nfsd.h"
#include "nfs_server.h"
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

nfsd_config_t *nfsd_parse_arguments(int argc, char **argv) {
    if (argc < 3) return NULL;

    char *end;
    errno = 0;
    long port = strtol(argv[1], &end, 10);

    if (errno == ERANGE || *end != '\0' || 
        port < 1 || port > 65535) return NULL;

    nfsd_config_t *config = malloc(sizeof(*config));
    if (config == NULL) return NULL;

    config->port = (int)port;
    config->directory = argv[2];

    return config;
}

void nfsd_print_usage(const char *program) {
    fprintf(stderr, "Usage: %s PORT DIRECTORY\n", program);
}

int main(int argc, char **argv) {
    nfsd_config_t *config = nfsd_parse_arguments(argc, argv);
    if (config == NULL) {
        nfsd_print_usage(argc > 0 ? argv[0] : "nfsd");
        return EXIT_FAILURE;
    }
    
    nfs_server_t *server = nfs_server_create(config);
    if (server == NULL) {
        fprintf(stderr, "Failed to create server: %s\n", strerror(errno));
        free(config);
        return EXIT_FAILURE;
    }

    int result = EXIT_SUCCESS;

    if (nfs_server_run(server) == -1) {
        fprintf(stderr, "Server error: %s\n", strerror(errno));
        result = EXIT_FAILURE;
    }

    if (nfs_server_destroy(server) == -1) {
        fprintf(stderr, "Failed to destroy server: %s\n", strerror(errno));
        result = EXIT_FAILURE;
    }

    free(config);
    return result;
}