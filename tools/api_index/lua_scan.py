"""Finds every Lua function the engine binds, straight from the C++ source.

The truth of what exists: each `registerFunction("table", "name", ...)`, each
documented binding (`registerFunction(api("name", ...))` and the ApiFunction
lists bound in a loop: play, rules, orders, ai), and each
`function table.name(...)` in ScriptVM.cpp's Lua bootstrap (and ScriptConsole.cpp's). For every one it
also reads the binding's body and guesses what it takes and gives back
(luaL_checknumber(L, 1) is a required number first, fieldVec3(L, 1, "pos", ...)
is a `pos` field of a table first, lua_pushboolean is a boolean result), which
`draft.py` turns into a starting point for the hand-written docs and
`lua_index.py` checks the docs against.
"""

import os
import re

import common

ROOT = common.ROOT
SOURCES = ["engine/src", "games", "demos"]  # games and demos register tables of their own (cb, p2, carry...): TD-22
SERVER_DIRS = ("engine/src/server/",)
# Shared bindings both the game (ScriptModule) and the dedicated server (ServerScripts) bind.
BOTH_FILES = ("engine/src/ScriptVM.cpp", "engine/src/ScriptCalls.cpp", "engine/src/ScriptTables.cpp",
              "engine/src/ScriptStore.cpp", "engine/src/ScriptBreakables.cpp")

REGISTER = re.compile(r'registerFunction\(\s*"(\w+)"\s*,\s*"(\w+)"')
REGISTER_EACH = re.compile(r'registerFunction\(\s*"(\w+)"\s*,\s*(\w+)\.name\b')
REGISTER_API = re.compile(r'registerFunction\(\s*api\(\s*"(\w+)"')
LUA_FN = re.compile(r"^function\s+(\w+)\.(\w+)\s*\(([^)]*)\)")
LUA_GLOBAL_FN = re.compile(r"^function\s+(Vec)\s*\(([^)]*)\)")
# The ApiFunction lists bound in a loop (`for (const ApiFunction& api : playApiFunctions())`).
LIST_FILES = {
    "engine/src/PlayScript.cpp": "play",
    "engine/src/RulesScript.cpp": "rules",
    "engine/src/TuneScript.cpp": "tune",
    "engine/src/OrderScript.cpp": None,  # table read from the file (f.table = "...")
    "engine/src/ai/AiScript.cpp": "ai",
    "engine/src/ScriptStateMachine.cpp": "fsm",
}
# In the blanked source the strings are spaces between their quotes.
LIST_CALL = re.compile(r'(?<![\w.])fn\(\s*"(\s*)"')


def _strip_strings_and_comments(code):
    """Same length, strings and comments blanked: safe brace matching."""
    out, i, n = [], 0, len(code)
    while i < n:
        c = code[i]
        if code.startswith("//", i):
            j = code.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif code.startswith("/*", i):
            j = code.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", code[i:j]))
            i = j
        elif c == 'R' and code.startswith('R"', i):
            m = re.match(r'R"([^(]*)\(', code[i:])
            if m:
                end = code.find(")" + m.group(1) + '"', i)
                j = n if end < 0 else end + len(m.group(1)) + 2
                out.append(re.sub(r"[^\n]", " ", code[i:j]))
                i = j
            else:
                out.append(c)
                i += 1
        elif c in "\"'":
            j = i + 1
            while j < n and code[j] != c:
                j += 2 if code[j] == "\\" else 1
            out.append(c + " " * (j - i - 1) + (c if j < n else ""))
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def _body_after(code, blank, start):
    """The text of the first { ... } block at or after `start` (the lambda)."""
    i = blank.find("{", start)
    semi = blank.find(";", start)
    if i < 0 or (0 <= semi < i):
        return ""
    depth = 0
    for j in range(i, len(blank)):
        if blank[j] == "{":
            depth += 1
        elif blank[j] == "}":
            depth -= 1
            if depth == 0:
                return code[i:j + 1]
    return code[i:]


