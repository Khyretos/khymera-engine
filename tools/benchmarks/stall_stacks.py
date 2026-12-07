#!/usr/bin/env python3
"""Reads the stall_stacks of benchmark reports (KHY_STALL_SAMPLE runs, docs/PROFILING.md "What stalls
the event pump") and names the frames inside the program with addr2line.

    python3 tools/benchmarks/stall_stacks.py <report.json or folder> [--bin <folder with the programs>]

Frames like "surf_demo+0x1a2b3" become "SDL_UDEV_Poll (surf_demo)"; library frames stay as they are.
Prints one block per stack, the most sampled first, over every report given; then the stacks of other
threads caught inside the same library during a stall ("meanwhile in thread ...": who holds the lock or
connection the watched thread waits for).
"""
import argparse
import json
import pathlib
import re
import shutil
import subprocess
import sys

FRAME = re.compile(r"^(?P<module>[^ +]+)\+0x(?P<offset>[0-9a-f]+)$")


def reports(paths):
    for p in paths:
        p = pathlib.Path(p)
        if p.is_dir():
            yield from sorted(p.rglob("*.json"))
        else:
            yield p


def find_program(name, bins):
    for b in bins:
        for c in pathlib.Path(b).rglob(name):
            if c.is_file():
                return c
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="+")
    ap.add_argument("--bin", action="append", default=[], help="folder to look for the programs in (repeatable)")
    args = ap.parse_args()
    addr2line = shutil.which("addr2line")
    cache = {}

    def name(frame):
        m = FRAME.match(frame)
        if not m or not addr2line:
            return frame
        prog = find_program(m["module"], args.bin) if args.bin else None
        if not prog:
            return frame
        key = (str(prog), m["offset"])
        if key not in cache:
            out = subprocess.run([addr2line, "-f", "-C", "-e", str(prog), "0x" + m["offset"]], capture_output=True, text=True).stdout.split("\n")
            fn = out[0].strip() if out and out[0].strip() not in ("", "??") else None
            cache[key] = f"{fn} ({m['module']})" if fn else frame
        return cache[key]

    stacks = {}
    for r in reports(args.paths):
        try:
            data = json.loads(r.read_text())
        except (OSError, ValueError):
            continue
        for s in data.get("stall_stacks", []) or []:
            k = (s.get("scope", "?"), s.get("meanwhile_thread", ""), tuple(s.get("frames", [])))
            e = stacks.setdefault(k, {"samples": 0, "slow_calls": 0, "worst_ms": 0.0, "runs": set()})
            e["samples"] += s.get("samples", 0)
            e["slow_calls"] += s.get("slow_calls", 0)
            e["worst_ms"] = max(e["worst_ms"], s.get("worst_ms", 0.0))
            e["runs"].add(data.get("name", r.stem))
    if not stacks:
        print("no stall_stacks in these reports (run with KHY_STALL_SAMPLE=<ms>)")
        return 1
    for (scope, thread, frames), e in sorted(stacks.items(), key=lambda kv: (kv[0][1] != "", -kv[1]["samples"])):
        who = f" [meanwhile in thread '{thread}']" if thread else ""
        print(f"{scope}{who}: {e['samples']} samples in {e['slow_calls']} slow calls, worst {e['worst_ms']:.2f} ms, in {', '.join(sorted(e['runs']))}")
        for f in frames:
            print("    " + name(f))
    return 0


if __name__ == "__main__":
    sys.exit(main())
