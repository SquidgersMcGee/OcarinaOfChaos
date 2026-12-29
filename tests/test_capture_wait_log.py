"""A capture's GPU wait for its late pages is timed apart from its other work, and the 600-take log line names it.

Before, the wait sat inside "retires and stamps": with a small mirror budget (RX_VK_MIRROR_MB=1024 on an 8 GB card) that
part read 2.4-3 ms a capture, six captures a frame, and nothing said it was the replay thread waiting for the GPU (issue 995).

python -I -B tests/test_capture_wait_log.py
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def block(text, marker):
    start = text.index(marker)
    end = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


class CaptureWaitLogTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        mem = (ROOT / "gpu" / "vk" / "vk_memory.cpp").read_text(encoding="utf-8")
        cls.take = block(mem, "bool take_capture(")

    def test_the_late_page_wait_is_timed_on_its_own(self):
        late = block(self.take, "if (c->late_value && c->map)")
        self.assertEqual(late.count("vk_timeline_wait("), 1)
        wait = late.index("vk_timeline_wait(v);")
        self.assertIn("uint64_t v = c->late_value;", late[:wait])
        self.assertRegex(late[:wait], r"const auto tw = std::chrono::steady_clock::now\(\);\s*$")
        self.assertRegex(late[wait:], r"const double waited = std::chrono::duration<double, std::milli>\(std::chrono::steady_clock::now\(\) - tw\)")
        self.assertIn("st_tk_late += waited;", late[wait:])
        self.assertIn("st_tk_late_n++", late[wait:])

    def test_retires_and_stamps_start_after_the_lock(self):
        lock = self.take.index("std::lock_guard lk(pools_mu);")
        self.assertIn("st_tk_lock +=", self.take[lock:lock + 300])
        self.assertRegex(self.take, r"st_tk_stamp \+= std::chrono::duration<double, std::milli>\(tk1 - tk_locked\)")

    def test_the_log_line_names_the_wait_and_resets_it(self):
        line = re.search(r'logf\("vk: a capture taken \(ms\):.*?\);\n', self.take, re.S).group(0)
        self.assertIn("GPU wait for late pages", line)
        self.assertIn("pools lock", line)
        self.assertIn("st_tk_late / 600", line)
        self.assertRegex(self.take, r"st_tk_late = st_tk_lock = 0, st_tk_late_n = 0;")


if __name__ == "__main__":
    unittest.main()
