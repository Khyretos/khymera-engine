#!/usr/bin/env python3
"""Proves a source change did not change the program (docs/QUALITY.md "Strict warnings").

A warning fix that only writes out a conversion the compiler already made
must leave the optimised machine code the same. This compiles each given file
twice with the build's own flags at -O2, once as it was at a git revision and
once as it is now, and compares the disassembly (objdump -d -r). Exit 1 when
any file differs; the two listings are kept so `diff` shows where.

    tools/quality/same_code.py build engine/src/modules/PhysicsModule.cpp
    tools/quality/same_code.py build --rev HEAD~1 --compiler g++ a.cpp b.cpp
    tools/quality/same_code.py build --old-replace JPH::uint=uint tools/physics_lab/main.cpp

--old-replace A=B edits the old text first, for a file that did not compile
at that revision. Needs a build dir with compile_commands.json, and objdump.
"""
import argparse
import json
import os
import shlex
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DROP = {"-c", "-MD", "-g", "-O0", "-O1", "-O3", "-Os", "-Werror"}


def flags(entry):
    """The build's own flags for this file, without the outputs, the debug info and its optimisation level."""
    args, out, skip = shlex.split(entry["command"]), [], False
    if os.path.basename(args[0]) == "ccache":
        args = args[1:]
    for a in args[1:-1]:  # between the compiler and the source file
        if skip:
            skip = False
        elif a in ("-o", "-MF", "-MT"):
            skip = True
        elif a not in DROP and not a.startswith(("-fprofile", "-fcoverage")):
            out.append(a)
    return out


def listing(compiler, entry, source, obj, hide):
    r = subprocess.run([compiler] + flags(entry) + ["-O2", "-DNDEBUG", "-w", "-c", source, "-o", obj],
                       cwd=entry["directory"], capture_output=True, text=True)
    if r.returncode != 0:
        return None, r.stderr.strip().splitlines()[:5]
    d = subprocess.run(["objdump", "-d", "-r", "--no-show-raw-insn", "--no-addresses", obj], capture_output=True, text=True, check=True).stdout
    # The object's own name and the temporary copy's name are not code.
    return "\n".join(line for line in d.splitlines() if "file format" not in line).replace(hide, ""), []


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build")
    ap.add_argument("files", nargs="+")
    ap.add_argument("--rev", default="HEAD", help="the revision to compare with (default HEAD)")
    ap.add_argument("--compiler", default="", help="default: the build's compiler")
    ap.add_argument("--old-replace", action="append", default=[], metavar="A=B", help="replace A with B in the old text first")
    ap.add_argument("--keep", default=tempfile.gettempdir(), help="where the listings of a differing file go")
    a = ap.parse_args()
    with open(os.path.join(a.build, "compile_commands.json"), encoding="utf-8") as f:
        db = {e["file"]: e for e in json.load(f)}
    differ = 0
    for rel in a.files:
        path = os.path.abspath(rel)
        rel = os.path.relpath(path, ROOT)
        entry = db.get(path)
        if entry is None:
            print(f"{rel}: not compiled by {a.build}")
            differ += 1
            continue
        words = shlex.split(entry["command"])
        compiler = a.compiler or (words[1] if os.path.basename(words[0]) == "ccache" else words[0])
        old = subprocess.run(["git", "show", f"{a.rev}:{rel}"], cwd=ROOT, capture_output=True, text=True, check=True).stdout
        for pair in a.old_replace:
            before, _, after = pair.partition("=")
            old = old.replace(before, after)
        # The old text sits next to the file so its #include "..." lines find the same headers.
        prefix = "_same_code_old_"
        copy = os.path.join(os.path.dirname(path), prefix + os.path.basename(path))
        with tempfile.TemporaryDirectory() as tmp:
            try:
                with open(copy, "w", encoding="utf-8") as f:
                    f.write(old)
                was, err_old = listing(compiler, entry, copy, os.path.join(tmp, "old.o"), prefix)
            finally:
                if os.path.exists(copy):
                    os.remove(copy)
            now, err_new = listing(compiler, entry, path, os.path.join(tmp, "new.o"), prefix)
        if was is None or now is None:
            print(f"{rel}: did not compile ({'old' if was is None else 'new'}): " + " | ".join(err_old or err_new))
            differ += 1
        elif was == now:
            print(f"{rel}: same machine code ({len(now.splitlines())} lines, {os.path.basename(compiler)} -O2)")
        else:
            stem = os.path.join(a.keep, rel.replace("/", "_"))
            for name, text in (("old", was), ("new", now)):
                with open(f"{stem}.{name}.dis", "w", encoding="utf-8") as f:
                    f.write(text)
            print(f"{rel}: DIFFERENT machine code; diff {stem}.old.dis {stem}.new.dis")
            differ += 1
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
