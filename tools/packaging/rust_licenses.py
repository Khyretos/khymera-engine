#!/usr/bin/env python3
"""Prints the licence notices of the Rust crates a build linked in (today:
AccessKit's, build-setup/cmake/accesskit.cmake), for THIRD_PARTY_LICENSES.txt.

    python3 tools/packaging/rust_licenses.py <Cargo.lock> [<registry src dir> ...]

The crates are read from cargo's download folders (default
$CARGO_HOME/registry/src/*/, ~/.cargo by default), where the build left them: a crate of the lock
file that is not there was not built for this platform (Windows-only crates
on Linux) and is left out, listed on stderr. Each crate's own licence files
are copied; one that ships none gets the standard text of its licence with
its authors (MIT), or a pointer to the full text printed once (Apache-2.0).
Exits 1 when a crate's licence is not one of the allowed ones (AccessKit's
cargo-deny list) or cannot be found at all.
"""

import glob
import os
import re
import sys

ALLOWED = {"MIT", "Apache-2.0", "Apache-2.0 WITH LLVM-exception", "BSD-2-Clause", "BSD-3-Clause", "ISC", "Zlib",
           "Unicode-DFS-2016", "Unicode-3.0"}
LICENCE_FILE = re.compile(r"^(LICEN[CS]E|COPYING|COPYRIGHT|NOTICE|UNLICENSE)([-_.].*)?$", re.I)

MIT = """Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE."""


def banner(title, what):
    print("\n\n" + "=" * 78 + "\n%s (%s)\n" % (title, what) + "=" * 78 + "\n")


def packages(lock):
    text = open(lock, encoding="utf-8").read()
    for block in text.split("[[package]]")[1:]:
        name = re.search(r'^name = "([^"]+)"', block, re.M)
        version = re.search(r'^version = "([^"]+)"', block, re.M)
        source = re.search(r'^source = "([^"]+)"', block, re.M)
        if name and version and source and source.group(1).startswith("registry+"):
            yield name.group(1), version.group(1)


def manifest_field(toml, key):
    """A top-level [package] string or string list from Cargo.toml (no TOML parser needed)."""
    pkg = re.search(r"^\[package\]\s*$(.*?)(?=^\[)", toml + "\n[", re.M | re.S)
    body = pkg.group(1) if pkg else toml
    m = re.search(r'^%s\s*=\s*"([^"]*)"' % re.escape(key), body, re.M)
    if m:
        return m.group(1)
    m = re.search(r"^%s\s*=\s*\[(.*?)\]" % re.escape(key), body, re.M | re.S)
    if m:
        return ", ".join(re.findall(r'"([^"]*)"', m.group(1)))
    return ""


def terms(expression):
    """The licences an SPDX expression names ("MIT OR Apache-2.0" -> both; "(A OR B) AND C" -> all)."""
    expression = expression.replace("/", " OR ")
    out = set()
    for part in re.split(r"\s+(?:OR|AND)\s+|[()]", expression):
        part = part.strip()
        if part:
            out.add(part)
    return out


def acceptable(expression):
    """Every AND branch must have an allowed licence among its OR choices."""
    expression = expression.replace("/", " OR ")
    for branch in re.split(r"\s+AND\s+", expression.replace("(", "").replace(")", "")):
        choices = {c.strip() for c in re.split(r"\s+OR\s+", branch) if c.strip()}
        if not choices & ALLOWED:
            return False
    return True


def main():
    if len(sys.argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    lock = sys.argv[1]
    cargo_home = os.environ.get("CARGO_HOME") or os.path.expanduser("~/.cargo")
    roots = sys.argv[2:] or glob.glob(os.path.join(cargo_home, "registry", "src", "*"))
    problems, missing, apache_pointer = [], [], False
    found = []
    for name, version in sorted(set(packages(lock))):
        folder = next((os.path.join(r, "%s-%s" % (name, version)) for r in roots if os.path.isdir(os.path.join(r, "%s-%s" % (name, version)))), None)
        if not folder:
            missing.append("%s %s" % (name, version))
            continue
        found.append((name, version, folder))

    print("Rust crates built into AccessKit (the screen-reader bridge), with their licences.")
    for name, version, folder in found:
        toml = open(os.path.join(folder, "Cargo.toml"), encoding="utf-8", errors="replace").read()
        expression = manifest_field(toml, "license")
        authors = manifest_field(toml, "authors")
        files = sorted(f for f in os.listdir(folder) if LICENCE_FILE.match(f) and os.path.isfile(os.path.join(folder, f)))
        if not expression and not files:
            problems.append("%s %s: no licence given" % (name, version))
            continue
        if expression and not acceptable(expression):
            problems.append("%s %s: licence %s is not on the allowed list" % (name, version, expression))
        title = "%s %s" % (name, version)
        # A dual-licensed crate: the MIT text is enough (we take MIT).
        if expression and "MIT" in terms(expression) and any(re.search(r"MIT", f, re.I) for f in files):
            files = [f for f in files if re.search(r"MIT|NOTICE", f, re.I)]
        if files:
            for f in files:
                banner(title, "%s; %s" % (expression or "licence", f))
                print(open(os.path.join(folder, f), encoding="utf-8", errors="replace").read().rstrip())
        elif "MIT" in terms(expression):
            banner(title, "%s; the crate ships no licence file: the MIT text, its authors as holders" % expression)
            print("Copyright (c) %s\n\n%s" % (authors or "the %s authors" % name, MIT))
        elif terms(expression) & {"Apache-2.0", "Apache-2.0 WITH LLVM-exception"}:
            banner(title, "%s; the crate ships no licence file" % expression)
            print("Licensed under the Apache License, Version 2.0 (its text: the AccessKit section, LICENSE-APACHE).%s"
                  % ("\nAuthors: " + authors if authors else ""))
            apache_pointer = True
        else:
            problems.append("%s %s: %s, and no licence file to copy" % (name, version, expression))
    if apache_pointer:
        print("\n(The Apache License 2.0 text is in AccessKit's own LICENSE-APACHE, https://www.apache.org/licenses/LICENSE-2.0.txt)")
    if missing:
        print("rust_licenses: not built for this platform, left out: %s" % ", ".join(missing), file=sys.stderr)
    for p in problems:
        print("rust_licenses: " + p, file=sys.stderr)
    if not found:
        print("rust_licenses: none of the lock file's crates were found (was it built?)", file=sys.stderr)
        return 1
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
