#!/usr/bin/env python3
"""Runs clang-tidy over one part of the engine's own files, headers included (docs/QUALITY.md).

    tools/quality/clang_tidy_part.py build-clang                      # everything
    tools/quality/clang_tidy_part.py build-clang --part 2/3 -j 3      # the second of three parts (CI)
    tools/quality/clang_tidy_part.py build-clang --tidy /tmp/tidy23/bin/clang-tidy
    tools/quality/clang_tidy_part.py build-clang --changed        # only what changed since the last release

One run over all files takes longer than the 3 hours a CI job gets, so CI runs parts next to each other. Every file is in
exactly one part. The folder only has to be configured with clang: the headers the build makes are built first, nothing
else.

The headers count too, wherever the source tree is: .clang-tidy's own HeaderFilterRegex wants a folder named
khymera-engine* or engine, and in any other one (/src in a container) a run over broken headers said 0 (2026-12-22). So
the filter is made from this tree's path here.

Exit 1: a finding, a file that doesn't compile, or no file at all.
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from changed_sources import changed_sources  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OURS = r"(engine/(include|src)|games|demos|tests|tools)/"
MADE = re.compile(r"\.(h|hpp|inc|inl)$")


def sources(entries, root):
    """The engine's own .cpp files in compile_commands.json, once each, sorted."""
    ours = re.compile(re.escape(str(root)) + "/" + OURS + r".*\.cpp$")
    return sorted({e["file"] for e in entries if ours.match(e["file"])})


def part_of(files, index, count):
    """Part `index` (1..count): every count-th file, so the big neighbours in one folder are spread."""
    return files[index - 1::count]


def generated(ninja):
    """The headers that commands of the build write (shader permutations, protocols, the commit). Not the sources: nothing
    includes them, and engine/generated/LuaCheckFiles.cpp waits for 1400 objects."""
    out = []
    for line in ninja.splitlines():
        if line.startswith("build ") and ": CUSTOM_COMMAND" in line:
            names = line[len("build "):line.index(": CUSTOM_COMMAND")].split(" | ")[0].split()
            out += [n for n in names if MADE.search(n) and not n.startswith("$")]
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build", type=Path, help="a folder configured with clang and Ninja (compile_commands.json)")
    ap.add_argument("--part", default="1/1", help="which part of how many, such as 2/3 (default: everything)")
    ap.add_argument("--tidy", default="clang-tidy-18", help="the clang-tidy program (default: clang-tidy-18)")
    ap.add_argument("--runner", default="run-clang-tidy-18", help="the run-clang-tidy script (default: run-clang-tidy-18)")
    ap.add_argument("-j", type=int, default=0, help="files at the same time (default: one per processor)")
    ap.add_argument("--changed", action="store_true", help="only what changed since the last release (changed_sources.py)")
    args = ap.parse_args()
    index, count = (int(n) for n in args.part.split("/"))
    if not 1 <= index <= count:
        ap.error(f"--part {args.part}: the first number goes from 1 to the second")

    made = generated((args.build / "build.ninja").read_text(encoding="utf-8"))
    if made:
        subprocess.run(["ninja", "-C", str(args.build), *(["-j", str(args.j)] if args.j else []), *made], check=True)
    files = sources(json.loads((args.build / "compile_commands.json").read_text(encoding="utf-8")), ROOT)
    if args.changed and files:
        wanted = set(changed_sources())
        files = [f for f in files if f in wanted]
        if not files:
            print("nothing to check: no source changed since the last release")
            return 0
    files = part_of(files, index, count)
    if not files:
        print("no file to check: is this the build folder of this source tree?")
        return 1
    print(f"part {index} of {count}: {len(files)} files, {args.tidy}", flush=True)
    # run-clang-tidy 18 starts with an empty file name, for which clang-tidy 23 finds no .clang-tidy: name it.
    code = subprocess.run([args.runner, "-p", str(args.build), "-j", str(args.j), "-quiet", "-clang-tidy-binary", args.tidy,
                           "-config-file", str(ROOT / ".clang-tidy"), "-header-filter", re.escape(str(ROOT)) + "/" + OURS + ".*",
                           "^(" + "|".join(re.escape(f) for f in files) + ")$"], cwd=ROOT).returncode
    print(f"part {index} of {count}: {'0 findings' if code == 0 else 'findings, see above'}")
    return 1 if code else 0


if __name__ == "__main__":
    sys.exit(main())
