#!/usr/bin/env python3
"""Compiles the engine's own sources with extra warnings and counts them (docs/QUALITY.md).

The build itself uses -Wall -Wextra (with -Werror in CI). This adds the
stricter clang warnings that catch real mistakes, runs them with
-fsyntax-only over every file in compile_commands.json under engine/,
games/, tools/, tests/ and tools/benchmarks/ (never third_party/ or _deps/), and prints the
count per warning. Exit 1 when any is found, or when a file doesn't compile:
a file that stops at an error is not checked, so it can't count as clean.

    tools/quality/strict_warnings.py build            # a clang build dir with compile_commands.json
    tools/quality/strict_warnings.py build -j 8 --only engine/src/
    tools/quality/strict_warnings.py build --list     # every warning, file:line
    tools/quality/strict_warnings.py build --changed  # only what changed since the last release

Needs clang (the build's compiler).
"""
import argparse
import collections
import concurrent.futures as cf
import json
import os
import re
import shlex
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from changed_sources import changed_sources  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
STRICT = [
    "-Wshadow", "-Wshadow-uncaptured-local", "-Wshadow-field-in-constructor",
    "-Wimplicit-fallthrough", "-Woverloaded-virtual", "-Wnon-virtual-dtor", "-Wsuggest-override",
    "-Wformat=2", "-Wnull-dereference", "-Wextra-semi", "-Wunreachable-code", "-Wcast-qual",
    "-Wrange-loop-analysis", "-Wloop-analysis", "-Wcomma", "-Wconditional-uninitialized",
    "-Wsometimes-uninitialized", "-Wdeprecated", "-Wmissing-noreturn", "-Wunused-lambda-capture",
    # Conversions that change a value or its sign without saying so (and the
    # C casts that say so without saying which conversion): an int index
    # into a vector, a size_t into an int, a float silently made a double.
    "-Wconversion", "-Wsign-conversion", "-Wdouble-promotion", "-Wold-style-cast",
]
DROP = {"-c", "-MD", "-Werror"}
WARN = re.compile(r"(/[^:]+):(\d+):(\d+): warning: (.*) \[(-W[^\]]+)\]")
ERROR = re.compile(r"(/[^:]+):(\d+):(\d+): (?:fatal )?error: (.*)")


def ours_file(path):
    """A warning counts only in the engine's own code: not in third_party/, and not
    in a FetchContent download (<build>/_deps/), which sits inside the repo when
    the build dir does (build-clang/ at the root). RmlUi, box2d, miniaudio and
    imgui headers are included with -I, so clang warns in them too."""
    return path.startswith(ROOT) and "/external/" not in path and "/_deps/" not in path


def command(entry, flags):
    args, out, skip = shlex.split(entry["command"]), [], False
    for a in args:
        if skip:
            skip = False
        elif a in ("-o", "-MF", "-MT"):
            skip = True
        elif a not in DROP and not a.startswith(("-fprofile", "-fcoverage")):
            out.append(a)
    if out and os.path.basename(out[0]) == "ccache":
        out = out[1:]
    return [out[0]] + flags + out[1:] + ["-fsyntax-only"]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build")
    ap.add_argument("-j", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--only", default="", help="only files whose path contains this")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--extra", default="", help="more warning flags, comma-separated (to measure one before adding it)")
    ap.add_argument("--changed", action="store_true", help="only what changed since the last release (changed_sources.py)")
    a = ap.parse_args()
    with open(os.path.join(a.build, "compile_commands.json"), encoding="utf-8") as f:
        db = json.load(f)
    ours = ("/engine/", "/games/", "/tools/", "/tests/", "/benchmarks/")
    entries = [e for e in db if e["file"].startswith(ROOT) and any(o in e["file"][len(ROOT):] for o in ours)
               and "/external/" not in e["file"] and "_deps" not in e["file"] and a.only in e["file"]]
    if a.changed:
        wanted = set(changed_sources())
        entries = [e for e in entries if e["file"] in wanted]
    compilers = {os.path.basename(command(e, [])[0]) for e in entries}
    if entries and not all("clang" in c for c in compilers):
        print(f"{a.build} is built with {', '.join(sorted(compilers))}; these warnings are clang's. "
              "Configure a build with -DCMAKE_CXX_COMPILER=clang++ and run this on that.", file=sys.stderr)
        return 2

    def run(e):
        r = subprocess.run(command(e, STRICT + [f for f in a.extra.split(",") if f]), cwd=e["directory"], capture_output=True, text=True)
        return r.returncode, r.stderr

    found = collections.OrderedDict()
    broken = []  # (file, the first error): files clang gave up on
    with cf.ThreadPoolExecutor(a.j) as ex:
        for e, (code, err) in zip(entries, ex.map(run, entries)):
            if code != 0:
                first = next((m for m in map(ERROR.match, err.splitlines()) if m), None)
                where = f"{os.path.relpath(first.group(1), ROOT)}:{first.group(2)}: {first.group(4)}" if first else f"clang exit {code}"
                broken.append((os.path.relpath(e["file"], ROOT), where))
            for line in err.splitlines():
                m = WARN.match(line)
                if m and ours_file(m.group(1)):
                    found[(os.path.relpath(m.group(1), ROOT), int(m.group(2)), m.group(5))] = m.group(4)
    by = collections.Counter(k[2] for k in found)
    print(f"{len(entries)} files, {len(found)} strict warnings")
    for flag, n in by.most_common():
        print(f"{n:6d} {flag}")
    if a.list:
        for (f, line, flag), msg in sorted(found.items()):
            print(f"{f}:{line}: {msg} [{flag}]")
    if broken:
        print(f"{len(broken)} files did not compile, so they were not checked:")
        for f, where in sorted(broken):
            print(f"  {f}: {where}")
    return 1 if found or broken else 0


if __name__ == "__main__":
    sys.exit(main())
