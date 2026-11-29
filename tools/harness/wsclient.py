"""Minimal WebSocket client for PPSSPP's debugger (text frames, loopback). Standard library only."""
import base64
import json
import os
import socket
import struct
import time


class HarnessError(Exception):
    pass


def encode_frame(opcode, payload, mask):
    head = bytes([0x80 | opcode])
    size = len(payload)
    if size < 126:
        head += bytes([0x80 | size])
    elif size < 65536:
        head += bytes([0x80 | 126]) + struct.pack(">H", size)
    else:
        head += bytes([0x80 | 127]) + struct.pack(">Q", size)
    return head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(payload))


class Client:
    def __init__(self, sock):
        self.sock = sock
        self.buf = b""
        self.partial = b""
        self.ticket = 0
        self.events = []  # broadcasts seen while waiting for something else

    @classmethod
    def connect(cls, port, timeout=10):
        client = cls(socket.create_connection(("127.0.0.1", port), timeout))
        key = base64.b64encode(os.urandom(16)).decode()
        client.sock.sendall((f"GET /debugger HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nUpgrade: websocket\r\n"
                             f"Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n"
                             "Sec-WebSocket-Protocol: debugger.ppsspp.org\r\n\r\n").encode())
        while b"\r\n\r\n" not in client.buf:
            client._fill()
        head, client.buf = client.buf.split(b"\r\n\r\n", 1)
        if b" 101 " not in head.split(b"\r\n")[0] + b" ":
            raise HarnessError(f"not a debugger: {head[:80]!r}")
        return client

    def close(self):
        self.sock.close()

    def _fill(self):
        data = self.sock.recv(65536)
        if not data:
            raise HarnessError("PPSSPP closed the connection")
        self.buf += data

    def _take(self, n):
        # Consume only once all of it is here, so a timeout never loses half a frame.
        while len(self.buf) < n:
            self._fill()

    def _frame(self):
        self._take(2)
        size, at = self.buf[1] & 0x7F, 2
        if size == 126:
            self._take(4)
            size, at = struct.unpack(">H", self.buf[2:4])[0], 4
        elif size == 127:
            self._take(10)
            size, at = struct.unpack(">Q", self.buf[2:10])[0], 10
        self._take(at + size)
        first, payload = self.buf[0], self.buf[at:at + size]
        self.buf = self.buf[at + size:]
        return first, payload

    def recv(self, deadline):
        while True:
            left = deadline - time.monotonic()
            if left <= 0:
                raise HarnessError("timed out waiting for PPSSPP")
            self.sock.settimeout(left)
            try:
                first, payload = self._frame()
            except TimeoutError:
                continue
            opcode = first & 0x0F
            if opcode == 8:
                raise HarnessError("PPSSPP closed the connection")
            if opcode == 9:
                self.sock.sendall(encode_frame(10, payload, os.urandom(4)))
            elif opcode in (0, 1):
                self.partial += payload
                if first & 0x80:
                    message, self.partial = self.partial, b""
                    return json.loads(message)

    def send(self, event, **params):
        self.ticket += 1
        data = json.dumps({"event": event, "ticket": self.ticket, **params}).encode()
        self.sock.sendall(encode_frame(1, data, os.urandom(4)))
        return self.ticket

    def call(self, event, timeout=30, **params):
        ticket = self.send(event, **params)
        deadline = time.monotonic() + timeout
        while True:
            message = self.recv(deadline)
            if message.get("ticket") != ticket:
                self.events.append(message)
            elif message["event"] == "error":
                raise HarnessError(f"{event}: {message['message']}")
            else:
                return message

    def wait_event(self, name, timeout=30):
        deadline = time.monotonic() + timeout
        while True:
            for i, message in enumerate(self.events):
                if message["event"] == name and "ticket" not in message:
                    return self.events.pop(i)
            self.events.append(self.recv(deadline))