ARG_PATTERNS = [
    (re.compile(r"luaL_checknumber\(\s*L\s*,\s*(\d+)"), "number", False),
    (re.compile(r"luaL_checkinteger\(\s*L\s*,\s*(\d+)"), "integer", False),
    (re.compile(r"luaL_checkstring\(\s*L\s*,\s*(\d+)"), "string", False),
    (re.compile(r"luaL_checklstring\(\s*L\s*,\s*(\d+)"), "string", False),
    (re.compile(r"luaL_optnumber\(\s*L\s*,\s*(\d+)"), "number", True),
    (re.compile(r"luaL_optinteger\(\s*L\s*,\s*(\d+)"), "integer", True),
    (re.compile(r"luaL_optstring\(\s*L\s*,\s*(\d+)"), "string", True),
    (re.compile(r"lua_toboolean\(\s*L\s*,\s*(\d+)"), "boolean", True),
    (re.compile(r"toVec3\(\s*L\s*,\s*(\d+)"), "Vec", False),
    (re.compile(r"luaL_checktype\(\s*L\s*,\s*(\d+)\s*,\s*LUA_TTABLE"), "table", False),
    (re.compile(r"luaL_checktype\(\s*L\s*,\s*(\d+)\s*,\s*LUA_TFUNCTION"), "function", False),
    (re.compile(r"lua_istable\(\s*L\s*,\s*(\d+)"), "table", True),
    (re.compile(r"lua_isfunction\(\s*L\s*,\s*(\d+)"), "function", True),
    (re.compile(r"\bref\(\s*L\s*,\s*(\d+)"), "function", False),
    (re.compile(r"lua_tonumber\(\s*L\s*,\s*(\d+)"), "number", True),
    (re.compile(r"lua_tointeger\(\s*L\s*,\s*(\d+)"), "integer", True),
    (re.compile(r"lua_tostring\(\s*L\s*,\s*(\d+)"), "string", True),
    (re.compile(r"toJson\(\s*L\s*,\s*(\d+)"), "any", False),
]
FIELD = re.compile(r'(fieldNumber|fieldBool|fieldVec3|fieldString|lua_getfield)\(\s*L\s*,\s*(-?\d+)\s*,\s*"(\w+)"')
FIELD_TYPE = {"fieldNumber": "number", "fieldBool": "boolean", "fieldVec3": "Vec", "fieldString": "string",
              "lua_getfield": "any"}
PUSH = [
    (re.compile(r"lua_pushboolean"), "boolean"),
    (re.compile(r"lua_pushnumber"), "number"),
    (re.compile(r"lua_pushinteger"), "integer"),
    (re.compile(r"lua_pushstring|lua_pushlstring|lua_pushfstring"), "string"),
    (re.compile(r"pushVec3"), "Vec"),
    (re.compile(r"lua_newtable|lua_createtable"), "table"),
    (re.compile(r"lua_pushnil"), "nil"),
]
ERROR = re.compile(r'luaL_error\(\s*L\s*,\s*"((?:[^"\\]|\\.)*)"')


def guess(body):
    """What a binding's body takes and gives back, as far as the source shows."""
    args = {}
    for pat, typ, optional in ARG_PATTERNS:
        for m in pat.finditer(body):
            k = int(m.group(1))
            if k not in args:
                args[k] = {"type": typ, "optional": optional}
            elif args[k]["optional"] and not optional:
                args[k] = {"type": typ, "optional": False}
    fields = {}
    for m in FIELD.finditer(body):
        idx, name = int(m.group(2)), m.group(3)
        fields.setdefault(idx, {}).setdefault(name, FIELD_TYPE[m.group(1)])
    pushes = sorted({t for pat, t in PUSH if pat.search(body)})
    returns = sorted({int(x) for x in re.findall(r"\breturn\s+(\d+)\s*;", body)})
    # A return that isn't a plain count (return fail(...), return helper(L, ...)): the count can't be read.
    returns_other = bool(re.search(r"\breturn\s+(?!\d+\s*;)(?!luaL_error\b)(?!luaL_argerror\b)[A-Za-z_]", body))
    errors = [m.group(1) for m in ERROR.finditer(body)]
    return {"args": args, "fields": fields, "pushes": pushes, "returns": returns, "returns_other": returns_other,
            "errors": errors[:6]}


