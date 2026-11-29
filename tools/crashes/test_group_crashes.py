#!/usr/bin/env python3
"""group_crashes.py puts the same crash together whatever the run's addresses were."""
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import group_crashes as g  # noqa: E402

LINUX = """khy crash report
app: My Game
engine: khy 0.1
reason: SIGSEGV (invalid memory access) at 0x{addr}
time: {time} (unix seconds)
gpu: {gpu}

-- backtrace (most recent call first; use addr2line -e <binary> to read the addresses) --
./games/my_game(_ZN3khy5crash12signalHandlerEi+0x40) [0x{a1}]
/lib/x86_64-linux-gnu/libc.so.6(+0x3c050) [0x{a2}]
./games/my_game(+0x27ab19) [0x{a3}]
./games/my_game(+0x1a2b3c) [0x{a4}]
./games/my_game(_ZN3khy5Cloth4stepEf+0x55) [0x{a5}]
./games/my_game(+0x1111) [0x{a6}]
./games/my_game(+0x2222) [0x{a7}]

-- last log lines --
[2026-11-23 06:00:00.000][engine][x][My Game][info]: hi
"""


def report(addr="0", time="1793139208", gpu="RADV", base=0x557c64e00000):
    return LINUX.format(addr=addr, time=time, gpu=gpu, a1=f"{base+1:x}", a2=f"{base+2:x}", a3=f"{base+3:x}", a4=f"{base+4:x}",
                        a5=f"{base+5:x}", a6=f"{base+6:x}", a7=f"{base+7:x}")


def put(root, day, player, name, text):
    d = os.path.join(root, day, player)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, name), "w") as f:
        f.write(text)


class GroupCrashes(unittest.TestCase):
    def test_the_same_crash_in_two_runs_has_one_signature(self):
        h1, f1 = g.parse(report(base=0x557c64e00000))
        h2, f2 = g.parse(report(base=0x7f1200000000, addr="8"))
        self.assertEqual(g.signature(h1, f1), g.signature(h2, f2))

    def test_the_handler_and_the_c_library_do_not_count(self):
        h, f = g.parse(report())
        sig = g.signature(h, f)
        self.assertNotIn("signalHandler", sig)
        self.assertNotIn("libc", sig)
        self.assertIn("my_game+0x27ab19", sig)

    def test_exception_messages_lose_their_numbers(self):
        self.assertEqual(g.reason_kind("uncaught exception: slot 17 of 32 is bad"), "uncaught exception: slot # of # is bad")
        self.assertEqual(g.reason_kind("SIGSEGV (invalid memory access) at 0x10"), "SIGSEGV (invalid memory access)")

    def test_windows_frames_are_read(self):
        name, _raw = g.frame_name("#3  game.exe+0x1a2b3c (preferred 0x140000000)")
        self.assertEqual(name, "game.exe+0x1a2b3c")

    def test_a_folder_of_reports_is_grouped_and_the_page_is_written(self):
        with tempfile.TemporaryDirectory() as tmp:
            put(tmp, "2026-11-22", "anna", "crash-1793139208-100.txt", report(time="1793139208"))
            put(tmp, "2026-11-23", "bram", "crash-1793200000-200.txt", report(time="1793200000", base=0x7f0000000000, gpu="NVIDIA"))
            other = report().replace("+0x27ab19", "+0x9999")
            put(tmp, "2026-11-23", "anna", "crash-1793200001-300.txt", other)
            put(tmp, "2026-11-23", "anna", "notes.txt", "not a report")
            groups = g.group(tmp)
            self.assertEqual([x["reports"] for x in groups], [2, 1])
            self.assertEqual(groups[0]["players"], ["anna", "bram"])
            self.assertEqual(groups[0]["gpus"], ["NVIDIA", "RADV"])
            self.assertEqual(groups[0]["first"], 1793139208)
            self.assertEqual(groups[0]["last"], 1793200000)
            self.assertEqual(g.main([tmp]), 0)
            with open(os.path.join(tmp, "groups", "groups.json")) as f:
                self.assertEqual(len(json.load(f)), 2)
            with open(os.path.join(tmp, "groups", "index.html")) as f:
                page = f.read()
            self.assertIn("3 reports in 2 groups", page)
            self.assertEqual(g.main([tmp]), 0)  # the groups folder is not read as reports on a second run


if __name__ == "__main__":
    unittest.main()
