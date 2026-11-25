#!/usr/bin/env python3
"""Finds code that reads an input press from a fixed tick (task G63).

    python3 tools/ci/check_fixed_input.py          exit 1 on any
    python3 tools/ci/check_fixed_input.py FILE...  only these files

`InputMap::pressed()` and `released()` are true for one render frame. A `fixedUpdate` (60 Hz) that reads them misses a press
that falls between two ticks and sees one press twice when frames are slower than ticks. In a fixed tick read
`InputMap::pressedInTick()` / `releasedInTick()` and call `InputMap::endTick()` after the tick (as ScriptModule does for Lua's Tick),
or read the press in `update()` and queue it. `held()` and `value()` are levels and are fine.

It is a text scan of the body of every `fixedUpdate(...) {` (comments and strings blanked): a `pressed(` or `released(` call
inside it is reported. It does not follow calls into other functions. A line that has `// fixed-ok` is skipped.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCAN = ["engine", "games", "demos", "tests", "samples"]
SKIP_DIRS = {"build", "_deps", "external", "third_party", ".git"}
EXTS = (".cpp", ".h", ".hpp", ".cc")

HEAD = re.compile(r"\bfixedUpdate\s*\([^)]*\)\s*(?:const\s*)?(?:override\s*)?(?:final\s*)?\{")
CALL = re.compile(r"\b(?:pressed|released)\s*\(")
BLANK = re.compile(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", re.S)


def blank(text):
    # Comments and strings blanked, newlines kept, so line numbers still match; a '// fixed-ok' marker is remembered first.
    ok = {i + 1 for i, line in enumerate(text.split("\n")) if "fixed-ok" in line}
    return BLANK.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text), ok


def check_text(text, rel):
    clean, ok = blank(text)
    problems = []
    for head in HEAD.finditer(clean):
        depth, i = 1, head.end()
        while i < len(clean) and depth:
            depth += {"{": 1, "}": -1}.get(clean[i], 0)
            i += 1
        body = clean[head.end():i]
        for call in CALL.finditer(body):
            line = clean.count("\n", 0, head.end() + call.start()) + 1
            if line in ok:
                continue
            problems.append(f"{rel}:{line}: '{call.group(0).strip()}' in fixedUpdate reads a one-frame press; "
                            f"use pressedInTick()/releasedInTick() and InputMap::endTick(), or read it in update()")
    return problems


def files_to_scan(args):
    if args:
        for a in args:
            yield os.path.abspath(a)
        return
    for top in SCAN:
        for dirpath, dirnames, filenames in os.walk(os.path.join(ROOT, top)):
            dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS and not (d.startswith("build") and d != "build-setup"))
            for name in sorted(filenames):
                if name.endswith(EXTS):
                    yield os.path.join(dirpath, name)


def main(argv):
    problems, count = [], 0
    for path in files_to_scan(argv[1:]):
        try:
            with open(path, encoding="utf-8") as f:
                text = f.read()
        except (OSError, UnicodeDecodeError):
            continue
        count += 1
        problems += check_text(text, os.path.relpath(path, ROOT))
    for p in problems:
        print(p)
    if problems:
        print(f"\n{len(problems)} one-frame press read(s) in a fixedUpdate, {count} files scanned.")
        return 1
    print(f"No fixedUpdate reads a one-frame press ({count} files scanned).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