def scan(root=ROOT):
    """Every binding: {(table, name): {table, name, sources: [path:line], side: client|server|both, guess, ...}}."""
    found = {}

    def add(table, name, rel, line, **extra):
        key = (table, name)
        side = "server" if rel.startswith(SERVER_DIRS) else "both" if rel in BOTH_FILES else "client"
        e = found.get(key)
        if e is None:
            e = found[key] = {"table": table, "name": name, "sources": [], "sides": set(), **extra}
        else:
            for k, v in extra.items():
                if v and not e.get(k):
                    e[k] = v
        e["sources"].append(f"{rel}:{line}")
        e["sides"].add(side)

    for folder in SOURCES:
        for dirpath, dirs, names in os.walk(os.path.join(root, folder)):
            dirs[:] = sorted(d for d in dirs if not d.startswith("."))  # sorted: the same on every PC; .khy/ (assistant undo copies) and other hidden folders are no source
            for n in sorted(names):
                if not n.endswith(".cpp"):
                    continue
                path = os.path.join(dirpath, n)
                rel = os.path.relpath(path, root).replace(os.sep, "/")
                with open(path, encoding="utf-8") as f:
                    code = f.read()
                blank = _strip_strings_and_comments(code)
                line_of = _line_index(code)
                for m in REGISTER.finditer(code):
                    if blank[m.start()] != "r":
                        continue  # inside a comment
                    body = _body_after(code, blank, m.end())
                    add(m.group(1), m.group(2), rel, line_of(m.start()), guess=guess(body))
                # registerFunction("sky", k.name, ...) in `for (const Knob& k : kKnobs)`: one per entry of the array.
                for m in REGISTER_EACH.finditer(code):
                    var = m.group(2)
                    loop = list(re.finditer(r"for\s*\(\s*const\s+\w+\s*&\s*" + var + r"\s*:\s*(\w+)\s*\)", code[:m.start()]))
                    if not loop:
                        continue
                    arr = re.search(re.escape(loop[-1].group(1)) + r"\s*\[\s*\]\s*=\s*\{(.*?)\};", code, re.S)
                    if not arr:
                        continue
                    body = _body_after(code, blank, m.end())
                    for name in re.findall(r'\{\s*"(\w+)"', arr.group(1)):
                        add(m.group(1), name, rel, line_of(m.start()), guess=guess(body), generated_from=loop[-1].group(1))
                if rel in LIST_FILES:
                    table = LIST_FILES[rel]
                    if table is None:
                        tm = re.search(r'\.table\s*=\s*"(\w+)"', code)
                        table = tm.group(1) if tm else "orders"
                    for m in REGISTER_API.finditer(code):
                        body = _body_after(code, blank, code.find("[", m.end()))
                        add(table, m.group(1), rel, line_of(m.start()), guess=guess(body),
                            cpp_doc=_cpp_doc(code, m.start()), cpp_params=_api_params(code, blank, m.start() + len("registerFunction(")))
                    if table != "fsm":
                        for m in LIST_CALL.finditer(blank):
                            name = code[m.start(1):m.end(1)]
                            strings = _string_args(code, blank, m.end())
                            label = strings[0] if strings else ""
                            doc = strings[-1] if len(strings) >= 2 else ""
                            add(table, name, rel, line_of(m.start()), guess=_loop_guess(code, blank, name),
                                cpp_doc=_unescape(doc), cpp_label=label, cpp_params=_api_params(code, blank, m.start()))
                if n in ("ScriptVM.cpp", "ScriptConsole.cpp"):  # functions written in Lua
                    for i, line in enumerate(code.split("\n"), 1):
                        s = line.strip()
                        m = LUA_FN.match(s)
                        if m:
                            add(m.group(1), m.group(2), rel, i, lua_args=[a.strip() for a in m.group(3).split(",") if a.strip()])
                        m = LUA_GLOBAL_FN.match(s)
                        if m:
                            add("Vec", "", rel, i, lua_args=[a.strip() for a in m.group(2).split(",") if a.strip()])
    for e in found.values():
        sides = e["sides"]
        e["side"] = "both" if "both" in sides or len(sides) == 2 else next(iter(sides))
        del e["sides"]
    return found


