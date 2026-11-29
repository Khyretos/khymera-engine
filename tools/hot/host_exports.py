#!/usr/bin/env python3
"""Writes the export list (.def) of the engine for Windows C++ hot reload (task 74c, docs/HOT_RELOAD.md).

A Windows program can export at most 65535 names, and the whole engine with its libraries has more, so a game exports
only the engine's own names: the ones in namespace khy that the engine library defines. A hot module links against
those through an import library made from the same list, under a stand-in program name (khy/HotPe.h).

Usage: host_exports.py NM LIBRARY OUT.def
"""
import re
import subprocess
import sys

# Itanium names of khy:: things: functions and objects (_ZN3khy..., _ZNK3khy... for const members), and the vtables,
# type info and type names of khy classes (_ZTVN3khy..., _ZTIN3khy..., _ZTSN3khy...).
KHY = re.compile(r"^_Z(?:T[VIS])?N[VKRO]*3khy")
CODE, DATA = set("T"), set("DBR")


def main():
    nm, library, out = sys.argv[1:4]
    listing = subprocess.run([nm, "--defined-only", "--extern-only", library], check=True, capture_output=True, text=True).stdout
    names = {}
    for line in listing.splitlines():
        parts = line.split()
        if len(parts) != 3:
            continue
        kind, name = parts[1], parts[2]
        if KHY.match(name) and (kind in CODE or kind in DATA):
            names[name] = kind in DATA
    if len(names) > 65000:
        sys.exit(f"host_exports: {len(names)} engine names, more than a Windows program can export")
    with open(out, "w", encoding="ascii") as f:
        f.write("EXPORTS\n")
        for name in sorted(names):
            f.write(f"    {name}{' DATA' if names[name] else ''}\n")
    print(f"host_exports: {len(names)} engine names in {out}")


if __name__ == "__main__":
    main()
