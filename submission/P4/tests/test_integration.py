#!/usr/bin/env python3
import signal
import socket
import subprocess
import tempfile
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SERVER = ROOT / "nfsd"
TIMEOUT = 4


def reserve_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
        listener.bind(("127.0.0.1", 0))
        return listener.getsockname()[1]


def connect(port):
    client = socket.create_connection(("127.0.0.1", port), timeout=TIMEOUT)
    client.settimeout(TIMEOUT)
    return client


def read_exact(client, count):
    data = bytearray()
    while len(data) < count:
        chunk = client.recv(count - len(data))
        if not chunk:
            raise AssertionError(f"unexpected EOF after {len(data)} of {count} bytes")
        data.extend(chunk)
    return bytes(data)


def read_field(client):
    value = bytearray()
    while True:
        byte = read_exact(client, 1)
        if byte == b"|":
            return bytes(value)
        value.extend(byte)


def response(client):
    kind = read_field(client)
    if kind == b"OK":
        return b"OK|"
    if kind == b"ER":
        return b"ER|" + read_field(client) + b"|"
    if kind == b"TX":
        length_field = read_field(client)
        length = int(length_field)
        body = read_exact(client, length)
        if read_exact(client, 1) != b"|":
            raise AssertionError("TEXT response missing final delimiter")
        return b"TX|" + length_field + b"|" + body + b"|"
    raise AssertionError(f"unexpected response type: {kind!r}")


def command(client, request, expected):
    client.sendall(request)
    actual = response(client)
    assert actual == expected, f"expected {expected!r}, received {actual!r}"


def wait_for_server(process, port):
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        if process.poll() is not None:
            stderr = process.stderr.read().decode(errors="replace")
            raise AssertionError(f"server exited during startup: {stderr}")
        try:
            probe = connect(port)
            probe.close()
            return
        except OSError:
            time.sleep(0.05)
    raise AssertionError("server did not start listening within 8 seconds")


def expect_file(path, expected):
    assert path.read_bytes() == expected, f"{path.name} contents changed unexpectedly"


def test_startup_validation(directory):
    missing_directory = str(directory / "does-not-exist")
    invalid_arguments = [
        ["1"],
        ["", missing_directory],
        ["0", missing_directory],
        ["-1", missing_directory],
        ["65536", missing_directory],
        ["+1", missing_directory],
        [" 1", missing_directory],
        ["1x", missing_directory],
        ["1", missing_directory, "extra"],
    ]
    for arguments in invalid_arguments:
        result = subprocess.run(
            [str(SERVER), *arguments],
            cwd=ROOT,
            capture_output=True,
            timeout=TIMEOUT,
        )
        assert result.returncode != 0
        assert b"Usage:" in result.stderr, (
            f"invalid arguments {arguments!r} did not print usage: "
            f"{result.stderr!r}"
        )

    for port in ("1", "65535"):
        result = subprocess.run(
            [str(SERVER), port, missing_directory],
            cwd=ROOT,
            capture_output=True,
            timeout=TIMEOUT,
        )
        assert result.returncode != 0
        assert b"Usage:" not in result.stderr, (
            f"boundary port {port} was rejected as invalid: {result.stderr!r}"
        )
        assert b"Failed to create server:" in result.stderr


def assert_listing(client, expected):
    client.sendall(b"LI|")
    wire = response(client)
    fields = wire.split(b"|", 2)
    assert len(fields) == 3 and fields[0] == b"TX"
    body = fields[2][:-1]
    assert int(fields[1]) == len(body)
    lines = body.splitlines()
    actual = {}
    for line in lines:
        status, name = line[:1], line[2:]
        assert len(line) >= 3 and line[1:2] == b" "
        assert name not in actual
        actual[name] = status
    expected_bytes = {name.encode(): status for name, status in expected.items()}
    assert actual == expected_bytes, f"expected {expected_bytes}, got {actual}"


def test_concurrent_access(port, directory):
    shared = directory / "shared.dat"
    shared.write_bytes(b"do not truncate on conflict")
    (directory / "other.dat").write_bytes(b"independent")
    idle = connect(port)
    first = connect(port)
    second = connect(port)
    writer = connect(port)
    try:
        command(first, b"OP|R|1|shared.dat|", b"OK|")
        command(first, b"OP|R|2|other.dat|", b"OK|")
        command(second, b"OP|R|1|shared.dat|", b"OK|")

        command(writer, b"OP|W|9|shared.dat|", b"ER|13|")
        expect_file(shared, b"do not truncate on conflict")
        command(writer, b"OP|R|9|other.dat|", b"OK|")
        command(writer, b"CL|9|", b"OK|")

        assert_listing(first, {"other.dat": b"r", "shared.dat": b"r"})
        command(first, b"CL|1|", b"OK|")
        command(writer, b"OP|W|9|shared.dat|", b"ER|13|")
        command(second, b"CL|1|", b"OK|")
        command(writer, b"OP|W|9|shared.dat|", b"OK|")

        expect_file(shared, b"")
        command(writer, b"WR|9|7|updated|", b"OK|")
        command(first, b"OP|R|3|shared.dat|", b"ER|14|")
        command(first, b"OP|W|3|shared.dat|", b"ER|14|")
        expect_file(shared, b"updated")
        assert_listing(first, {"other.dat": b"r", "shared.dat": b"w"})

        command(writer, b"CL|9|", b"OK|")
        command(first, b"OP|R|3|shared.dat|", b"OK|")
        command(first, b"RE|3|7|", b"TX|7|updated|")
        command(first, b"CL|3|", b"OK|")

        command(first, b"OP|R|4|other.dat|", b"OK|")
        command(first, b"RE|4|99|", b"TX|11|independent|")
        command(first, b"RE|4|1|", b"TX|0||")
        command(first, b"WR|4|1|x|", b"ER|12|")
        command(first, b"CL|4|", b"OK|")
    finally:
        idle.close()
        first.close()
        second.close()
        writer.close()