def _string_args(code, blank, pos):
    """The string arguments after the name, up to the first `{` (adjacent literals joined)."""
    out, cur, i = [], None, pos
    while i < len(blank):
        c = blank[i]
        if c == '"':
            j = i + 1
            while blank[j] != '"':
                j += 1
            piece = code[i + 1:j]
            cur = piece if cur is None else cur + piece
            i = j + 1
            continue
        if c == ",":
            if cur is not None:
                out.append(cur)
                cur = None
        elif c in "{)":
            break
        elif not c.isspace():
            if cur is not None:
                out.append(cur)
                cur = None
        i += 1
    if cur is not None:
        out.append(cur)
    return out


PARAM_CALL = re.compile(r'(?:param|ApiParam)\s*[({]\s*"(\w+)"\s*,\s*([\w:"]+)\s*,\s*"((?:[^"\\]|\\.)*)"(?:\s*,\s*"((?:[^"\\]|\\.)*)")?')
NAMED_PARAM = {"units()": ("units", "thing", "Who", "order.selected()"), "machineParam": ("machine", "number", "Machine", "")}


def _api_params(code, blank, start):
    """The ApiParams inside fn(...)/api(...) at `start`: [{name, type, label, fallback}], the last one being the result
    when it stands after the {...} list."""
    i = blank.find("(", start)
    depth, j = 0, i
    while j < len(blank):
        if blank[j] == "(":
            depth += 1
        elif blank[j] == ")":
            depth -= 1
            if depth == 0:
                break
        j += 1
    text = code[i:j + 1]
    # the {...} list of params, then maybe a result param
    lb = blank.find("{", i, j)
    out = {"params": [], "result": None}
    if lb < 0:
        return out
    depth, k = 0, lb
    while k < j:
        if blank[k] == "{":
            depth += 1
        elif blank[k] == "}":
            depth -= 1
            if depth == 0:
                break
        k += 1
    inner, rest = code[lb:k + 1], code[k + 1:j + 1]

    def parse(t):
        res = []
        pos = 0
        while True:
            cands = [(m.start(), "p", m) for m in [PARAM_CALL.search(t, pos)] if m]
            for key in NAMED_PARAM:
                q = t.find(key, pos)
                if q >= 0:
                    cands.append((q, "n", key))
            if not cands:
                break
            at, kind, m = min(cands, key=lambda c: c[0])
            if kind == "p":
                typ = m.group(2).replace("api_type::", "").strip('"')
                res.append({"name": m.group(1), "type": typ, "label": _unescape(m.group(3)), "fallback": _unescape(m.group(4) or "")})
                pos = m.end()
            else:
                n, typ, label, fb = NAMED_PARAM[m]
                res.append({"name": n, "type": typ, "label": label, "fallback": fb})
                pos = at + len(m)
        return res

    out["params"] = parse(inner)
    r = parse(rest)
    if r:
        out["result"] = r[0]
    return out


def _unescape(s):
    return s.replace('\\"', '"').replace("\\n", "\n")


def _cpp_doc(code, start):
    """api("name", "label", "doc", ...): the doc string of a documented binding."""
    m = re.compile(r'api\(\s*"\w+"\s*,\s*"((?:[^"\\]|\\.)*)"\s*,\s*"((?:[^"\\]|\\.)*)"').search(code, start)
    return _unescape(m.group(2)) if m else ""


def _loop_guess(code, blank, name):
    """The body of `if (n == "name")` in a binding loop."""
    m = re.search(r'n\s*==\s*"' + re.escape(name) + r'"', code)
    if not m:
        return guess("")
    return guess(_body_after(code, blank, m.end()))


def _line_index(code):
    starts = [0]
    for i, c in enumerate(code):
        if c == "\n":
            starts.append(i + 1)

    def line_of(pos):
        lo, hi = 0, len(starts) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if starts[mid] <= pos:
                lo = mid
            else:
                hi = mid - 1
        return lo + 1

    return line_of


if __name__ == "__main__":
    import collections
    b = scan()
    print(len(b), "bindings in", len({t for t, _ in b}), "tables")
    print(collections.Counter(t for t, _ in b).most_common())
