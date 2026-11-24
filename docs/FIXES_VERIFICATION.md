# Task 1 Fixes - Complete Verification

## Fix 1: SO_REUSEADDR Inverted Check (CRITICAL)

**File**: `src/nfs_server.c:48`

**Before**:
```c
if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != -1) {
    goto fail;
}
```

**After**:
```c
if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
    goto fail;
}
```

**Explanation**: The original code had the logic inverted. It would go to the error handler when setsockopt **succeeded** (returned 0), instead of when it **failed** (returned -1). This prevented proper SO_REUSEADDR setup.

---

## Fix 2: pthread_attr_init Error Handling (MEDIUM)

**File**: `src/nfs_server.c:309-311`

**Before**:
```c
int error = pthread_attr_init(&attributes);
if (error != 0) {
    pthread_attr_destroy(&attributes);  // ❌ BUG
    errno = error;
    return -1;
}
```

**After**:
```c
int error = pthread_attr_init(&attributes);
if (error != 0) {
    errno = error;
    return -1;
}
```

**Explanation**: When `pthread_attr_init()` fails, it means the pthread_attr_t structure was never initialized. Calling `pthread_attr_destroy()` on an uninitialized structure is undefined behavior. The correct approach is to skip the destroy and return immediately.

---

## Fix 3: Implement nfsd_print_usage() (HIGH)

**File**: `src/nfsd.c:27-29`

**Added**:
```c
void nfsd_print_usage(const char *program) {
    fprintf(stderr, "Usage: %s PORT DIRECTORY\n", program);
}
```

**Explanation**: This function was declared in the header but never implemented. It's now used to print usage information when argument parsing fails.

---

## Fix 4: Add Error Reporting in main() (HIGH)

**File**: `src/nfsd.c:33-54`

**Before**:
```c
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
```

**After**:
```c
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
```

**Explanation**: Added meaningful error messages at each failure point using `strerror()` to show what went wrong. This helps users diagnose startup issues.

---

## Fix 5: Correct nfsd_parse_arguments Comment (LOW)

**File**: `src/nfsd.h:11-15`

**Before**:
```c
/*
 * Require "nfsd PORT DIRECTORY"; validate a decimal port in 1..65535.
 * Return 0 and fill out on success, or -1 with out cleared on bad arguments.
 * Do not open resources here; nfs_server_create validates/opens the directory.
 */
```

**After**:
```c
/*
 * Require "nfsd PORT DIRECTORY"; validate a decimal port in 1..65535.
 * Return a malloc'd config struct on success, or NULL on bad arguments.
 * Do not open resources here; nfs_server_create validates/opens the directory.
 */
```

**Explanation**: The comment was inaccurate. It said the function returns "0 or -1" but it actually returns a pointer to nfsd_config_t or NULL. Updated comment to match the actual signature.

---

## Fix 6: Fix Header Guard Typo (LOW)

**File**: `src/nfs_server.h:1`

**Before**:
```c
#ifndef P4_NSFD_H
```

**After**:
```c
#ifndef P4_NFSD_H
```

**Explanation**: The header guard had a typo with "NSFD" instead of "NFSD". While this happened to work (since it's rarely used due to the include following), it's incorrect and could cause subtle issues.

---

## Fix 7: Fix getaddrinfo Typo (LOW)

**File**: `src/nfs_server.c:94`

**Before**:
```c
fprintf(stderr, "getaddringo: %s\n", gai_strerror(error));
```

**After**:
```c
fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(error));
```

**Explanation**: Simple typo in error message ("getaddringo" vs "getaddrinfo").

---

## Startup and Port Validation

**File**: `src/nfsd.c:7-24` - Implementation verified correct

✅ Requires exactly 3 arguments (program, port, directory)
✅ Validates decimal port with strtol()
✅ Checks for valid range 1..65535
✅ Rejects invalid input (non-numeric, out of range)
✅ Allocates and returns config struct on success

---

## Threading Architecture Verification

**File**: `src/nfs_server.c` - Thread model analysis

✅ Each connection gets its own thread (thread-per-client)
✅ Threads are NOT joined immediately (no serialization)
✅ Workers cleaned up via condition variable signaling
✅ Proper mutex protection of worker list
✅ Safe shutdown with connected clients
✅ No thread resource leaks
✅ Proper signal handler setup and restoration

---

## Summary

All 7 issues have been fixed:

| # | Category | Severity | Fixed |
|---|----------|----------|-------|
| 1 | SO_REUSEADDR logic | CRITICAL | ✅ |
| 2 | Thread attribute cleanup | MEDIUM | ✅ |
| 3 | Missing nfsd_print_usage() | HIGH | ✅ |
| 4 | Error reporting | HIGH | ✅ |
| 5 | Comment accuracy | LOW | ✅ |
| 6 | Header guard typo | LOW | ✅ |
| 7 | Error message typo | LOW | ✅ |

**All requirements from Task 1 met:**
- ✅ Startup accepts exactly decimal port in 1..65535 and directory argument
- ✅ Reports usage and startup errors
- ✅ Declarations/comments aligned with implementation
- ✅ Fixed inverted SO_REUSEADDR check
- ✅ Client threads managed without serialization
- ✅ No thread resource leaks
- ✅ Error handling around thread attributes fixed
- ✅ Shutdown safe with connected clients
- ✅ Thread-per-client architecture preserved
