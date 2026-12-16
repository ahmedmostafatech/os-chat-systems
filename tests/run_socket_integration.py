"""Exercise the real server, wire protocol, backend, and GUI without external packages."""

import argparse
import ctypes
from ctypes import wintypes
import os
import queue
import re
import socket
import struct
import subprocess
import threading
import time


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def frame(kind, payload=b""):
    return b"OSC1" + struct.pack("!BBH", kind, 0, len(payload)) + payload


def exact(peer, count):
    data = bytearray()
    while len(data) < count:
        part = peer.recv(count - len(data))
        if not part:
            raise EOFError("Connection closed during frame")
        data.extend(part)
    return bytes(data)


def receive(peer):
    magic, kind, reserved, size = struct.unpack("!4sBBH", exact(peer, 8))
    check(magic == b"OSC1" and reserved == 0 and size <= 512, "Invalid server frame")
    return kind, exact(peer, size)


def until(peer, kind):
    for _ in range(64):
        actual, payload = receive(peer)
        if actual == kind:
            return payload
        check(actual != 6, f"Server error {payload!r}")
    raise AssertionError(f"Missing frame type {kind}")


def users(payload):
    count = payload[0]
    result = []
    offset = 1
    for _ in range(count):
        size = payload[offset]
        result.append(payload[offset + 1:offset + size + 1].decode("utf-8"))
        offset += size + 1
    check(offset == len(payload), "Malformed user list")
    return result


def expect_users(peer, expected):
    for _ in range(64):
        if set(users(until(peer, 5))) == set(expected):
            return
    raise AssertionError("Membership update was missing")


def connect(port, name, fragmented=False):
    peer = socket.create_connection(("127.0.0.1", port), timeout=8)
    try:
        hello = frame(1, name.encode("utf-8"))
        if fragmented:
            peer.sendall(hello[:3])
            time.sleep(0.03)
            for byte in hello[3:]:
                peer.sendall(bytes([byte]))
        else:
            peer.sendall(hello)
        check(until(peer, 2) == b"", "Welcome payload was not empty")
        return peer
    except BaseException:
        peer.close()
        raise


def expect_message(peer, expected_sender, expected_text):
    payload = until(peer, 4)
    timestamp = struct.unpack("!Q", payload[:8])[0]
    size = payload[8]
    sender = payload[9:9 + size].decode("utf-8")
    text = payload[9 + size:].decode("utf-8")
    check(timestamp > 0 and sender == expected_sender and text == expected_text,
          f"Unexpected message {sender!r} {text!r}")


def expect_rejected(port, data):
    with socket.create_connection(("127.0.0.1", port), timeout=8) as peer:
        peer.sendall(data)
        check(bool(until(peer, 6)), "Rejection did not provide an error")
        check(peer.recv(1) == b"", "Rejected connection stayed open")


