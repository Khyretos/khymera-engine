#!/usr/bin/env python3
"""Is a TASKS row already worked on in the head? (G700, LATEST BUILD FIRST)

    python3 tools/ops/row_done_check.py [--root TREE] [--rev REV] ROW

ROW is a G row (G546), a numbered task row (101, task 101, 156e) or a sub-row
(158-36). Lists every commit of REV (default HEAD) whose message names the row,
alone or inside a range or list:
    "G546", "G545-G551", "G545-551", "G34 to G36", "G98..G101",
    "task 101", "tasks 99-101", "tasks 50-52, 222", "tasks 149+150", "rows 120/109"
then every docs/ line that names it the same way.
A plain task row also matches its sub-rows and lettered rows (156 finds "156e" and
"158-36" finds only itself). Exit 0 when something names the row, 1 when nothing does
("none"), 2 on a bad row.
"""

import argparse
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

G_RANGE = re.compile(r"\bG(\d{1,4})(?:\s*(?:-|–|\.\.|to)\s*G?(\d{1,4}))?\b(?![-–]\d)")
TASK_LIST = re.compile(r"\b(?:tasks?|rows?)\s+((?:\d+[a-z]?(?:-\d+)?)(?:\s*(?:,|/|\+|&|and|–|-)\s*\d+[a-z]?(?:-\d+)?)*)\b",
                       re.IGNORECASE)
TASK_ITEM = re.compile(r"(\d+)([a-z]?)(?:\s*[-–]\s*(\d+))?")
ROW = re.compile(r"^(?:(?:task|row)\s*)?(?:(G)(\d{1,4})|(\d{1,4})([a-z]?)(?:-(\d+))?)$", re.IGNORECASE)


def parse_row(text):
    """('G', 546, '', None) or ('T', 158, '', 36); None when it is not a row."""
    m = ROW.match(text.strip())
    if not m:
        return None
    if m.group(1):
        return ("G", int(m.group(2)), "", None)
    return ("T", int(m.group(3)), m.group(4).lower(), int(m.group(5)) if m.group(5) else None)


def mentions(text):
    """Every row a text names: set of (kind, number, letter, sub) with ranges spelled out."""
    out = set()
    for m in G_RANGE.finditer(text):
        a = int(m.group(1))
        b = int(m.group(2)) if m.group(2) else a
        if b < a or b - a > 200:
            b = a
        for n in range(a, b + 1):
            out.add(("G", n, "", None))
    for m in TASK_LIST.finditer(text):
        for it in TASK_ITEM.finditer(re.sub(r"\s*(?:,|/|\+|&|\band\b)\s*", " ; ", m.group(1))):
            a, letter, b = int(it.group(1)), it.group(2).lower(), it.group(3)
            if b is None:
                out.add(("T", a, letter, None))
            elif int(b) > a and not letter and int(b) - a <= 200:
                for n in range(a, int(b) + 1):
                    out.add(("T", n, "", None))
            else:
                out.add(("T", a, letter, int(b)))  # 158-36: sub-row 36 of row 158
    return out


def names(found, row):
    """True when one of the found mentions is the row (a plain task row also takes its lettered and sub-rows)."""
    kind, n, letter, sub = row
    for k, fn, fl, fs in found:
        if k != kind or fn != n:
            continue
        if kind == "G" or (not letter and sub is None) or (fl, fs) == (letter, sub):
            return True
    return False


def commits(rev):
    log = subprocess.run(["git", "-C", ROOT, "log", rev, "--date=short", "--format=%h%x00%ad%x00%s%x00%b%x1e"],
                         check=True, capture_output=True, text=True, errors="replace").stdout
    for rec in log.split("\x1e"):
        rec = rec.strip("\n")
        if rec:
            h, d, s, b = (rec.split("\x00") + ["", "", "", ""])[:4]
            yield h, d, s, s + "\n" + b


def doc_lines():
    base = os.path.join(ROOT, "docs")
    for d, dirs, files in os.walk(base):
        dirs.sort()
        for f in sorted(files):
            if not f.endswith((".md", ".txt", ".yaml", ".json")):
                continue
            p = os.path.join(d, f)
            with open(p, encoding="utf-8", errors="replace") as fh:
                for i, line in enumerate(fh, 1):
                    yield os.path.relpath(p, ROOT).replace(os.sep, "/"), i, line.rstrip("\n")


def check(row, rev="HEAD"):
    """(commit lines, docs lines) naming the row."""
    hits = [(h, d, s) for h, d, s, text in commits(rev) if names(mentions(text), row)]
    docs = [(p, i, line) for p, i, line in doc_lines() if names(mentions(line), row)]
    return hits, docs


def main(argv):
    global ROOT
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=ROOT, help="git tree to look in (default: this tree)")
    ap.add_argument("--rev", default="HEAD", help="revision whose history is read (default HEAD)")
    ap.add_argument("row", nargs="+", help="G546, 101, task 101, 156e, 158-36")
    a = ap.parse_args(argv)
    ROOT = os.path.abspath(a.root)
    row = parse_row(" ".join(a.row))
    if row is None:
        print("not a row: %s (G546, 101, 156e, 158-36)" % " ".join(a.row))
        return 2
    hits, docs = check(row, a.rev)
    for h, d, s in hits:
        print("commit %s %s %s" % (h, d, s))
    for p, i, line in docs:
        print("docs %s:%d: %s" % (p, i, line.strip()[:160]))
    if not hits and not docs:
        print("none")
        return 1
    print("%d commit(s), %d docs line(s)" % (len(hits), len(docs)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