def test_fragmented_pipelined_and_large_data(port, directory):
    client = connect(port)
    try:
        fragments = (b"OP|W|20|payload.bin|", b"WR|20|4|a|\x00b|",
                     b"CL|20|", b"OP|R|21|payload.bin|",
                     b"RE|21|4|", b"RE|21|2|", b"CL|21|")
        for fragment in fragments:
            client.sendall(fragment[:2])
            time.sleep(0.005)
            client.sendall(fragment[2:])
        expected = [b"OK|", b"OK|", b"OK|", b"OK|",
                    b"TX|4|a|\x00b|", b"TX|0||", b"OK|"]
        for item in expected:
            actual = response(client)
            assert actual == item, f"expected {item!r}, got {actual!r}"

        body = bytes((i * 37) % 256 for i in range(160_000))
        client.sendall(b"OP|W|30|large.bin|")
        assert response(client) == b"OK|"
        client.sendall(b"WR|30|" + str(len(body)).encode() + b"|" + body + b"|")
        assert response(client) == b"OK|"
        client.sendall(b"CL|30|OP|R|31|large.bin|RE|31|" +
                       str(len(body)).encode() + b"|RE|31|1|CL|31|")
        assert response(client) == b"OK|"
        assert response(client) == b"OK|"
        assert response(client) == (
            b"TX|" + str(len(body)).encode() + b"|" + body + b"|"
        )
        assert response(client) == b"TX|0||"
        assert response(client) == b"OK|"
        expect_file(directory / "large.bin", body)
    finally:
        client.close()


def test_disconnect_releases_open_claim(port, directory):
    data_path = directory / "disconnect.dat"
    data_path.write_bytes(b"before")
    abandoned = connect(port)
    command(abandoned, b"OP|W|40|disconnect.dat|", b"OK|")
    command(abandoned, b"WR|40|5|after|", b"OK|")
    abandoned.close()

    deadline = time.monotonic() + 4
    while True:
        checker = connect(port)
        checker.sendall(b"OP|R|41|disconnect.dat|")
        result = response(checker)
        if result == b"OK|":
            command(checker, b"RE|41|5|", b"TX|5|after|")
            command(checker, b"CL|41|", b"OK|")
            checker.close()
            break
        checker.close()
        assert result == b"ER|14|", f"unexpected claim result: {result!r}"
        if time.monotonic() >= deadline:
            raise AssertionError("disconnect did not release writer claim")
        time.sleep(0.02)


def test_malformed_message_disconnects(port):
    client = connect(port)
    client.sendall(b"BAD|")
    assert response(client) == b"ER|01|"
    assert client.recv(1) == b""
    client.close()


def test_shutdown_with_connected_clients(process, port):
    clients = [connect(port) for _ in range(4)]
    try:
        process.send_signal(signal.SIGTERM)
        process.wait(timeout=6)
        assert process.returncode == 0, f"server exited with {process.returncode}"
        for client in clients:
            try:
                closed = client.recv(1) == b""
            except ConnectionResetError:
                closed = True
            assert closed, "connected client stayed open at shutdown"
    finally:
        for client in clients:
            client.close()


def main():
    if not SERVER.exists():
        raise SystemExit("nfsd binary is missing; run make before this test")

    with tempfile.TemporaryDirectory(prefix="nfs-integration-") as root:
        directory = Path(root)
        test_startup_validation(directory)
        port = reserve_port()
        process = subprocess.Popen(
            [str(SERVER), str(port), str(directory)],
            cwd=ROOT,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
        )
        try:
            wait_for_server(process, port)
            test_concurrent_access(port, directory)
            test_fragmented_pipelined_and_large_data(port, directory)
            test_disconnect_releases_open_claim(port, directory)
            test_malformed_message_disconnects(port)
            test_shutdown_with_connected_clients(process, port)
            stderr = process.stderr.read().decode(errors="replace")
            if "AddressSanitizer" in stderr or "runtime error:" in stderr:
                raise AssertionError(f"sanitizer reported an issue:\n{stderr}")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait(timeout=5)
            process.stderr.close()

    print("network file-service integration tests passed")


if __name__ == "__main__":
    main()
