# Remaining tasks

Work in order unless a task explicitly says otherwise. Each checkbox contains a prompt that can be copied into an agent. Read [strat.md](./strat.md), [notice.md](./notice.md), and the complete assignment before starting. Keep `submission/` empty.

## 1. Repair startup and server lifecycle

- [x] **Prompt:** Inspect `src/nfsd.c`, `src/nfsd.h`, `src/nfs_server.c`, and `src/nfs_server.h`. Make startup accept exactly a decimal port in 1..65535 and a directory argument, report usage and relevant startup errors, and align declarations/comments with the implementation. Fix the inverted `SO_REUSEADDR` result check. Ensure each client thread is detached or joined without serializing clients or leaking thread resources; fix error handling around thread-attribute initialization and keep shutdown safe while clients are connected. Preserve the existing thread-per-client architecture. Add focused tests where practical; verify clean compilation. The file-service stub currently prevents a real startup, so run the socket startup/shutdown tests after task 2 if necessary.

## 2. Implement the file service

- [ ] **Prompt:** Implement `src/nfs_files.c` against `src/nfs_files.h` and the assignment. Open and validate the supplied directory, create shared thread-safe file state, and create a dynamically sized per-client descriptor table. Implement open, close, read, and write using per-open OS file descriptors and positions. Permit multiple readers but only one writer and no simultaneous reader/writer; atomically check access before opening or truncating, roll back on failure, and never wait for access to become available. Reject duplicate client IDs and release all claims on close or client-table destruction. Use the assignment's error codes, handle short file I/O and interruptions, and avoid holding shared locks across socket I/O. Use simple directory-relative operations and prevent paths outside the supplied directory. Add focused tests for independent positions, duplicate IDs, missing files, mode errors, EOF, creation/truncation, conflicts, failed-open rollback, and disconnect cleanup. Confirm a real server can start and stop after this task.

## 3. Implement protocol framing and responses

- [ ] **Prompt:** Implement `src/nfs_protocol.c` and correct the `nfs_receive_request()` return type in the header and callers as needed. Follow the message definitions in section 3 of `instructions/p4.md`: `LI`, `OP`, `CL`, `RE`, and `WR`; retain the documented `LI`/`RE` interpretation unless course staff clarify the handout's `LS`/`RD` inconsistencies. Parse decimal descriptors and lengths with leading zeros, reject invalid or overflowing values, and retain surplus input between requests. Handle fragmented messages, multiple requests in one read, and messages larger than the input buffer. For `WR`, consume exactly the stated number of bytes, including embedded `|` or NUL, then require the final `|`. Encode `OK|`, `ER|cc|`, and binary-safe `TX|length|body|` exactly; handle short reads/writes and interruptions. Return `ER|01|` and disconnect after malformed or truncated input rather than guessing framing. Test exact byte sequences, empty bodies, fragmented and pipelined input, large bodies, malformed fields, overflow, and EOF.

## 4. Implement directory listing

- [ ] **Prompt:** Implement `nfs_files_list()` in `src/nfs_files.c` using the shared file service from task 2. Return one `<status> <name>\n` line per file in the supplied directory, with `r`, `w`, or `-` reflecting a consistent snapshot of service-managed open state; omit `.` and `..`. Set the exact byte length and return a suitable error on failure. Keep file ordering arbitrary as permitted by the assignment. Add tests for empty and populated directories, multiple readers, an active writer, closed files, and exact lengths, including the handout's 25-byte example.

## 5. Connect clients and commands

- [ ] **Prompt:** Implement `src/nfs_client.c` using the file service and protocol modules. Create per-client state, read and dispatch requests in order, and send a response immediately for every request. Map `LI`/`RE` success to `TX`, `OP`/`CL`/`WR` success to `OK`, and failures to the appropriate two-digit `ER` response. On malformed input, attempt `ER|01|` and disconnect; on EOF or I/O failure, free all request/response buffers, close the socket, and release every open file and claim. Add socket-level tests covering all commands, unknown and wrong-mode descriptors, sequential positions, EOF `TX|0||`, and cleanup after disconnect.

## 6. Verify concurrency and complete integration

- [ ] **Prompt:** Add or extend a small repeatable integration test suite using real sockets and temporary storage. Exercise several concurrent clients and multiple open files per connection: simultaneous readers, writers blocked by readers, readers and writers blocked by a writer, successful access after close/disconnect, and a conflicting write open that must not truncate existing data. Verify listing statuses, fragmented and pipelined requests, binary and large write/read payloads, and exact wire responses. Exercise server shutdown with connected clients and check for hangs, leaks, or sanitizer reports where supported. Run the tests and a clean `make`; fix failures caused by the implementation. Document the commands and results.

## 7. Finish documentation and validate requirements

- [ ] **Prompt:** Compare the finished behavior with every section of `instructions/p4.md` and the PDF, including concurrency, byte framing, error codes, and the submission requirements. Update `README.md` with the authors' names and NetIDs, whether concurrent clients are supported, concise design notes, the testing strategy, and exact instructions for running the tests. Confirm `AUTHOR` contains only the actual author NetID(s); do not invent names or NetIDs, and ask the user if information is missing. Document any additional error codes and the resolution or status of the `LI`/`LS` and `RE`/`RD` ambiguity. Verify the build from a clean copy with the same layout the Makefile expects. Report anything that remains incomplete. Do not populate `submission/` yet.

## 8. Prepare submission only when requested

- [ ] **Prompt:** After implementation is complete and the user explicitly asks for submission preparation, copy the required source, Makefile, README, AUTHOR, and test code into a single `P4` directory under `submission/`, preserving the Makefile's expected paths. Create the requested tar archive, inspect its contents, extract it to a temporary location, and verify that `cd P4`, `make`, and launching `nfsd` work. Do not include generated binaries, object files, or unrelated project materials unless the assignment requires them.
