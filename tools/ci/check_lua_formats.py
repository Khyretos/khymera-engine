#!/usr/bin/env python3
"""Checks the format strings given to Lua's own formatter.

    python3 tools/ci/check_lua_formats.py          exit 1 on any problem
    python3 tools/ci/check_lua_formats.py FILE...  only these files

luaL_error and lua_pushfstring format with Lua's formatter, not printf. It
knows %s %d %c %f %p %I %U and %% and nothing else: no %g, %u, %x, %ld, %zu,
no width or precision (%.2f, %5d). Given one of those, Lua doesn't print the
message at all; the script sees "invalid option '%g' to 'lua_pushfstring'".
The compiler can't catch that (printf has all of them), so this does.

kke/LuaAux.h gives both functions a printf format attribute, so -Wformat
checks the argument types; it also rejects %I and %U, which printf lacks.
For a full printf format use kke::luaError (it formats with vsnprintf).

Also checked: code includes kke/LuaAux.h, never <lauxlib.h> itself, so the
compiler's check covers every call; and the format is a string literal.

It is a text scan, not a compiler. Comments are skipped.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCAN = ["engine", "games", "demos", "tools", "tests", "samples"]
SKIP_DIRS = {"build", "_deps", "external", "third_party", ".git"}
EXTS = (".cpp", ".h", ".hpp", ".cc")
AUX = os.path.join("engine", "include", "kke", "LuaAux.h")

CALL = re.compile(r"(?<![\w:])(luaL_error|lua_pushfstring)\s*\(")
# One % conversion: %% or % followed by anything up to a conversion letter.
SPEC = re.compile(r"%(%|[-+ #0-9.*hlLqjzt]*[A-Za-z])")
ALLOWED = {"%s", "%d", "%c", "%f", "%p", "%%"}  # also valid for printf, so -Wformat checks them
LUA_ONLY = {"%I", "%U"}  # printf has no such conversion: the compiler rejects them


def strip_comments(text):
    """Blanks out comments, keeping string literals and line numbers."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c == '"' or c == "'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith('R"', i):
            m = re.match(r'R"([^(]*)\(', text[i:])
            end = text.find(")" + m.group(1) + '"', i) if m else -1
            j = n if end < 0 else end + len(m.group(1)) + 2
            out.append(text[i:j])
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def format_literal(text, start):
    """The format string of the call whose '(' ends at `start`: the adjacent
    literals after the first argument, joined. None if it isn't a literal."""
    depth, i, n = 0, start, len(text)
    while i < n:  # skip the first argument (the lua_State)
        c = text[i]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                return None
            depth -= 1
        elif c == "," and depth == 0:
            break
        i += 1
    i += 1
    parts = []
    while True:
        while i < n and text[i].isspace():
            i += 1
        if i < n and text[i] == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            parts.append(text[i + 1:j])
            i = j + 1
        else:
            break
    if not parts:
        return None
    return "".join(parts)


def check_file(path, rel):
    try:
        with open(path, encoding="utf-8") as f:
            raw = f.read()
    except (OSError, UnicodeDecodeError):
        return []
    if rel == AUX:
        return []
    text = strip_comments(raw)
    problems = []
    for m in re.finditer(r'#\s*include\s*[<"](lauxlib\.h|lua\.hpp)[>"]', text):
        line = text.count("\n", 0, m.start()) + 1
        problems.append(f"{rel}:{line}: include \"kke/LuaAux.h\" instead of <{m.group(1)}> (it adds the format check)")
    for m in CALL.finditer(text):
        # A declaration ("int luaL_error(lua_State* L, ...") is not a call.
        if re.search(r"\b(int|char\s*\*)\s*$", text[max(0, m.start() - 12):m.start()]):
            continue
        line = text.count("\n", 0, m.start()) + 1
        fmt = format_literal(text, m.end())
        if fmt is None:
            problems.append(f"{rel}:{line}: {m.group(1)}'s format is not a string literal, so nothing can check it")
            continue
        for s in SPEC.finditer(fmt):
            spec = s.group(0)
            if spec in ALLOWED:
                continue
            if spec in LUA_ONLY:
                problems.append(f"{rel}:{line}: {spec} in {m.group(1)}: cast to int and use %d (or double and %f), which the compiler can check")
            else:
                problems.append(f"{rel}:{line}: {spec} in {m.group(1)}: Lua's formatter has no {spec} and would print "
                                f"\"invalid option\" instead of the message; use %s %d %c %f %p, or kke::luaError for printf formats")
    return problems


def files_to_scan(args):
    if args:
        for a in args:
            yield os.path.abspath(a)
        return
    for top in SCAN:
        for dirpath, dirnames, filenames in os.walk(os.path.join(ROOT, top)):
            dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS and not (d.startswith("build") and d != "build-setup"))
            for name in sorted(filenames):
                if name.endswith(EXTS):
                    yield os.path.join(dirpath, name)


def main(argv):
    problems = []
    count = 0
    for path in files_to_scan(argv[1:]):
        count += 1
        problems += check_file(path, os.path.relpath(path, ROOT))
    for p in problems:
        print(p)
    if problems:
        print(f"\n{len(problems)} problem(s) with Lua format strings in {count} files.")
        return 1
    print(f"Every Lua format string in {count} files is one Lua's formatter knows.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