def wire_tests(port):
    with connect(port, "WireAhmed", fragmented=True) as first:
        expect_users(first, ["WireAhmed"])
        with connect(port, "WireAlaa") as second:
            expect_users(first, ["WireAhmed", "WireAlaa"])
            expect_users(second, ["WireAhmed", "WireAlaa"])
            first.sendall(frame(3, b"first") + frame(3, b"second"))
            for peer in (first, second):
                expect_message(peer, "WireAhmed", "first")
                expect_message(peer, "WireAhmed", "second")
            second.sendall(frame(3, "أهلا يا أحمد".encode("utf-8")))
            for peer in (first, second):
                expect_message(peer, "WireAlaa", "أهلا يا أحمد")
        expect_users(first, ["WireAhmed"])
        for bad in (b"BAD!\x01\x00\x00\x01X", frame(99), frame(1, b""),
                    frame(1, b" " * 3), frame(1, b"A\x00B"), frame(1, b"x" * 32),
                    frame(1, b"WireAhmed"), b"OSC1\x01\x01\x00\x01X",
                    b"OSC1\x01\x00\x02\x01"):
            expect_rejected(port, bad)
        with socket.create_connection(("127.0.0.1", port), timeout=8) as stalled:
            stalled.sendall(frame(1, b"Incomplete")[:-2])
            first.sendall(frame(3, b"Responsive while another peer stalls"))
            expect_message(first, "WireAhmed", "Responsive while another peer stalls")
            check(bool(until(stalled, 6)), "Incomplete handshake did not time out")
            check(stalled.recv(1) == b"", "Timed-out handshake stayed open")
        for index in range(24):
            with connect(port, f"Reconnect{index}") as temporary:
                expect_users(temporary, ["WireAhmed", f"Reconnect{index}"])
            expect_users(first, ["WireAhmed"])
        for index, bad in enumerate((frame(3), frame(3, b"x" * 256), frame(3, b"A\x00B"),
                                     frame(7, b"unexpected"), frame(1, b"SecondHello"), frame(4))):
            with connect(port, f"BadPayload{index}") as temporary:
                expect_users(temporary, ["WireAhmed", f"BadPayload{index}"])
                temporary.sendall(bad)
                check(bool(until(temporary, 6)), "Invalid client payload did not report error")
                check(temporary.recv(1) == b"", "Invalid client payload stayed connected")
            expect_users(first, ["WireAhmed"])
        first.sendall(frame(7))
        check(first.recv(1) == b"", "Goodbye did not close connection")
    print("PASS TCP fragmentation/coalescing, UTF-8, malformed frames, bounds, stalled peer, abrupt leave, slot reuse",
          flush=True)


def backend_protocol_tests(client_path):
    invalid_frames = (
        b"BAD!\x04\x00\x00\x00",
        frame(5, b"\x01\x04oopsEXTRA"),
        frame(4, b"short"),
        b"OSC1\x04\x00\x02\x01",
        frame(4, b"incomplete")[:-3],
    )
    for bad in invalid_frames:
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen(1)
            listener.settimeout(10)
            client = Process([client_path, str(listener.getsockname()[1]), "--protocol-test"])
            try:
                with listener.accept()[0] as peer:
                    peer.settimeout(8)
                    check(receive(peer) == (1, b"ProtocolUser"), "Backend sent invalid Hello")
                    name = b"ProtocolUser"
                    message = struct.pack("!Q", int(time.time())) + bytes([len(name)]) + name
                    message += b"Fragmented server response"
                    data = frame(2) + frame(5, bytes([1, len(name)]) + name) + frame(4, message)
                    for offset in range(0, len(data), 3):
                        peer.sendall(data[offset:offset + 3])
                    peer.sendall(bad)
                    peer.shutdown(socket.SHUT_WR)
                    check(client.process.wait(timeout=12) == 0,
                          "Backend protocol test failed\n" + "\n".join(client.output))
            finally:
                client.stop()
    print("PASS backend receives fragmented/coalesced server frames and reports malformed/truncated data on reader",
          flush=True)


def cli_tests(server_path, cli_path):
    server = Process([server_path, "--port", "0"])
    first = None
    second = None
    try:
        port = int(server.wait_line(r"Listening on 127\.0\.0\.1:(\d+)").group(1))
        first = Process([cli_path, "CliAhmed", "127.0.0.1", str(port)])
        first.wait_line(r"Users:.*CliAhmed")
        second = Process([cli_path, "CliAlaa", "127.0.0.1", str(port)])
        first.wait_line(r"Users:.*CliAhmed.*CliAlaa")
        second.wait_line(r"Users:.*CliAhmed.*CliAlaa")
        first.process.stdin.write("Hello through CLI\n")
        first.process.stdin.flush()
        for peer in (first, second):
            peer.wait_line(r"CliAhmed: Hello through CLI")
        second.process.stdin.write("/quit\n")
        second.process.stdin.flush()
        check(second.process.wait(timeout=8) == 0, "CLI /quit did not exit")
        first.wait_line(r"Users: CliAhmed$")
        server.process.stdin.write("/quit\n")
        server.process.stdin.flush()
        check(server.process.wait(timeout=8) == 0, "CLI server did not exit")
        check(first.process.wait(timeout=8) == 0,
              "Idle CLI did not exit when server closed while stdin stayed open")
        print("PASS two CLI processes exchange chat, update users, quit, and exit on server shutdown with stdin open",
              flush=True)
    finally:
        if second:
            second.stop()
        if first:
            first.stop()
        server.stop()


