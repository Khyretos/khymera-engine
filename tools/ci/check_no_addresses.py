#!/usr/bin/env python3
"""No private network address in a workflow or config file (task 102f).

    python3 tools/ci/check_no_addresses.py

Kees's rule: no addresses, ports or secrets in repositories. Where a job needs one, it is a
Forgejo secret or variable (`${{ secrets.NAME }}`). This looks for private IPv4 addresses
(10.x.x.x, 172.16-31.x.x, 192.168.x.x) in the files that configure the build and the services:
.forgejo/, .github/, renovate.json, CMakePresets.json, and the .yml, .yaml, .toml, .env and
.json files under build-setup/ and the top folder. Prose (docs, tests, code comments) may show
an example such as 192.168.1.20 for a reader; this does not look there.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ADDRESS = re.compile(r"(?<![\d.])(10\.\d{1,3}|172\.(?:1[6-9]|2\d|3[01])|192\.168)\.\d{1,3}\.\d{1,3}(?![\d.])")
EXT = {".yml", ".yaml", ".toml", ".env", ".json", ".sh", ".ini", ".conf", ".cfg"}
TOP = [".forgejo", ".github", "build-setup"]
SKIP = ("node_modules", "/third_party/", "/data/")


def files():
    for name in sorted(os.listdir(ROOT)):  # config files at the top
        p = os.path.join(ROOT, name)
        if os.path.isfile(p) and os.path.splitext(name)[1] in EXT:
            yield name
    for top in TOP:
        for d, dirs, names in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [x for x in dirs if x != ".git"]
            for n in names:
                rel = os.path.relpath(os.path.join(d, n), ROOT).replace(os.sep, "/")
                if os.path.splitext(n)[1] in EXT and not any(s in "/" + rel for s in SKIP):
                    yield rel


def problems():
    out = []
    for rel in files():
        try:
            with open(os.path.join(ROOT, rel), encoding="utf-8", errors="replace") as f:
                for n, line in enumerate(f, 1):
                    if ADDRESS.search(line):
                        out.append(f"{rel}:{n}: a private network address (use a Forgejo secret or variable instead)")
        except OSError:
            pass
    return out


def main():
    found = problems()
    for p in found:
        print(p)
    print(f"check_no_addresses: {'FAIL' if found else 'OK'}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
