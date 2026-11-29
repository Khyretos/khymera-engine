#!/usr/bin/env python3
"""Which pinned libraries have fallen behind upstream, for the ones Renovate cannot watch (task 102h).

    python3 tools/ci/check_pins.py             # a table; exit 0
    python3 tools/ci/check_pins.py --strict    # exit 1 when one is behind (the scheduled CI job)

Renovate reads GIT_TAG lines and the first line of third_party/*/KHY_VENDORED.md (docs/RENOVATE.md).
It cannot read SQLite (the version is part of the file name and the URL) or a copy pinned to a
commit with no release. This reads our pin from where we wrote it, asks the library's own git
repository (`git ls-remote`, public, no token) what is newest, and prints both. A library whose
newest commit or tag differs from our pin is BEHIND. No bot, no pull request: it only tells,
and Kees decides (the recipe to update is in each KHY_VENDORED.md).

Needs network; a library that cannot be asked says "could not ask" and does not fail --strict.
"""

import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GH = "https://github.com/"

# name, where our pin is (file, regex with one group), upstream repository, "head" (newest commit of the
# default branch) or "tag" (newest version tag, tag regex with one group)
PINS = [
    ("bc7enc", "third_party/bc7enc/KHY_VENDORED.md", r"commit\s+([0-9a-f]{40})", GH + "richgel999/bc7enc", "head", None),
    ("HFSM2", "third_party/hfsm2/KHY_VENDORED.md", r"commit\s+([0-9a-f]{40})", GH + "andrew-gresyk/HFSM2", "head", None),
    ("tinybvh", "third_party/tinybvh/KHY_VENDORED.md", r"commit\s+([0-9a-f]{40})", GH + "jbikker/tinybvh", "head", None),
    ("FidelityFX FSR 2", "third_party/fidelityfx-fsr2/KHY_VENDORED.md", r"commit\s+([0-9a-f]{40})", GH + "GPUOpen-Effects/FidelityFX-FSR2", "head", None),
    ("ImGuizmo", "third_party/imguizmo/KHY_VENDORED.md", r"commit\s+([0-9a-f]{40})", GH + "CedricGuillemet/ImGuizmo", "head", None),
    ("luacheck", "third_party/luacheck/KHY_VENDORED.md", r"commit\s+([0-9a-f]{40})", GH + "lunarmodules/luacheck", "head", None),
    ("Tracy client", "docs/DEPENDENCIES.md", r"Tracy client[^\n]*?\|\s*v(\d+\.\d+\.\d+)\s*\|", GH + "wolfpld/tracy", "tag", r"^v(\d+\.\d+\.\d+)$"),
    ("SQLite", "CMakeLists.txt", r"sqlite-amalgamation-(\d{7})\.zip", GH + "sqlite/sqlite", "tag", r"^version-(\d+\.\d+\.\d+)$"),
]


def sqlite_code(version):
    """3.54.1 -> 3540100, the number SQLite puts in a file name."""
    major, minor, patch = (int(x) for x in version.split("."))
    return f"{major}{minor:02d}{patch:02d}00"


def read_pin(rel, pattern):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        m = re.search(pattern, f.read())
    return m.group(1) if m else None


def ls_remote(url, *options, pattern=()):
    out = subprocess.run(["git", "ls-remote", *options, url, *pattern], capture_output=True, text=True, timeout=60, check=True).stdout
    return [line.split("\t") for line in out.splitlines()]


def newest(url, kind, tag_pattern):
    """The newest commit (kind head) or version (kind tag) the repository has, or None."""
    if kind == "head":
        rows = ls_remote(url, pattern=["HEAD"])
        return rows[0][0] if rows else None
    versions = []
    for _, ref in ls_remote(url, "--tags", "--refs"):
        m = re.match(tag_pattern, ref.removeprefix("refs/tags/"))
        if m:
            versions.append(tuple(int(x) for x in m.group(1).split(".")))
    return ".".join(str(x) for x in max(versions)) if versions else None


def same(name, ours, upstream):
    if name == "SQLite":
        return ours == sqlite_code(upstream)
    return ours == upstream


def check(ask=newest, pins=PINS):
    """[(name, ours, upstream, status)]; status is "up to date", "BEHIND" or "could not ask"/"no pin"."""
    rows = []
    for name, rel, pattern, url, kind, tag_pattern in pins:
        ours = read_pin(rel, pattern)
        if ours is None:
            rows.append((name, "?", "?", f"no pin found in {rel}"))
            continue
        try:
            upstream = ask(url, kind, tag_pattern)
        except (OSError, subprocess.SubprocessError):
            upstream = None
        if upstream is None:
            rows.append((name, ours, "?", "could not ask"))
        else:
            rows.append((name, ours, upstream, "up to date" if same(name, ours, upstream) else "BEHIND"))
    return rows


def show(value):
    return value[:10] if re.fullmatch(r"[0-9a-f]{40}", value) else value


def main(argv):
    rows = check()
    width = max(len(r[0]) for r in rows)
    for name, ours, upstream, status in rows:
        print(f"{name:<{width}}  ours {show(ours):<12} newest {show(upstream):<12} {status}")
    behind = [r[0] for r in rows if r[3] == "BEHIND"]
    missing = [r[0] for r in rows if r[3].startswith("no pin")]
    print(f"check_pins: {len(behind)} behind" + (f" ({', '.join(behind)})" if behind else "") + (f"; pin not found: {', '.join(missing)}" if missing else ""))
    return 1 if missing or ("--strict" in argv and behind) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
