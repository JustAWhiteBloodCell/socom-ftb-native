import contextlib
import io
import os
import unittest
from unittest import mock

import psp
from wsclient import HarnessError


class GraphicsTest(unittest.TestCase):
    def wanted(self, asked, variable):
        with mock.patch.dict(os.environ):
            os.environ.pop("HARNESS_GRAPHICS", None)
            if variable is not None:
                os.environ["HARNESS_GRAPHICS"] = variable
            return psp.wanted_graphics(asked)

    def test_order(self):
        self.assertEqual(self.wanted(None, None), "vulkan")
        self.assertEqual(self.wanted(None, ""), "vulkan")
        self.assertEqual(self.wanted(None, "null"), "null")
        for variable in (None, "vulkan", "null", "nonsense"):
            self.assertEqual(self.wanted("software", variable), "software")

    def test_unknown(self):
        with self.assertRaisesRegex(HarnessError, "HARNESS_GRAPHICS is opengl"):
            self.wanted(None, "opengl")
        with self.assertRaisesRegex(HarnessError, "graphics is gles"):
            self.wanted("gles", None)


class LaunchTest(unittest.TestCase):
    def launched(self, graphics, there):
        asked = []

        def start(disc, graphics, *rest):
            asked.append(graphics)
            return ("process", "client", 1) if graphics in there else None
        said = io.StringIO()
        with mock.patch.object(psp, "start", start), mock.patch.object(psp, "stop") as stop, contextlib.redirect_stderr(said):
            with psp.launch("disc", graphics=graphics) as machine:
                got = machine.graphics
            stop.assert_called_once_with("process", "client", 1)
        return got, asked, said.getvalue()

    def test_there(self):
        self.assertEqual(self.launched("vulkan", ("vulkan", "software")), ("vulkan", ["vulkan"], ""))
        self.assertEqual(self.launched("software", ("vulkan", "software")), ("software", ["software"], ""))

    def test_no_vulkan(self):
        got, asked, said = self.launched("vulkan", ("software",))
        self.assertEqual((got, asked), ("software", ["vulkan", "software"]))
        self.assertIn("no Vulkan", said)

    def test_nothing(self):
        with self.assertRaisesRegex(HarnessError, "no software"):
            self.launched("vulkan", ())
        with self.assertRaisesRegex(HarnessError, "no null"):
            self.launched("null", ("software",))


class PauseTest(unittest.TestCase):
    class Deaf:
        """Hears only the last of so many requests."""
        def __init__(self, requests):
            self.left, self.sent = requests, 0

        def call(self, event):
            return {"stepping": self.left == 0}

        def send(self, event):
            assert event == "cpu.stepping"
            self.sent += 1
            self.left -= 1

    def test_asks_again(self):
        for requests in (0, 1, 3):
            client = self.Deaf(requests)
            psp.Psp(client, "vulkan").pause()
            self.assertEqual(client.sent, requests)

    def test_gives_up(self):
        clock = iter(range(1000))
        with mock.patch.object(psp.time, "monotonic", lambda: next(clock)), self.assertRaisesRegex(HarnessError, "does not stop"):
            psp.Psp(self.Deaf(10 ** 9), "vulkan").pause()


if __name__ == "__main__":
    unittest.main()
