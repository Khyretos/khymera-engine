#!/usr/bin/env python3
"""Writes the export list (.def) of the engine for Windows C++ hot reload (task 74c, docs/HOT_RELOAD.md).

A Windows program can export at most 65535 names, and the whole engine with its libraries has more, so a game exports
only what a hot module calls: the names in namespace khy that the engine library defines, the Lua C API from the Lua
library (G876: KD's gameplay module registers Lua functions), and, for a game with the shared player module, that
library's names (namespace starter). A hot module links against them through an import library made from the same
list, under a stand-in program name (khy/HotPe.h).

Usage: host_exports.py NM LIBRARY OUT.def [--lua LUA_LIBRARY] [--cxx LIBRARY]...
  --lua: the names lua_*, luaL_* and luaopen_* of that library (C++ or C).
  --cxx: the C++ names in namespaces khy, starter, spdlog and fmt of that library (the player module; spdlog when it
         is built static: a shared spdlog is linked by the hot module itself).
"""
import re
import subprocess
import sys

# Itanium names of khy:: things: functions and objects (_ZN3khy..., _ZNK3khy... for const members), and the vtables,
# type info and type names of khy classes (_ZTVN3khy..., _ZTIN3khy..., _ZTSN3khy...).
KHY = re.compile(r"^_Z(?:T[VIS])?N[VKRO]*3khy")
# The same for the other namespaces a --cxx library may define (G876).
CXX = re.compile(r"^_Z(?:T[VIS])?N[VKRO]*(?:3khy|7starter|6spdlog|3fmt)")
# Lua's API (G876: lua_setfield, luaL_checkinteger... were the first undefined names on Windows). The engine compiles
# Lua as C++ (CMakeLists.txt: LANGUAGE CXX), so its functions carry Itanium names (_Z12lua_setfieldP9lua_StateiPKc);
# plain C names too, for a Lua built as C.
LUA = re.compile(r"^(?:_Z\d+)?(?:lua_|luaL_|luaopen_)")
CODE, DATA = set("T"), set("DBR")


def defined(nm, library, pattern, names):
    """Adds the external names of `library` that match `pattern` to `names` (name -> is data); returns how many were new."""
    listing = subprocess.run([nm, "--defined-only", "--extern-only", library], check=True, capture_output=True, text=True).stdout
    before = len(names)
    for line in listing.splitlines():
        parts = line.split()
        if len(parts) != 3:
            continue
        kind, name = parts[1], parts[2]
        if pattern.match(name) and (kind in CODE or kind in DATA):
            names.setdefault(name, kind in DATA)
    return len(names) - before


def main():
    if len(sys.argv) < 4 or len(sys.argv) % 2 != 0:
        sys.exit(__doc__)
    nm, library, out = sys.argv[1:4]
    names = {}
    counts = [f"{defined(nm, library, KHY, names)} engine"]
    extra = sys.argv[4:]
    for flag, lib in zip(extra[0::2], extra[1::2]):
        if flag == "--lua":
            counts.append(f"{defined(nm, lib, LUA, names)} Lua")
        elif flag == "--cxx":
            counts.append(f"{defined(nm, lib, CXX, names)} from {lib}")
        else:
            sys.exit(f"host_exports: unknown option {flag}\n{__doc__}")
    if len(names) > 65000:
        sys.exit(f"host_exports: {len(names)} names ({', '.join(counts)}), more than a Windows program can export")
    with open(out, "w", encoding="ascii") as f:
        f.write("EXPORTS\n")
        for name in sorted(names):
            f.write(f"    {name}{' DATA' if names[name] else ''}\n")
    print(f"host_exports: {len(names)} names in {out} ({', '.join(counts)})")


if __name__ == "__main__":
    main()
