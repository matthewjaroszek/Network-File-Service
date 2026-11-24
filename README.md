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

## Authors

- Alexander Spiliotopoulos (`ais113`)
- Matthew Jarozek (`mmj125`)

`AUTHOR` contains only the author NetIDs, as required for submission.

## Implementation Status

- ✅ **Task 1:** Server lifecycle and threading (`nfs_server.c`, `nfsd.c`)
- ✅ **Task 2:** File service with thread-safe access control (`nfs_files.c`)
- ✅ **Task 3:** Protocol framing and responses (`nfs_protocol.c`)
- ✅ **Task 4:** Directory listing (`nfs_files_list()`)
- ✅ **Task 5:** Client command dispatch (`nfs_client.c`)
- ✅ **Task 6:** Integration testing and concurrency
- ✅ **Task 7:** Final documentation and validation

## Key Features

- **Multi-threaded server:** One detached thread per connected client
- **Thread-safe file access:** Mutex-protected reader/writer claims
- **Multiple readers:** Multiple clients can read the same file simultaneously
- **Single-writer exclusion:** Only one writer at a time; blocks all readers
- **Path safety:** Directory traversal prevention, symlink protection
- **Atomic operations:** Open+truncate checked atomically; rollback on failure
- **Robust I/O:** EINTR handling, short read/write loops
- **Error handling:** Comprehensive error codes per assignment spec

## Building and Testing

Run these commands from the repository root in Linux or WSL:

```bash
make clean
make
make test
```

`make test` runs the file-service, protocol, client-socket, and real-TCP
integration tests. The integration suite checks startup argument validation,
reader/writer conflicts, claim cleanup after disconnect, listing, fragmented
and pipelined requests, binary and large payloads, malformed messages, and
shutdown with connected clients. The tests require Python 3 and a POSIX
environment.

Individual test targets are `make test-files`, `make test-protocol`,
`make test-client`, and `make test-integration`. The integration target expects
the `nfsd` binary to have been built first.

Verified with `make clean`, `make`, and `make test` both in the working tree and
from a fresh copy with the Makefile's expected layout. All suites passed with
the configured AddressSanitizer and UndefinedBehaviorSanitizer flags.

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

## Protocol and Error Codes

The implementation follows `LI` and `RE` as the request codes in section 3.
The handout later refers to `LS` for listing and `RD` in the OPEN description;
these conflict with the explicit `LI` and `RE` definitions. No course-staff
clarification is recorded, so the implementation does not add `LS` or `RD`
aliases.

The wire error codes are the assignment's defined codes: `00` unknown error,
`01` malformed or improper message, `10` file-related error, `11` file not
found, `12` file not open, `13` file open for reading, and `14` file open for
writing. No additional error codes are used.

## Documentation

- **[docs/PROJECT.md](docs/PROJECT.md)** – Full project overview and requirements
- **[docs/TASK1_COMPLETE.md](docs/TASK1_COMPLETE.md)** – Task 1 completion report
- **[docs/TASK2_REVIEW.md](docs/TASK2_REVIEW.md)** – Task 2 implementation review
- **[strategy/tasks.md](strategy/tasks.md)** – Task checklist and status
- **[instructions/p4.md](instructions/p4.md)** – Full assignment specification

## See Also

- **[AUTHOR](AUTHOR)** – Project authors
