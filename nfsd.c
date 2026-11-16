#include "nfsd.h"
#include "nfs_server.h"
#include <stdlib.h>
#include <errno.h>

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

int main(int argc, char **argv) {
    nfsd_config_t *config = nfsd_parse_arguments(argc, argv);
    if (config == NULL) return EXIT_FAILURE;
    
    nfs_server_t *server = nfs_server_create(config);
    if (server == NULL) {
        free(config);
        return EXIT_FAILURE;
    }

    int result = EXIT_SUCCESS;

    if (nfs_server_run(server) == -1) result = EXIT_FAILURE;

    if (nfs_server_destroy(server) == -1) result = EXIT_FAILURE;

    free(config);
    return result;
}