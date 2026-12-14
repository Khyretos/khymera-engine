#!/usr/bin/env python3
"""Find `local a, b = f and f(x)`: an `and`/`or` gives one value, so b is always nil (KD hit it twice on 14 Dec).

    check_lua_and_multi.py [PATH...]     (default: games, demos, engine/scripts, tools: every .lua under them)

Lua cuts a call's results to one inside an expression: `f and f(x)` is `f(x)`'s first result or `f`, never two values.
So `local id, why = models and models.load(p)` leaves `why` nil even when the load says why it failed. The fix is two
lines:

    local id, why
    if models then id, why = models.load(p) end

The script checker gives the same as K115 (docs/LUA_CHECK.md). Exit 0 = none, 1 = found (file:line and the fix),
2 = bad path.
"""
import os
import re
import sys

ROOTS = ("games", "demos", "engine/scripts", "tools")
# Two or more names (locals or fields) on the left of one `=` (not ==, ~=, <=, >=).
LHS = re.compile(r"^\s*(local\s+)?((?:[A-Za-z_][\w.\[\]\"']*\s*,\s*)+[A-Za-z_][\w.\[\]\"']*)\s*=(?!=)\s*(.*)$")


def strip_strings(line):
    """The line, same length, with string contents blanked to x and a -- comment blanked to spaces (brackets or
    and/or inside them would confuse the scan); positions still match the real line."""
    out, i, n = list(line), 0, len(line)
    while i < n:
        c = line[i]
        if c in "\"'":
            j = i + 1
            while j < n and line[j] != c:
                j += 2 if line[j] == "\\" else 1
            for k in range(i + 1, min(j, n)):
                out[k] = "x"
            i = j + 1
            continue
        if line.startswith("--", i):
            for k in range(i, n):
                out[k] = " "
            break
        i += 1
    return "".join(out)


def top_level(rhs):
    """(has a top-level comma, top-level and/or words, ends in a call at the top level)."""
    depth, comma, words, last_close = 0, False, [], -1
    for m in re.finditer(r"[(){}\[\],]|\band\b|\bor\b", rhs):
        t = m.group(0)
        if t in "([{":
            depth += 1
        elif t in ")]}":
            depth -= 1
            if depth == 0 and t == ")":
                last_close = m.end()
        elif depth == 0 and t == ",":
            comma = True
        elif depth == 0 and t in ("and", "or"):
            words.append(m.start())
    ends_call = last_close >= 0 and rhs[last_close:].strip() == "" and bool(words) and last_close > words[-1]
    return comma, words, ends_call


def scan(path):
    found = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for no, raw in enumerate(f, 1):
            raw = raw.rstrip("\n")
            line = strip_strings(raw)
            m = LHS.match(line)
            if not m:
                continue
            comma, words, ends_call = top_level(m.group(3))
            if comma or not words or not ends_call:
                continue
            names = [x.strip() for x in m.group(2).split(",")]
            start = m.start(3)
            cut = start + words[-1]
            word = "and" if line.startswith("and", cut) else "or"
            test = raw[start:cut].strip()
            call = raw[cut + len(word):len(line.rstrip())].strip()
            rhs_text = raw[start:len(line.rstrip())].strip()
            fix_decl = ("local " if m.group(1) else "") + ", ".join(names)
            if word == "or":  # a, b = x or f(): keep x as the first value, call only when it is missing
                fix_decl += " = " + test
                test = "not " + names[0]
            found.append((no, names, rhs_text, fix_decl, test, call))
    return found


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    paths = argv or [p for p in (os.path.join(root, r) for r in ROOTS) if os.path.exists(p)]
    files = []
    for p in paths:
        if os.path.isfile(p):
            files.append(p)
        elif os.path.isdir(p):
            for dp, dn, fn in os.walk(p):
                dn[:] = [d for d in dn if not d.startswith(".") and d not in ("build", "node_modules", "third_party")]
                files += [os.path.join(dp, f) for f in fn if f.endswith(".lua")]
        else:
            print(f"check_lua_and_multi: no such path: {p}", file=sys.stderr)
            return 2
    bad = 0
    for path in sorted(files):
        for no, names, rhs, decl, test, call in scan(path):
            bad += 1
            rel = os.path.relpath(path, root)
            print(f"{rel}:{no}: {', '.join(names)} = {rhs}: an and/or gives one value, so {', '.join(names[1:])} "
                  f"{'is' if len(names) == 2 else 'are'} always nil. Write it in two lines:")
            print(f"    {decl}")
            print(f"    if {test} then {', '.join(names)} = {call} end")
    print("check_lua_and_multi: " + ("OK" if not bad else f"{bad} place(s) where an and/or drops the second value (K115)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
