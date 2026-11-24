# Project IV implementation strategy

## Goal and scope

Implement the network file service described in [the assignment](../instructions/p4.md). Aim for full credit: multiple concurrent clients and multiple open files per client. Keep the implementation straightforward and limited to the assignment. The PDF in `instructions/` is the authoritative handout; the Markdown is a convenient transcription.

Use [tasks.md](./tasks.md) for copy-ready implementation prompts and [notice.md](./notice.md) for working rules.

## Current state

- `src/nfsd.c` parses a port and directory and calls the server lifecycle, but accepts extra arguments and does not report errors or print the usage described in its header.
- `src/nfs_server.c` has a listener, a worker-per-client design, and shutdown bookkeeping. It cannot currently start because `nfs_file_service_create()` is a stub. Its `SO_REUSEADDR` check treats success as failure; its workers are created joinable but never joined or detached; and it destroys uninitialized thread attributes if initialization fails. These need to be fixed before relying on the server.
- `src/nfs_files.c`, `src/nfs_protocol.c`, and `src/nfs_client.c` are stubs. Their headers outline intended interfaces, but are not proof that the behavior exists. In particular, `nfs_receive_request()` is declared to return a pointer to a result enum, even though its documented results are enum values; resolve that interface mismatch during implementation.
- `src/nfs_types.h` defines shared IDs, modes, errors, and byte buffers. `src/nfs_types.c` only includes the header and is not included in the Makefile; it currently has no behavior.
- `Makefile` builds the existing skeleton, but a successful build does not mean the service works. No test suite is present. `README.md` documents the layout but does not yet contain the assignment's required project and testing information.

## Approach

1. **Keep the existing separation.** Use the server for connections and worker lifetime, the protocol module for framing and responses, the file service for shared access and per-client open files, and the client module for dispatch. Adjust interfaces only when needed to make the implementation correct and simple.
2. **Make startup and workers reliable.** Fix the listener condition and thread lifecycle, validate exactly two command-line arguments and the storage directory, and report errors. Keep the existing thread-per-client approach rather than replacing it with a different concurrency model.
3. **Implement file state first.** Give each client a table mapping its chosen descriptor to its own OS file descriptor and mode. Maintain a mutex-protected shared registry of reader counts and writer ownership. Check conflicts before opening/truncating, roll back on failure, and release every claim on close or disconnect. Do not hold the shared lock during socket I/O.
4. **Implement the wire protocol as a byte stream.** Keep per-connection input state so split requests, multiple requests in one read, and messages larger than a buffer work. Parse `WR` bodies by byte length, not by searching for a delimiter; permit embedded `|` and NUL bytes. Send exact response lengths and handle partial I/O.
5. **Connect dispatch to the file service.** Process requests in order, send each response, and clean up messages, socket, and all open files on every exit. Avoid guessing how to resynchronize after malformed input; the existing interface suggests returning `ER|01|` and disconnecting.
6. **Test incrementally and end to end.** Use focused tests for file conflicts and protocol framing, followed by real socket tests with several clients, file positions, listing, error responses, and disconnect cleanup. Test the actual bytes on the wire, including binary data and EOF.
7. **Finish documentation and submission preparation.** Describe the actual implementation and test commands in the README, confirm AUTHOR contains only the authors' NetIDs, and verify a clean build. Keep `submission/` empty until the user asks to prepare the final copy.

## Assignment ambiguities

The handout defines `LI` and `RE` as the LIST and READ messages, but also mentions `LS` in section 3.2 and `RD` in the OPEN description. The existing protocol header selects `LI` and `RE`. Seek clarification from course staff if possible; do not silently assume `LS` or `RD` are required aliases. Record the decision if clarification changes the implementation.

The handout requires error responses but does not prescribe a unique code for every failure. Use the specified codes where they apply and document any additional codes in the README. Preserve the two-digit wire representation.

## Completion criteria

`make` builds from a clean checkout on the target POSIX environment; the server implements all five requests and exact responses, supports concurrent clients and multiple open files per client, enforces access rules without destructive conflicting opens, and passes the focused and socket-level tests. The README and AUTHOR satisfy section 4. Submission packaging is a separate, later step.
