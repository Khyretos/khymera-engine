#!/usr/bin/env python3
"""Writes the export list (.def) of the engine for Windows C++ hot reload (task 74c, docs/HOT_RELOAD.md).

A Windows program can export at most 65535 names, and the whole engine with its libraries has more, so a game exports
only what a hot module calls: the names in namespace khy that the engine library defines, the Lua C API from the Lua
library (G876: KD's gameplay module registers Lua functions), and, for a game with the shared player module, that
library's names (namespace starter). A hot module links against them through an import library made from the same
list, under a stand-in program name (khy/HotPe.h).

Usage: host_exports.py NM LIBRARY OUT.def [--lua LUA_LIBRARY] [--cxx LIBRARY]... [--dlltool DLLTOOL --dllname NAME --lib OUT.a]
  LIBRARY: a library, or @FILE: a file that lists object files, one a line (CMake's $<TARGET_OBJECTS>). Objects are
         read once and remembered in OUT.def.cache.json by size and time, so a rebuild reads only the ones that changed,
         several at a time (G876: on the Windows PC the whole Debug engine archive took 239 s, and the step waited for
         that archive to be written, 130 s more).
  --lua: the names lua_*, luaL_* and luaopen_* of that library (C++ or C).
  --cxx: the C++ names in namespaces khy, starter, spdlog and fmt of that library (the player module; spdlog when it
         is built static: a shared spdlog is linked by the hot module itself).
  --dlltool/--dllname/--lib: makes the import library too. OUT.def and OUT.a are written only when the list changed, so
         a change that adds or removes no name relinks nothing.
"""
import json
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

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


def listing(nm, path):
    """nm's external defined names of one file: [(kind, name)]."""
    out = subprocess.run([nm, "--defined-only", "--extern-only", "--no-sort", path], check=True, capture_output=True, text=True).stdout
    found = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            found.append((parts[1], parts[2]))
    return found


class Cache:
    """nm listings of object files by path, kept while their size and time stay the same."""

    def __init__(self, path):
        self.path, self.old, self.new = path, {}, {}
        self.read = 0  # object files read this time
        try:
            with open(path, encoding="utf-8") as f:
                self.old = json.load(f)
        except (OSError, ValueError):
            self.old = {}

    def listings(self, nm, files):
        stamps = {f: (os.stat(f).st_size, os.stat(f).st_mtime_ns) for f in files}
        todo = [f for f in files if self.old.get(f, {}).get("stamp") != list(stamps[f])]
        with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as pool:
            for f, found in zip(todo, pool.map(lambda f: listing(nm, f), todo)):
                self.old[f] = {"stamp": list(stamps[f]), "names": found}
        for f in files:
            self.new[f] = self.old[f]
        return [tuple(kn) for f in files for kn in self.new[f]["names"]], len(todo)

    def save(self):
        with open(self.path, "w", encoding="utf-8") as f:
            json.dump(self.new, f)


def defined(nm, library, pattern, names, cache):
    """Adds the external names of `library` (or of the objects an @FILE lists) that match `pattern` to `names` (name ->
    is data); returns how many were new."""
    if library.startswith("@"):
        with open(library[1:], encoding="utf-8") as f:
            files = [line.strip() for line in f if line.strip()]
        found, read = cache.listings(nm, files)
        cache.read += read
    else:
        found = listing(nm, library)
    before = len(names)
    for kind, name in found:
        if pattern.match(name) and (kind in CODE or kind in DATA):
            names.setdefault(name, kind in DATA)
    return len(names) - before


def main():
    if len(sys.argv) < 4 or len(sys.argv) % 2 != 0:
        sys.exit(__doc__)
    nm, library, out = sys.argv[1:4]
    options = dict(zip(sys.argv[4::2], sys.argv[5::2]))
    extras = [(flag, lib) for flag, lib in zip(sys.argv[4::2], sys.argv[5::2]) if flag in ("--lua", "--cxx")]
    unknown = [flag for flag in options if flag not in ("--lua", "--cxx", "--dlltool", "--dllname", "--lib")]
    if unknown:
        sys.exit(f"host_exports: unknown option {unknown[0]}\n{__doc__}")
    cache = Cache(out + ".cache.json")
    names = {}
    counts = [f"{defined(nm, library, KHY, names, cache)} engine"]
    for flag, lib in extras:
        if flag == "--lua":
            counts.append(f"{defined(nm, lib, LUA, names, cache)} Lua")
        else:
            counts.append(f"{defined(nm, lib, CXX, names, cache)} from {os.path.basename(lib.lstrip('@'))}")
    if len(names) > 65000:
        sys.exit(f"host_exports: {len(names)} names ({', '.join(counts)}), more than a Windows program can export")
    text = "EXPORTS\n" + "".join(f"    {name}{' DATA' if names[name] else ''}\n" for name in sorted(names))
    try:
        with open(out, encoding="ascii") as f:
            same = f.read() == text
    except OSError:
        same = False
    if not same:
        with open(out, "w", encoding="ascii") as f:
            f.write(text)
    lib = options.get("--lib")
    if lib and (not same or not os.path.exists(lib)):
        if "--dlltool" not in options or "--dllname" not in options:
            sys.exit("host_exports: --lib needs --dlltool and --dllname")
        subprocess.run([options["--dlltool"], "--input-def", out, "--dllname", options["--dllname"], "--output-lib", lib], check=True)
    cache.save()
    print(f"host_exports: {len(names)} names in {out} ({', '.join(counts)}); {cache.read} object files read; "
          f"{'unchanged' if same else 'written'}")


if __name__ == "__main__":
    main()
