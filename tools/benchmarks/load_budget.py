#!/usr/bin/env python3
"""How long a game takes to load, and where the time goes; fails over budget.

    python3 tools/benchmarks/load_budget.py build/bin/games/chaos_buddies [--budget-ms 2000] [--frames 400]
    python3 tools/benchmarks/load_budget.py --log run.log [--budget-ms 2000]

Runs the game (or reads a log it wrote) and prints:

- "started in N ms": the engine's own count, from the program start to the end of the modules' init;
- the script loads: how many times the game's scripts were loaded before the first match frame (a second load is a
  second build of every base: Kees 2026-12-06, Chaos Buddies n89 "Quick game takes more than 10 seconds");
- the gaps: every stretch of more than --gap-ms between two log lines, with the line that ended it, so the slow part
  has a name (a base's breakables, the navmesh, a model, the GPU's start).

Exit 1 when the load is over --budget-ms or the scripts loaded more than once. The budget is for a real machine;
a cloud container with a CPU-drawn GPU (llvmpipe) is several times slower, so it takes a budget of its own.

Run options: KHY_MAIN_MENU=0 (straight into the match, as Quick game), KHY_FIXED_DT=60, KHY_WINDOW=960x540; any
KHY_* you set yourself is kept. --env KEY=VALUE adds one more.
"""
import argparse
import datetime
import os
import re
import subprocess
import sys

STAMP = re.compile(r"^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+)\]")
STARTED = re.compile(r"started in (\d+) ms")
SCRIPTS = re.compile(r"\d+ script\(s\) from ")
BUILT = re.compile(r"arena\.lua: arena: level (\S+), (\d+) bases")


def stamp(line):
    m = STAMP.match(line)
    return datetime.datetime.strptime(m.group(1), "%Y-%m-%d %H:%M:%S.%f") if m else None


def run(binary, frames, extra):
    env = dict(os.environ)
    for k, v in (("KHY_MAIN_MENU", "0"), ("KHY_FIXED_DT", "60"), ("KHY_WINDOW", "960x540"), ("KHY_QUIT_AT_FRAME", str(frames))):
        env.setdefault(k, v)
    for kv in extra:
        k, _, v = kv.partition("=")
        env[k] = v
    out = subprocess.run([os.path.abspath(binary)], cwd=os.path.dirname(os.path.abspath(binary)), env=env,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", timeout=900)
    return out.stdout.splitlines()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("binary", nargs="?")
    ap.add_argument("--log", help="read this log instead of running the game")
    ap.add_argument("--budget-ms", type=float, default=2000.0)
    ap.add_argument("--gap-ms", type=float, default=250.0)
    ap.add_argument("--frames", type=int, default=300, help="frames to run before it quits")
    ap.add_argument("--env", action="append", default=[], help="KEY=VALUE for the run")
    a = ap.parse_args()
    if not a.log and not a.binary:
        ap.error("a game binary or --log")
    lines = open(a.log, encoding="utf-8", errors="replace").read().splitlines() if a.log else run(a.binary, a.frames, a.env)

    stamped = [(t, line) for line in lines if (t := stamp(line)) is not None]
    if not stamped:
        print("load_budget: no log lines with a time")
        return 1
    first = stamped[0][0]
    started_ms = None
    started_at = 0.0
    loads = 0
    builds = []  # (level, bases, ms from the first line)
    for t, line in stamped:
        ms = (t - first).total_seconds() * 1000
        if SCRIPTS.search(line):
            loads += 1
        if (m := BUILT.search(line)):
            builds.append((m.group(1), int(m.group(2)), ms))
        if started_ms is None and (m := STARTED.search(line)):
            started_ms = float(m.group(1))
            started_at = ms  # the engine's count leaves out the window and the GPU: the log's own clock does not
    if started_ms is None:
        print("load_budget: no 'started in N ms' line: the game did not get through its start")
        return 1
    # What the player waits for: the start, or a field built again within 30 s of it (the old first-load restart:
    # the match showed the arena's defaults, then loaded again with the lobby's rows).
    builds = [b for b in builds if b[2] < started_at + 30000]
    waited = max([started_at] + [b[2] for b in builds])
    gaps = []
    prev = None
    for t, line in stamped:
        ms = (t - first).total_seconds() * 1000
        if ms > waited + 1:
            break
        if prev is not None and (t - prev).total_seconds() * 1000 > a.gap_ms:
            gaps.append(((t - prev).total_seconds() * 1000, line[26:180]))
        prev = t
    print(f"engine 'started in' {started_ms:.0f} ms (its modules), that line at {started_at:.0f} ms after the first; the field built {len(builds)} time(s): " +
          ", ".join(f"{lv} ({n} bases) at {ms:.0f} ms" for lv, n, ms in builds))
    print(f"scripts loaded {loads} time(s); the player waits {waited:.0f} ms (budget {a.budget_ms:.0f} ms)")
    for ms, line in sorted(gaps, reverse=True)[:12]:
        print(f"  {ms:7.0f} ms before: {line}")
    bad = []
    if waited > a.budget_ms:
        bad.append(f"over budget by {waited - a.budget_ms:.0f} ms")
    if len(builds) > 1:
        bad.append(f"the field built {len(builds)} times at the start (one is enough)")
    if bad:
        print("load_budget: FAIL: " + "; ".join(bad))
        return 1
    print("load_budget: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
