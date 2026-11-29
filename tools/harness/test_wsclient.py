import json
import socket
import time
import unittest

from wsclient import Client, HarnessError, encode_frame


def server_frame(text, fin=True, opcode=1):
    data = text.encode()
    head = bytes([(0x80 if fin else 0) | opcode])
    head += bytes([len(data)]) if len(data) < 126 else bytes([126]) + len(data).to_bytes(2, "big")
    return head + data


class ClientTest(unittest.TestCase):
    def setUp(self):
        ours, self.peer = socket.socketpair()
        self.client = Client(ours)
        self.addCleanup(ours.close)
        self.addCleanup(self.peer.close)

    def test_call_keeps_broadcasts(self):
        for m in ({"event": "cpu.stepping"}, {"event": "cpu.status", "ticket": 1, "pc": 4}):
            self.peer.sendall(server_frame(json.dumps(m)))
        self.assertEqual(self.client.call("cpu.status")["pc"], 4)
        self.assertEqual(self.client.wait_event("cpu.stepping")["event"], "cpu.stepping")

    def test_error_is_raised(self):
        self.peer.sendall(server_frame('{"event":"error","message":"no","ticket":1}'))
        with self.assertRaisesRegex(HarnessError, "no"):
            self.client.call("x")

    def test_fragments_and_long_frames(self):
        text = json.dumps({"event": "e", "pad": "x" * 300})
        self.peer.sendall(server_frame(text[:50], fin=False) + server_frame(text[50:], opcode=0))
        self.assertEqual(len(self.client.recv(time.monotonic() + 5)["pad"]), 300)

    def test_timeout_keeps_a_split_frame(self):
        frame = server_frame('{"event":"e"}')
        self.peer.sendall(frame[:5])
        with self.assertRaises(HarnessError):
            self.client.recv(time.monotonic() + 0.1)
        self.peer.sendall(frame[5:])
        self.assertEqual(self.client.recv(time.monotonic() + 5)["event"], "e")

    def test_frames_are_masked(self):
        self.assertEqual(encode_frame(1, b"ab", b"\1\2\3\4"), b"\x81\x82\1\2\3\4" + bytes([0x61 ^ 1, 0x62 ^ 2]))


if __name__ == "__main__":
    unittest.main()
