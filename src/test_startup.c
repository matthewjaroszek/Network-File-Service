#include "nfsd.h"
#include "nfs_server.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void test_parse_arguments(void) {
    printf("Testing nfsd_parse_arguments...\n");

    char *argv1[] = {"nfsd", "8080", "/tmp"};
    nfsd_config_t *cfg = nfsd_parse_arguments(3, argv1);
    assert(cfg != NULL);
    assert(cfg->port == 8080);
    assert(strcmp(cfg->directory, "/tmp") == 0);
    free(cfg);

    char *argv2[] = {"nfsd", "0", "/tmp"};
    cfg = nfsd_parse_arguments(3, argv2);
    assert(cfg == NULL);

    char *argv3[] = {"nfsd", "65536", "/tmp"};
    cfg = nfsd_parse_arguments(3, argv3);
    assert(cfg == NULL);

    char *argv4[] = {"nfsd", "abc", "/tmp"};
    cfg = nfsd_parse_arguments(3, argv4);
    assert(cfg == NULL);

    char *argv5[] = {"nfsd", "1"};
    cfg = nfsd_parse_arguments(2, argv5);
    assert(cfg == NULL);

    printf("  nfsd_parse_arguments: OK\n");
}

static void test_print_usage(void) {
    printf("Testing nfsd_print_usage...\n");
    printf("  Expected output: Usage: test_prog PORT DIRECTORY\n");
    printf("  Actual output:   ");
    nfsd_print_usage("test_prog");
    printf("\n");
}

int main(void) {
    printf("Running startup tests...\n\n");

    test_parse_arguments();
    test_print_usage();

    printf("\nAll tests passed!\n");
    return EXIT_SUCCESS;
}
