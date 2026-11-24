# Network File Service (CS 214 P4)

A multi-threaded network file service server implementing file storage over TCP with concurrent client support, reader/writer exclusion, and atomic file operations.

## Quick Start

```bash
make              # Build the nfsd binary
make test          # Run file, protocol, client, and TCP integration tests
./nfsd PORT DIR   # Start the server on PORT, serving files from DIR
```

**Example:**
```bash
./nfsd 15000 files
```

## Project Structure

```
Network-File-Service/
├── src/                      # Source code
│   ├── nfsd.c              # Entry point and argument handling
│   ├── nfs_server.c        # Server lifecycle and threading
│   ├── nfs_client.c        # Per-client protocol handler
│   ├── nfs_files.c         # File service with access control
│   ├── nfs_protocol.c      # Message framing and encoding
│   ├── *.h                 # Header files
│   └── nfs_types.h         # Shared type definitions
├── tests/                   # Test files
│   ├── test_nfs_files.c    # File service tests
│   ├── test_nfs_protocol.c # Protocol framing and encoding tests
│   ├── test_nfs_client.c   # Client socket tests
│   └── test_integration.py # Real TCP/concurrency integration tests
├── docs/                    # Documentation
│   ├── PROJECT.md          # Detailed project overview
│   ├── TASK*.md            # Task completion records
│   ├── FIXES_VERIFICATION.md
│   └── THREADING_ANALYSIS.md
├── strategy/               # Planning documents
│   ├── tasks.md            # Task checklist
│   ├── strat.md            # Strategy document
│   └── notice.md           # Important notes
├── instructions/           # Assignment materials
│   ├── p4.md              # Assignment specification
│   ├── p4.pdf             # PDF version
│   └── p4.txt             # Text version
├── build/                  # Build artifacts (generated)
├── submission/             # Submission directory (reserved for P4 package)
├── Makefile               # Build configuration
├── AUTHOR                 # Author NetID(s)
└── README.md              # This file
```

## Implementation Status

- ✅ **Task 1:** Server lifecycle and threading (`nfs_server.c`, `nfsd.c`)
- ✅ **Task 2:** File service with thread-safe access control (`nfs_files.c`)
- ✅ **Task 3:** Protocol framing and responses (`nfs_protocol.c`)
- ✅ **Task 4:** Directory listing (`nfs_files_list()`)
- ✅ **Task 5:** Client command dispatch (`nfs_client.c`)
- ✅ **Task 6:** Integration testing and concurrency
- ⏳ **Task 7:** Final documentation and validation

## Key Features (Implemented/In Progress)

- **Multi-threaded server:** One detached thread per connected client
- **Thread-safe file access:** Mutex-protected reader/writer claims
- **Multi-reader exclusion:** Multiple clients can read simultaneously
- **Single-writer exclusion:** Only one writer at a time; blocks all readers
- **Path safety:** Directory traversal prevention, symlink protection
- **Atomic operations:** Open+truncate checked atomically; rollback on failure
- **Robust I/O:** EINTR handling, short read/write loops
- **Error handling:** Comprehensive error codes per assignment spec

## Building and Testing

```bash
make              # Build
make clean        # Remove artifacts
make test          # Run all tests, including the real TCP integration suite
make test-files    # Run file service tests only
make test-protocol # Run protocol tests only
make test-client   # Run client socket tests only
make test-integration # Run daemon-level TCP/concurrency tests only
```

The TCP integration suite starts `nfsd` against temporary storage and checks
reader/writer conflicts, claim cleanup after disconnect, listing, fragmented
and pipelined requests, binary and large payloads, and shutdown with connected
clients. The test target requires Python 3 and a POSIX environment.
Verified in WSL with `make clean && make && make test`; all file-service,
protocol, client, and real-TCP integration tests passed with the configured
AddressSanitizer and UndefinedBehaviorSanitizer flags.

## Architecture Highlights

**Server Design:**
- Signal-safe shutdown (SIGINT, SIGTERM)
- Detached client threads with automatic resource cleanup
- Graceful connection closure during server shutdown

**File Service:**
- Shared `nfs_file_service_t` manages claim registry and directory access
- Per-client `nfs_client_files_t` maintains descriptor table
- Independent file positions for concurrent operations

**Safety:**
- All paths validated relative to service directory
- Symlinks rejected (O_NOFOLLOW)
- Directories cannot be opened as files
- Duplicate client IDs rejected within a session

## Documentation

- **[docs/PROJECT.md](docs/PROJECT.md)** – Full project overview and requirements
- **[docs/TASK1_COMPLETE.md](docs/TASK1_COMPLETE.md)** – Task 1 completion report
- **[docs/TASK2_REVIEW.md](docs/TASK2_REVIEW.md)** – Task 2 implementation review
- **[strategy/tasks.md](strategy/tasks.md)** – Task checklist and status
- **[instructions/p4.md](instructions/p4.md)** – Full assignment specification

## See Also

- **[AUTHOR](AUTHOR)** – Project authors
