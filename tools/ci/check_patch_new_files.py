#!/usr/bin/env python3
"""A patch may not overwrite a file of the head by accident (G699, Known mistake #30).

    python3 tools/ci/check_patch_new_files.py [--root ROOT] PATCH [PATCH ...]

Run it from the head tree before `git am`. A patch is refused when
  - a "new file", "rename to" or "copy to" lands on a path the head already has
    (the author made the file without `git ls-files` and would replace it), or
  - its deletions take out more than half of a head file of MIN_LINES lines or more
    (a deleted line the same diff adds back, moved or re-indented, does not count).
A rewrite that is meant goes through when a commit message of the patch says so in a
trailer line `Rewrites: <path>` (one line per file), or at intake with --allow <path>.
A path a commit of the same patch deletes or renames away first may be created again,
and a file the patch itself created is not counted as a rewrite.
Exit 0 when every patch passes, 1 when one is refused, 2 on a bad argument.
"""

import argparse
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MIN_LINES = 10
DIFF = re.compile(r"^diff --git a/(.+) b/(.+)$")
HUNK = re.compile(r"^@@ -\d+(?:,(\d+))? \+\d+(?:,(\d+))? @@")
TRAILER = re.compile(r"^Rewrites:\s*(\S+)\s*$")


def head_text_is(rel, lines):
    """True when the head file holds exactly these lines (the patch is already merged)."""
    with open(os.path.join(ROOT, rel), encoding="utf-8", errors="replace") as f:
        return f.read().splitlines() == lines


def head_lines(rel):
    """Line count of the head file, or None when the head has no such file."""
    p = os.path.join(ROOT, rel)
    if not os.path.isfile(p):
        return None
    with open(p, "rb") as f:
        data = f.read()
    return data.count(b"\n") + (0 if data.endswith(b"\n") or not data else 1)


def parse(text):
    """One dict per file diff: old, new, kind (modify/new/delete/rename/copy), deleted lines.

    Hunk bodies are read by the line counts of their @@ header, so a commit message or the
    "-- " signature line after a hunk is never taken for a deleted line."""
    files = []
    cur = None
    old_left = new_left = 0
    for line in text.splitlines():
        if old_left > 0 or new_left > 0:
            if line.startswith("\\"):
                continue
            tag = line[:1]
            if tag == "-":
                cur["minus"].append(line[1:].strip())
                old_left -= 1
            elif tag == "+":
                cur["plus"].append(line[1:].strip())
                cur["body"].append(line[1:])
                new_left -= 1
            else:
                old_left -= 1
                new_left -= 1
            continue
        m = DIFF.match(line)
        if m:
            cur = {"old": m.group(1), "new": m.group(2), "kind": "modify", "minus": [], "plus": [], "body": []}
            files.append(cur)
            continue
        if cur is None:
            continue
        h = HUNK.match(line)
        if h:
            old_left = int(h.group(1)) if h.group(1) is not None else 1
            new_left = int(h.group(2)) if h.group(2) is not None else 1
        elif line.startswith("new file mode"):
            cur["kind"] = "new"
        elif line.startswith("deleted file mode"):
            cur["kind"] = "delete"
        elif line.startswith("rename from "):
            cur["old"] = line[len("rename from "):]
        elif line.startswith("rename to "):
            cur["kind"] = "rename"
            cur["new"] = line[len("rename to "):]
        elif line.startswith("copy from "):
            cur["old"] = line[len("copy from "):]
        elif line.startswith("copy to "):
            cur["kind"] = "copy"
            cur["new"] = line[len("copy to "):]
    for f in files:
        f["deleted"] = replaced(f.pop("minus"), f.pop("plus"))
    return files


def replaced(minus, plus):
    """Deleted lines whose text (spaces at either end ignored) the diff does not add back.

    A line that only moved or changed indent (a block wrapped in a function) is not a
    rewrite; blank lines are not counted either."""
    left = {}
    for t in plus:
        left[t] = left.get(t, 0) + 1
    n = 0
    for t in minus:
        if not t:
            continue
        if left.get(t, 0) > 0:
            left[t] -= 1
        else:
            n += 1
    return n


def problems(text, allow=()):
    allowed = set(allow)
    for line in text.splitlines():
        m = TRAILER.match(line)
        if m:
            allowed.add(m.group(1))
    out = []
    created = set()
    removed = set()
    deleted = {}
    for f in parse(text):
        kind, old, new = f["kind"], f["old"], f["new"]
        if kind in ("new", "rename", "copy"):
            if new not in removed and new not in created and head_lines(new) is not None and new not in allowed:
                if kind == "new" and head_text_is(new, f["body"]):
                    out.append("%s: the head already has this file with the same text; "
                               "the patch looks merged already" % new)
                else:
                    out.append("%s: the patch makes it as a new file (%s) but the head already has it; "
                               "build on the head file, or add the trailer 'Rewrites: %s'" % (new, kind, new))
            created.add(new)
            removed.discard(new)
        if kind in ("delete", "rename"):
            removed.add(old)
            created.discard(old)
        if kind == "modify" and old not in created:
            deleted[old] = deleted.get(old, 0) + f["deleted"]
    for rel, n in sorted(deleted.items()):
        total = head_lines(rel)
        if total is None or total < MIN_LINES or rel in allowed:
            continue
        if n * 2 > total:
            out.append("%s: the patch deletes %d of its %d head lines (over half); "
                       "if the rewrite is meant, add the trailer 'Rewrites: %s'" % (rel, n, total, rel))
    return out


def main(argv):
    global ROOT
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=ROOT, help="head tree the patch goes on (default: this tree)")
    ap.add_argument("--allow", action="append", default=[], metavar="PATH",
                    help="a head path the patch may replace or rewrite (same as a Rewrites: trailer)")
    ap.add_argument("patches", nargs="+")
    a = ap.parse_args(argv)
    ROOT = os.path.abspath(a.root)
    bad = 0
    for p in a.patches:
        try:
            with open(p, encoding="utf-8", errors="replace") as f:
                found = problems(f.read(), a.allow)
        except OSError as e:
            print("%s: %s" % (p, e))
            return 2
        for x in found:
            print("%s: %s" % (p, x))
        if found:
            bad += 1
        else:
            print("%s: OK" % p)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
