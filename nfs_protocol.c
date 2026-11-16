#include "nfs_protocol.h"

nfs_receive_result_t *nfs_receive_request(nfs_reader_t *reader, nfs_request_t *out) {
    nfs_receive_result_t *result = malloc(sizeof(nfs_receive_result_t));
    if (result == NULL) return NULL;
}