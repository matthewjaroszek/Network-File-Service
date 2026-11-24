CC = cc
CFLAGS = -std=c99 -Wall -Wextra -Wpedantic -fsanitize=address,undefined -pthread -D_POSIX_C_SOURCE=200809L

TARGET = nfsd
SOURCES = nfsd.c nfs_server.c nfs_client.c nfs_files.c nfs_protocol.c
OBJECTS = $(SOURCES:%.c=build/%.o)
FILE_TEST = build/test_nfs_files
PROTOCOL_TEST = build/test_nfs_protocol
CLIENT_TEST = build/test_nfs_client
INTEGRATION_TEST = tests/test_integration.py

.PHONY: all clean test test-files test-protocol test-client test-integration

all: $(TARGET)

# Link all object files.
$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $(OBJECTS)

# Compile source files into the build directory.
build/%.o: src/%.c $(wildcard src/*.h) | build
	$(CC) $(CFLAGS) -c $< -o $@

$(FILE_TEST): tests/test_nfs_files.c src/nfs_files.c src/nfs_files.h src/nfs_types.h | build
	$(CC) $(CFLAGS) -Isrc tests/test_nfs_files.c src/nfs_files.c -o $@

$(PROTOCOL_TEST): tests/test_nfs_protocol.c src/nfs_protocol.c src/nfs_protocol.h src/nfs_types.h | build
	$(CC) $(CFLAGS) -Isrc tests/test_nfs_protocol.c src/nfs_protocol.c -o $@

$(CLIENT_TEST): tests/test_nfs_client.c src/nfs_client.c src/nfs_files.c src/nfs_protocol.c src/nfs_client.h src/nfs_files.h src/nfs_protocol.h src/nfs_types.h | build
	$(CC) $(CFLAGS) -Isrc tests/test_nfs_client.c src/nfs_client.c src/nfs_files.c src/nfs_protocol.c -o $@

test: test-files test-protocol test-client test-integration

test-files: $(FILE_TEST)
	./$(FILE_TEST)

test-protocol: $(PROTOCOL_TEST)
	./$(PROTOCOL_TEST)

test-client: $(CLIENT_TEST)
	./$(CLIENT_TEST)

test-integration: $(TARGET)
	python3 $(INTEGRATION_TEST)

build:
	mkdir -p $@

clean:
	rm -f $(TARGET) $(OBJECTS) $(FILE_TEST) $(PROTOCOL_TEST) $(CLIENT_TEST)