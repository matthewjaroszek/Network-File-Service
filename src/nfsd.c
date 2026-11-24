#include "nfsd.h"
#include "nfs_server.h"
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

nfsd_config_t *nfsd_parse_arguments(int argc, char **argv) {
    if (argc != 3 || argv == NULL || argv[1] == NULL ||
        argv[2] == NULL || argv[2][0] == '\0') {
        errno = EINVAL;
        return NULL;
    }

    unsigned int port = 0;
    if (argv[1][0] == '\0') {
        errno = EINVAL;
        return NULL;
    }
    for (const char *digit = argv[1]; *digit != '\0'; digit++) {
        if (*digit < '0' || *digit > '9') {
            errno = EINVAL;
            return NULL;
        }
        port = port * 10 + (unsigned int)(*digit - '0');
        if (port > 65535) {
            errno = EINVAL;
            return NULL;
        }
    }
    if (port == 0) {
        errno = EINVAL;
        return NULL;
    }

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
    errno = 0;
    nfsd_config_t *config = nfsd_parse_arguments(argc, argv);
    if (config == NULL) {
        if (errno == ENOMEM) {
            fprintf(stderr, "Failed to allocate server configuration: %s\n",
                    strerror(errno));
        } else {
            nfsd_print_usage(argv != NULL && argc > 0 && argv[0] != NULL
                                 ? argv[0]
                                 : "nfsd");
        }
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