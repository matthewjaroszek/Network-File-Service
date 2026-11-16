#include "nfsd.h"
#include "nfs_server.h"
#include <stdlib.h>

nfsd_config_t *nfsd_parse_arguments(int argc, char **argv) {
    if (argc < 3) return NULL;

    int port = atoi(argv[1]);
    if (port < 1 || port > 65535) return NULL;

    nfsd_config_t *config = NULL;

    config->port = port;
    config->directory = argv[2];

    return config;
}

int main(int argc, char **argv) {
    nfsd_config_t *config = nfsd_parse_arguments(argc, argv);
    if (config == NULL) return EXIT_FAILURE;
    
    nfs_server_t *server = nfs_server_create(config);
    if (server == NULL) return EXIT_FAILURE;

    if (nfs_server_run(server) == -1) return EXIT_FAILURE;

    if (nfs_server_destroy(server) == -1) return EXIT_FAILURE;

    return EXIT_SUCCESS;
}