class Process:
    def __init__(self, arguments):
        flags = subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0
        self.process = subprocess.Popen(arguments, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                                        errors="replace", creationflags=flags)
        self.lines = queue.Queue()
        self.output = []
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        for line in self.process.stdout:
            self.output.append(line.rstrip())
            self.lines.put(line.rstrip())
        self.lines.put(None)

    def wait_line(self, pattern, timeout=15):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            line = self.lines.get(timeout=max(0.01, deadline - time.monotonic()))
            check(line is not None, f"Process exited before {pattern!r}\n" + "\n".join(self.output))
            match = re.search(pattern, line)
            if match:
                return match
        raise TimeoutError(f"Missing output {pattern!r}")

    def stop(self):
        if self.process.poll() is None:
            try:
                self.process.stdin.write("/quit\n")
                self.process.stdin.flush()
                self.process.wait(timeout=8)
            except (OSError, subprocess.TimeoutExpired):
                self.process.kill()
                self.process.wait(timeout=8)
        self.reader.join(timeout=3)
        self.process.stdin.close()
        self.process.stdout.close()


def gui_smoke(path):
    process = subprocess.Popen([path])
    try:
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        user32.EnumWindows.argtypes = [callback_type, wintypes.LPARAM]
        user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
        user32.IsWindowVisible.argtypes = [wintypes.HWND]
        user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
        window = None
        deadline = time.monotonic() + 10
        while window is None and time.monotonic() < deadline:
            check(process.poll() is None, "GUI exited before showing a window")
            found = []

            @callback_type
            def collect(handle, _):
                pid = wintypes.DWORD()
                user32.GetWindowThreadProcessId(handle, ctypes.byref(pid))
                if pid.value == process.pid and user32.IsWindowVisible(handle):
                    found.append(handle)
                return True

            user32.EnumWindows(collect, 0)
            if found:
                window = found[0]
            else:
                time.sleep(0.05)
        check(window is not None, "GUI did not create a visible window")
        user32.PostMessageW(window, 0x0010, 0, 0)
        check(process.wait(timeout=8) == 0, "GUI did not close cleanly")
        print("PASS real Win32/D3D11 GUI startup and WM_CLOSE shutdown", flush=True)
    finally:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=8)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", required=True)
    parser.add_argument("--client", required=True)
    parser.add_argument("--cli", required=True)
    parser.add_argument("--gui")
    args = parser.parse_args()
    server = Process([args.server, "--host", "127.0.0.1", "--port", "0"])
    client = None
    try:
        port = int(server.wait_line(r"Listening on 127\.0\.0\.1:(\d+)").group(1))
        wire_tests(port)
        client = Process([args.client, str(port)])
        client.wait_line(r"READY_FOR_SHUTDOWN", timeout=35)
        server.process.stdin.write("/quit\n")
        server.process.stdin.flush()
        check(server.process.wait(timeout=8) == 0, "Server did not shut down cleanly")
        check(client.process.wait(timeout=12) == 0, "Backend integration failed")
        client.reader.join(timeout=3)
        for line in client.output:
            if line != "READY_FOR_SHUTDOWN":
                print(line, flush=True)
        backend_protocol_tests(args.client)
        cli_tests(args.server, args.cli)
        if args.gui and os.name == "nt":
            gui_smoke(args.gui)
        print("PASS all owned child processes exited cleanly", flush=True)
    finally:
        if client:
            client.stop()
        server.stop()


if __name__ == "__main__":
    main()
