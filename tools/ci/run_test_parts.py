#!/usr/bin/env python3
"""Runs a GoogleTest program in parts next to each other, one per processor (docs/BUILDING.md).

    python3 tools/ci/run_test_parts.py build/bin/tests/khy_tests

The unoptimized suite takes about two hours one test after another on GitHub's four-processor machine; with the coverage
build's run after it the job goes past the six hours GitHub gives one, and is stopped. Every test still runs, once, in
one of the parts (GoogleTest's own GTEST_TOTAL_SHARDS), and every line a part prints is in the output.

A few tests measure time, and a neighbour on the same processor can make them fail. So a test that failed is run once
more by itself when everything else is done: failing again, it fails the run; passing, it is named in the last lines. A
part that crashed or never finished always fails the run.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

FAILED = re.compile(r"^\[  FAILED  \] ([^\s,]+)(?:, where .*)?(?: \(\d+ ms\))?$", re.M)


def run(program, env, log):
    with open(log, "wb") as out:
        code = subprocess.run([program], env={**os.environ, **env}, stdout=out, stderr=subprocess.STDOUT).returncode
    return code, log.read_text(encoding="utf-8", errors="replace")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("program")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1, help="parts running at the same time (default: one per processor)")
    ap.add_argument("--parts", type=int, default=0, help="how many parts (default: six per job, so one slow part does not hold the rest)")
    args = ap.parse_args()
    program = str(Path(args.program).resolve())
    parts = args.parts or args.jobs * 6

    with tempfile.TemporaryDirectory() as tmp:
        def part(i):
            started = time.monotonic()
            code, text = run(program, {"GTEST_TOTAL_SHARDS": str(parts), "GTEST_SHARD_INDEX": str(i)}, Path(tmp) / f"part{i}.log")
            failed = sorted(set(FAILED.findall(text)))
            # GoogleTest answers 1 for failed tests and names them; anything else is a crash (or a program that is no test).
            finished = "[==========]" in text and " ran. (" in text
            print(f"===== part {i + 1} of {parts}: exit {code}, {time.monotonic() - started:.0f} s\n{text}", flush=True)
            return i, code, finished, failed

        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results = list(pool.map(part, range(parts)))

        broken = [r for r in results if not r[2] or (r[1] != 0 and not r[3])]
        failed = sorted({name for r in results for name in r[3]})
        still = []
        for name in failed:
            code, text = run(program, {"GTEST_FILTER": name}, Path(tmp) / "again.log")
            print(f"===== {name} once more, by itself: exit {code}\n{text}", flush=True)
            if code != 0 or "[  PASSED  ] 1 test." not in text:
                still.append(name)

    for i, code, _, _ in broken:
        print(f"part {i + 1} of {parts} stopped before its end (exit {code}): its last test is the last line it printed above")
    for name in failed:
        print(f"{name}: failed" + (" twice" if name in still else " beside the others, passed by itself"))
    print(f"{parts} parts: {'FAILED' if broken or still else 'all tests pass'}")
    return 1 if broken or still else 0


if __name__ == "__main__":
    sys.exit(main())
