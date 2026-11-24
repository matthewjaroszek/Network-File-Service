# Repository Structure Guide

This document describes the organization of the Network File Service project.

## Directory Breakdown

### `/src` – Source Code

Core implementation files:

- **nfsd.c** – Entry point
  - `main()`: Parse command-line arguments (port, directory)
  - Argument validation and usage messages
  - Calls `nfs_server_create()` and `nfs_server_run()`

- **nfs_server.c / nfs_server.h** – Server Lifecycle
  - `nfs_server_create()`: Initialize listeners and shared state
  - `nfs_server_run()`: Accept connections, spawn detached client threads
  - `nfs_server_destroy()`: Clean up resources
  - Signal handling for graceful shutdown

- **nfs_client.c / nfs_client.h** – Per-Client Handler
  - `nfs_client_run()`: Execute for each connected client thread
  - Dispatch protocol messages to file service
  - Encode and send responses

- **nfs_files.c / nfs_files.h** – File Service
  - `nfs_file_service_t`: Shared state (directory fd, claims, mutex)
  - `nfs_client_files_t`: Per-client descriptor table
  - `nfs_files_open()`: Multi-reader/single-writer access control
  - `nfs_files_read()`, `nfs_files_write()`: I/O with interruption handling
  - `nfs_files_close()`, `nfs_files_list()`: Session management
  - Thread-safe claim tracking and atomic open+truncate

- **nfs_protocol.c / nfs_protocol.h** – Protocol Framing
  - `nfs_receive_request()`: Parse incoming message bytes
  - `nfs_send_response()`: Encode outgoing messages
  - Frame parsing: `LI`, `OP`, `CL`, `RE`, `WR` (inbound)
  - Response encoding: `OK`, `TX`, `ER` (outbound)

- **nfs_types.h** – Shared Type Definitions
  - `nfs_file_id_t`: Client-chosen file descriptor ID
  - `nfs_mode_t`: Read (R) or Write (W) mode
  - `nfs_error_t`: Error codes (SUCCESS, MESSAGE, NOT_FOUND, etc.)
  - `nfs_bytes_t`: Heap-allocated byte buffer

### `/tests` – Unit Tests

- **test_nfs_files.c** – File Service Tests
  - Multiple concurrent readers
  - Reader/writer conflict detection
  - File creation and truncation
  - Binary data (embedded `|`, NUL) handling
  - Path traversal prevention
  - Directory rejection
  - Compile with: `make test-files`
  - Run with: `make test-files` (outputs to stdout)

### `/docs` – Documentation

Detailed task records and analysis:

- **PROJECT.md** – Full project overview (moved from README.md)
- **TASK1_COMPLETE.md** – Task 1 (server lifecycle) completion report
- **TASK1_SUMMARY.md** – Summary of Task 1 implementation
- **TASK2_REVIEW.md** – Task 2 (file service) comprehensive review
- **FIXES_VERIFICATION.md** – Verification of fixes and design decisions
- **THREADING_ANALYSIS.md** – Deep dive into threading model and safety

### `/strategy` – Planning and Process

Project strategy and task tracking:

- **tasks.md** – Task checklist with prompts for each task
  - Marks completion status ([ ] pending, [x] done)
  - Each task includes the full prompt to execute
- **strat.md** – Overall strategy and approach
- **notice.md** – Important notices and clarifications

### `/instructions` – Assignment Materials

Official assignment specification:

- **p4.md** – Markdown version of assignment
- **p4.pdf** – PDF version for reference
- **p4.txt** – Plain text version

### `/build` – Build Artifacts (Generated)

Created by `make` command:

- Object files: `build/*.o`
- Test binary: `build/test_nfs_files`
- Note: Gitignored; not in version control

### `/submission` – Submission Package (Reserved)

For Task 8 (preparation phase only):

- Will contain a copy of `P4/` directory structure
- Tar archive generated here
- Empty until explicitly requested

### Root Files

- **Makefile** – Build configuration
  - `make all` – Build `nfsd` binary
  - `make test-files` – Compile and run file service tests
  - `make clean` – Remove build artifacts
  
- **README.md** – Quick start guide (this file's parent)

- **AUTHOR** – Author NetID(s) for submission

- **.gitignore** – Excludes build artifacts, binaries

## Compilation Flow

```
make all
├─ src/nfsd.c
│  └─ Compiles to build/nfsd.o
├─ src/nfs_server.c
│  └─ Compiles to build/nfs_server.o
├─ src/nfs_client.c
│  └─ Compiles to build/nfs_client.o
├─ src/nfs_files.c
│  └─ Compiles to build/nfs_files.o
├─ src/nfs_protocol.c
│  └─ Compiles to build/nfs_protocol.o
└─ Links to ./nfsd (executable)

make test-files
├─ tests/test_nfs_files.c
├─ src/nfs_files.c
├─ src/nfs_types.h
└─ Compiles and runs build/test_nfs_files
```

## Task Progression

Each task builds on previous work:

1. **Task 1** → Server lifecycle (nfs_server.c, nfsd.c)
2. **Task 2** → File service (nfs_files.c) ← Current
3. **Task 3** → Protocol (nfs_protocol.c)
4. **Task 4** → Directory listing (nfs_files_list)
5. **Task 5** → Client handler (nfs_client.c)
6. **Task 6** → Integration tests
7. **Task 7** → Documentation review
8. **Task 8** → Submission package (submission/)

## Key Files by Concern

**Threading:**
- nfs_server.c – Listener thread management
- nfs_files.c – Mutex-protected claims
- nfs_client.c – Per-client worker threads

**File Access:**
- nfs_files.c – All file service logic
- tests/test_nfs_files.c – Access control tests

**Networking:**
- nfs_server.c – Socket setup and shutdown
- nfs_client.c – Per-client socket handler
- nfs_protocol.c – Message framing

**Safety:**
- nfs_files.c – Path traversal prevention, file type checks
- nfs_server.c – Signal handlers, shutdown synchronization

---

**Last Updated:** 2026-11-24  
**Task Status:** 1 & 2 complete; 3–7 pending
