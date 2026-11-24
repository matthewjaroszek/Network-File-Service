CC = cc
CFLAGS = -std=c99 -Wall -Wextra -Wpedantic -fsanitize=address,undefined -pthread -D_POSIX_C_SOURCE=200809L

TARGET = nfsd
SOURCES = nfsd.c nfs_server.c nfs_client.c nfs_files.c nfs_protocol.c
OBJECTS = $(SOURCES:%.c=build/%.o)

.PHONY: all clean

all: $(TARGET)

# Link all object files.
$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $(OBJECTS)

# Compile source files into the build directory.
build/%.o: src/%.c $(wildcard src/*.h) | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p $@

clean:
	rm -f $(TARGET) $(OBJECTS)