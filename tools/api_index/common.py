"""Shared helpers of the API index tools (tools/api_index/, docs/API_INDEX.md)."""

import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


def write_or_check(path, text, check):
    """Writes `text` to `path`, or with `check` fails when the file differs."""
    rel = os.path.relpath(path, ROOT)
    old = None
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            old = f.read()
    if check:
        if old != text:
            tool = os.path.relpath(os.path.abspath(sys.argv[0]), ROOT)
            print(f"{rel} is out of date: run python3 {tool} (docs/API_INDEX.md)", file=sys.stderr)
            return 1
        print(f"{rel}: up to date")
        return 0
    if old != text:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"wrote {rel}")
    else:
        print(f"{rel}: unchanged")
    return 0
