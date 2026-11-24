# Task 8 Review: Submission Package

**Status:** Prepared and verified.

## Package Contents

- `submission/P4/` contains the source, Makefile, README, AUTHOR, and tests.
- `submission/P4.tar.gz` contains a single top-level `P4/` directory.
- Archive inspection found no generated binaries or object files.

## Validation

Extracted the archive to a temporary directory, changed into `P4`, and ran `make clean && make && make test`. The build and all file-service, protocol, client, and TCP integration tests passed with sanitizer flags enabled. The integration suite launched `nfsd`, connected to it, and verified shutdown.

The package files match the current project files. The temporary extraction directory was removed after testing.
