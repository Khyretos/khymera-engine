#!/usr/bin/env python3
"""tools/ci/run_test_parts.py: every test runs once, a failure is tried again by itself, a crash always fails the run."""
import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "run_test_parts.py"

# A stand-in for a GoogleTest program: eight tests, the same environment and the same lines. BUSY fails only beside others.
FAKE = """\
#!{python}
import os, sys
names = [f"Fake.T{{i}}" for i in range(8)]
only = os.environ.get("GTEST_FILTER")
total, index = int(os.environ.get("GTEST_TOTAL_SHARDS", "1")), int(os.environ.get("GTEST_SHARD_INDEX", "0"))
mine = [only] if only else names[index::total]
bad = []
for n in mine:
    with open({ran!r}, "a") as f: f.write(n + "\\n")
    print("[ RUN      ]", n, flush=True)
    if n == {crash!r}: os.abort()
    fails = n == {fails!r} or (n == {busy!r} and not only)
    print("[  FAILED  ]" if fails else "[       OK ]", n, "(1 ms)")
    if fails: bad.append(n)
print(f"[==========] {{len(mine)}} tests from 1 test suite ran. (1 ms total)")
print(f"[  PASSED  ] {{len(mine) - len(bad)}} test{{'' if len(mine) - len(bad) == 1 else 's'}}.")
if bad:
    print(f"[  FAILED  ] {{len(bad)}} tests, listed below:")
    for n in bad: print("[  FAILED  ]", n)
sys.exit(1 if bad else 0)
"""


class RunTestParts(unittest.TestCase):
    def run_fake(self, parts=3, crash="", fails="", busy=""):
        with tempfile.TemporaryDirectory() as tmp:
            ran = Path(tmp) / "ran.txt"
            fake = Path(tmp) / "fake_tests"
            fake.write_text(textwrap.dedent(FAKE).format(python=sys.executable, ran=str(ran), crash=crash, fails=fails, busy=busy), encoding="utf-8")
            fake.chmod(0o755)
            r = subprocess.run([sys.executable, str(SCRIPT), str(fake), "--jobs", "2", "--parts", str(parts)], capture_output=True, text=True)
            return r.returncode, r.stdout, sorted(ran.read_text(encoding="utf-8").split())

    def test_every_test_runs_once(self):
        code, out, ran = self.run_fake()
        self.assertEqual(code, 0, out)
        self.assertEqual(ran, [f"Fake.T{i}" for i in range(8)])
        self.assertIn("all tests pass", out)

    def test_a_test_that_fails_twice_fails_the_run(self):
        code, out, ran = self.run_fake(fails="Fake.T5")
        self.assertEqual(code, 1, out)
        self.assertEqual(ran.count("Fake.T5"), 2)
        self.assertIn("Fake.T5: failed twice", out)

    def test_a_test_that_passes_by_itself_is_named(self):
        code, out, _ = self.run_fake(busy="Fake.T2")
        self.assertEqual(code, 0, out)
        self.assertIn("Fake.T2: failed beside the others, passed by itself", out)

    def test_a_crash_fails_the_run_even_after_a_test_that_would_pass_again(self):
        code, out, _ = self.run_fake(parts=2, crash="Fake.T6", busy="Fake.T2")
        self.assertEqual(code, 1, out)
        self.assertIn("part 1 of 2 stopped before its end", out)
        self.assertIn("[ RUN      ] Fake.T6", out)


if __name__ == "__main__":
    unittest.main()
