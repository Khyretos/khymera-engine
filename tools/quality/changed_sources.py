#!/usr/bin/env python3
"""Which of the engine's .cpp files the code checkers need to look at after a change (docs/QUALITY.md).

    tools/quality/changed_sources.py                 # changed since the last release
    tools/quality/changed_sources.py --since REF     # changed since REF

Checking every file takes about eight hours of a PC, so an ordinary CI run checks what changed since the last release,
and a release checks everything (the release run of .forgejo/workflows/ci.yml). That way every file is checked before it
is released, and an unchanged file was already found clean.

A changed .cpp counts itself. A changed header has no compile command of its own, so one .cpp that includes it counts,
directly or through other headers: the checkers report the header's findings from there. A finding a header causes in an
unchanged .cpp shows up in the release run. A change to .clang-tidy counts every file.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OURS = re.compile(r"^(engine/(include|src)|games|demos|tests|tools)/.*\.(cpp|h|hpp|inc|inl)$")
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.M)
# Every file was found clean here, before there was a release to count from.
FIRST_CLEAN = "5e76831fc2a0b169efd297d1be191bc6c3a5b954"


def git(*args):
    return subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, text=True, check=True).stdout


def last_clean():
    """The newest release this commit builds on, or the first commit found clean."""
    r = subprocess.run(["git", "-C", str(ROOT), "describe", "--tags", "--abbrev=0", "--match", "v*"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else FIRST_CLEAN


def select(changed, texts):
    """The .cpp files to check for the `changed` paths. `texts`: every source and header with its text, by path."""
    if ".clang-tidy" in changed:
        return sorted(f for f in texts if f.endswith(".cpp"))
    out = {f for f in changed if f.endswith(".cpp") and f in texts}
    includers = {}
    for f, text in texts.items():
        for name in INCLUDE.findall(text):
            includers.setdefault(name.rsplit("/", 1)[-1], set()).add(f)
    for header in sorted(f for f in changed if f in texts and not f.endswith(".cpp")):
        seen, level = {header}, [header]
        while level:
            near = set().union(*(includers.get(f.rsplit("/", 1)[-1], set()) for f in level)) - seen
            cpps = sorted(f for f in near if f.endswith(".cpp"))
            if cpps:
                if not out.intersection(cpps):
                    stem = header.rsplit("/", 1)[-1].rsplit(".", 1)[0]
                    out.add(next((c for c in cpps if c.rsplit("/", 1)[-1] == stem + ".cpp"), cpps[0]))
                break
            seen |= near
            level = sorted(near)
        else:
            print(f"no .cpp includes {header}: not checked", file=sys.stderr)
    return sorted(out)


def changed_sources(since=""):
    """Absolute paths of the .cpp files to check for what changed since `since` (default: last_clean())."""
    since = since or last_clean()
    changed = set(git("diff", "--name-only", "--no-renames", since, "HEAD").splitlines())
    texts = {f: (ROOT / f).read_text(encoding="utf-8", errors="replace")
             for f in git("ls-files").splitlines() if OURS.match(f) and (ROOT / f).is_file()}
    files = select(changed, texts)
    print(f"{len(files)} files to check for what changed since {since}", file=sys.stderr, flush=True)
    return [str(ROOT / f) for f in files]


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--since", default="", help="the commit or tag to compare with (default: the last release)")
    print("\n".join(changed_sources(ap.parse_args().since)))
