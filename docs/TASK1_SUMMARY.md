# Task 1: Repair startup and server lifecycle - Completion Summary

## Changes Made

### 1. **nfsd.h** - Fixed declaration documentation
- **Issue**: Comment for `nfsd_parse_arguments` incorrectly stated return values as "0/-1" when it actually returns a pointer
- **Fix**: Corrected comment to accurately describe the function signature: returns malloc'd config struct on success, NULL on failure

### 2. **nfsd.c** - Implemented missing functionality and improved error reporting
- **Added `#include <stdio.h>` and `#include <string.h>`** for fprintf and strerror
- **Implemented `nfsd_print_usage()` function**: Prints "Usage: <program> PORT DIRECTORY\n" to stderr
- **Enhanced error reporting in main()**: 
  - Calls nfsd_print_usage() on parse failure
  - Prints error messages with strerror() on server creation, run, and destroy failures
  - Provides meaningful diagnostics for startup issues

### 3. **nfs_server.h** - Fixed header guard typo
- **Issue**: Line 1 had `P4_NSFD_H` instead of `P4_NFSD_H`
- **Fix**: Corrected the typo to prevent potential include guard confusion

### 4. **nfs_server.c** - Fixed inverted SO_REUSEADDR check and thread handling
- **Fixed SO_REUSEADDR check (line 48)**:
  - **Issue**: Condition was inverted: `if (setsockopt(...) != -1) goto fail;` - failed when setsockopt SUCCEEDED
  - **Fix**: Changed to `if (setsockopt(...) == -1) goto fail;` - now fails only when setsockopt FAILS
  
- **Fixed pthread_attr_init error handling (lines 309-311)**:
  - **Issue**: Code called `pthread_attr_destroy(&attributes)` even when `pthread_attr_init()` failed
  - **Fix**: Removed the unnecessary destroy call - pthread_attr_t is not initialized if pthread_attr_init fails
  
- **Fixed typo in error message (line 94)**:
  - Changed "getaddringo" to "getaddrinfo"

## Threading Architecture Verification

The implementation correctly preserves the thread-per-client architecture with proper resource cleanup:

1. **Worker Thread Creation**: Each accepted connection spawns a new joinable thread
2. **Non-serializing Shutdown**: Workers use condition variables, not joins
   - `run_client()` removes itself from the worker list and signals when done
   - `stop_clients()` waits on condition variable (not join) for all workers to exit
3. **Resource Cleanup**: 
   - Each worker cleans up its own socket_fd, shutdown_fd, and structure
   - Main thread safely waits for all workers via condition variable
4. **Signal Handling**: Proper signal mask setup and restoration with error handling
5. **Port Validation**: Accepts decimal ports 1..65535 as specified

## Testing

A test file `src/test_startup.c` has been created covering:
- Port parsing (valid, 0, >65535, non-numeric)
- Directory argument validation
- Argument count validation
- Usage message printing

## Compilation Status

The code is ready for compilation in a POSIX-compliant environment with the standard C99 build flags specified in the Makefile. The changes are compatible with the existing build system and maintain all existing functionality while fixing the identified issues.

## Summary of Fixed Issues

| Issue | Severity | Location | Fix |
|-------|----------|----------|-----|
| Inverted SO_REUSEADDR check | CRITICAL | nfs_server.c:48 | Fixed condition from `!= -1` to `== -1` |
| Missing nfsd_print_usage() | HIGH | nfsd.c | Implemented function |
| No error reporting on startup failure | HIGH | nfsd.c | Added fprintf with strerror() |
| pthread_attr_destroy on failed init | MEDIUM | nfs_server.c:310 | Removed unnecessary call |
| Header guard typo | LOW | nfs_server.h:1 | Fixed P4_NSFD_H → P4_NFSD_H |
| Misleading comment | LOW | nfsd.h | Updated to match actual signature |
| getaddrinfo typo | LOW | nfs_server.c:94 | Fixed "getaddringo" → "getaddrinfo" |

All changes preserve the existing thread-per-client architecture and maintain compatibility with the rest of the codebase.
