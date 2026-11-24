# Task 7 Review: Documentation and Requirements

**Status:** Ready to push for Task 7.

## What Was Verified

- README now lists author names and NetIDs, concurrent-client support, design notes, test strategy, and test commands.
- `AUTHOR` contains only NetID values matching those listed in README.
- README documents the specified error codes and explains the `LI`/`LS` and `RE`/`RD` inconsistencies without inventing a staff clarification or adding aliases.
- Reviewed the implementation against the provided assignment text. The Task 7 changes also tighten decimal-port validation, add startup argument tests, and verify malformed-client handling.
- Task 7 is marked complete. Submission packaging has not been started.

## Validation

Copied the source and tests into a temporary clean-layout directory with the Makefile, README, and AUTHOR, then ran `make clean && make && make test` in WSL. The build, file-service tests, protocol tests, client tests, and TCP integration suite all passed with sanitizer flags enabled. `git diff --check` was clean.

## Changed Files

- `README.md`
- `src/nfs_client.c`
- `src/nfsd.c`
- `strategy/tasks.md`
- `tests/test_integration.py`
- `tests/test_nfs_client.c`
