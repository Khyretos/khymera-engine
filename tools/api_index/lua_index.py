"""Builds the Lua API index from the bindings and their docs.

    python3 tools/api_index/lua_index.py            # writes engine/api/khy_lua_api.json and engine/api/lua/*.lua
    python3 tools/api_index/lua_index.py --check    # fails when they are out of date or a binding has no docs
    python3 tools/api_index/lua_index.py --report   # what is documented, drafted and missing, per table

Sources:
- what exists: lua_scan.py, from the engine's C++ (registerFunction, the
  ApiFunction lists, ScriptVM.cpp's Lua bootstrap). Never written by hand.
- what it does: docs/api/lua/<table>.yaml, one file per table, written by
  hand (draft.py starts one). _types.yaml has the value types (Vec, ...),
  _hooks.yaml the events scripts hook.
- examples: every cookbook recipe and every game script that calls the
  function, found by searching for `table.name(`; the recipes are run by
  tools/docs_site/run_recipes.py, so these examples are tested.

Outputs (docs/API_INDEX.md has the format):
- engine/api/khy_lua_api.json: tables, functions, hooks, types, examples, with
  stable ids (lua:physics.box, lua-hook:Think, lua-type:Vec, lua-table:physics).
- engine/api/lua/*.lua: the same as LuaCATS annotations (---@meta), so
  lua-language-server (MIT) gives autocomplete, hover and type checks.
"""

import argparse
import json
import os
import re
import sys

import yaml

import common
import lua_scan

ROOT = common.ROOT
DOCS_DIR = os.path.join(ROOT, "docs", "api", "lua")
OUT_JSON = os.path.join(ROOT, "engine", "api", "khy_lua_api.json")
OUT_LUA = os.path.join(ROOT, "engine", "api", "lua")
EXAMPLE_DIRS = ["docs/cookbook/recipes", "games", "demos"]

BASE_TYPES = {"number", "integer", "string", "boolean", "table", "function", "any", "nil", "Vec", "thread", "userdata"}
TIP_MAX = 90
STABILITY = {"stable", "experimental"}


# --- YAML in and out -----------------------------------------------------

class _Dumper(yaml.SafeDumper):
    pass


def _str_rep(dumper, s):
    style = "|" if "\n" in s else None
    return dumper.represent_scalar("tag:yaml.org,2002:str", s, style=style)


_Dumper.add_representer(str, _str_rep)


def dump_yaml(data):
    return yaml.dump(data, Dumper=_Dumper, sort_keys=False, allow_unicode=True, width=110, default_flow_style=False)


class _Loader(yaml.SafeLoader):
    """YAML 1.2 booleans: only true and false. (YAML 1.1 reads on, off, yes, no
    and y as booleans, and `name: on` is a real parameter name here.)"""


_Loader.yaml_implicit_resolvers = {k: [r for r in v if r[0] != "tag:yaml.org,2002:bool"]
                                   for k, v in yaml.SafeLoader.yaml_implicit_resolvers.items()}
_Loader.add_implicit_resolver("tag:yaml.org,2002:bool", re.compile(r"^(?:true|True|TRUE|false|False|FALSE)$"),
                              list("tTfF"))


def load_yaml(path):
    with open(path, encoding="utf-8") as f:
        return yaml.load(f, Loader=_Loader)


def load_docs():
    out = {}
    if not os.path.isdir(DOCS_DIR):
        return out
    for n in sorted(os.listdir(DOCS_DIR)):
        if n.endswith(".yaml") and not n.startswith("_"):
            d = load_yaml(os.path.join(DOCS_DIR, n)) or {}
            out[d.get("table", n[:-5])] = d
    return out


def load_extra(name):
    path = os.path.join(DOCS_DIR, name)
    if not os.path.exists(path):
        return []
    return load_yaml(path) or []


# --- examples ---------------------------------------------------------------

def find_examples(names):
    """Where each `table.name` is called in the cookbook and the games: {qualified: [{path, line}]}."""
    want = set(names)
    call = re.compile(r"\b([A-Za-z_]\w*)\.([A-Za-z_]\w*)\s*[({\"']")
    found = {}
    for top in EXAMPLE_DIRS:
        for dirpath, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs[:] = sorted(d for d in dirs if not d.startswith("."))  # sorted: the same on every PC; .khy/ (assistant undo copies) and other hidden folders are no source
            for n in sorted(files):
                if not n.endswith(".lua"):
                    continue
                path = os.path.join(dirpath, n)
                rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as f:
                    for i, line in enumerate(f, 1):
                        code = line.split("--", 1)[0]
                        for m in call.finditer(code):
                            q = f"{m.group(1)}.{m.group(2)}"
                            if q in want:
                                lst = found.setdefault(q, [])
                                if not any(e["path"] == rel for e in lst):
                                    lst.append({"path": rel, "line": i})
    for q, lst in found.items():
        # Cookbook recipes first (tested by run_recipes.py), then the smallest games' scripts.
        lst.sort(key=lambda e: (not e["path"].startswith("docs/cookbook"), e["path"]))
        del lst[6:]
    return found


# --- checks -----------------------------------------------------------------

def type_names(t):
    """'Vec|nil', 'table<string, number>', 'integer[]' -> the plain names in it."""
    t = re.sub(r"<[^>]*>", "", t or "")
    return [p.strip().rstrip("[]?").strip() for p in re.split(r"[|,]", t) if p.strip()]


def check_entry(where, e, known_types, problems, draft):
    if draft:
        return
    if not e.get("tip"):
        problems.append(f"{where}: no tip")
    elif len(e["tip"]) > TIP_MAX:
        problems.append(f"{where}: tip is {len(e['tip'])} characters (at most {TIP_MAX})")
    if not e.get("doc"):
        problems.append(f"{where}: no doc")
    if e.get("stability", "stable") not in STABILITY:
        problems.append(f"{where}: stability must be one of {sorted(STABILITY)}")
    for p in e.get("params", []) + e.get("fields", []):
        for tn in type_names(p.get("type", "")):
            if tn not in known_types:
                problems.append(f"{where}: unknown type '{tn}' (add it to _types.yaml)")
        if not p.get("doc") and p.get("name") != "...":
            problems.append(f"{where}: parameter '{p.get('name')}' has no doc")
        for fld in p.get("fields", []):
            for tn in type_names(fld.get("type", "")):
                if tn not in known_types:
                    problems.append(f"{where}: unknown type '{tn}' in field '{fld.get('name')}'")
    for r in e.get("returns", []):
        for tn in type_names(r.get("type", "")):
            if tn not in known_types:
                problems.append(f"{where}: unknown return type '{tn}'")


# --- building -------------------------------------------------------------

def check_returns(where, f, guess, problems, draft):
    """The most values the binding gives back (its `return N;` lines) must be what the docs list."""
    counts = guess.get("returns") or []
    if draft or not counts or guess.get("returns_other") or f.get("returns_vary"):
        return
    listed = len(f.get("returns", []))
    if max(counts) != listed:
        problems.append(f"{where}: the code gives back up to {max(counts)} value(s), the docs list {listed} "
                        "(returns_vary: true if that is right)")


def signature(table, f):
    params = []
    for p in f.get("params", []):
        n = p["name"]
        if p.get("optional") or "default" in p:
            n += "?"
        params.append(n)
    call = f"{table}.{f['name']}" if f["name"] else table
    s = f"{call}({', '.join(params)})"
    rets = [r.get("name") or r.get("type", "any") for r in f.get("returns", [])]
    if rets:
        s += " -> " + ", ".join(rets)
    return s


def build():
    bindings = lua_scan.scan()
    docs = load_docs()
    types = load_extra("_types.yaml")
    hooks = load_extra("_hooks.yaml")
    known_types = BASE_TYPES | {"HookName"} | {t["name"] for t in types} | {a for t in types for a in t.get("aliases", [])}
    problems, missing, stale = [], [], []
    public = {k: b for k, b in bindings.items() if not k[0].startswith("__")}
    examples = find_examples([f"{t}.{n}" for t, n in public if n])

    tables = []
    counts = {"functions": 0, "documented": 0, "draft": 0, "missing": 0}
    for t in sorted({t for t, _ in public}, key=lambda t: (t not in ("Vec", "hook", "timer", "khy"), t)):
        d = docs.get(t, {})
        by_name = {f["name"]: f for f in d.get("functions", [])}
        fns = []
        for (tt, n), b in sorted(public.items()):
            if tt != t:
                continue
            counts["functions"] += 1
            f = by_name.get(n)
            fid = f"lua:{t}.{n}" if n else f"lua:{t}"
            if f is None:
                missing.append(fid)
                counts["missing"] += 1
                f = {"name": n, "tip": "", "doc": b.get("cpp_doc", ""), "review": "missing"}
            draft = f.get("review") in ("draft", "missing")
            if f.get("review") == "draft":
                counts["draft"] += 1
            elif not draft:
                counts["documented"] += 1
            check_entry(fid, f, known_types, problems, draft)
            check_returns(fid, f, b.get("guess") or {}, problems, draft)
            entry = {
                "id": fid,
                "name": n,
                "qualified": f"{t}.{n}" if n else t,
                "signature": signature(t, f),
                "tip": f.get("tip", ""),
                "doc": f.get("doc", ""),
                "params": f.get("params", []),
                "returns": f.get("returns", []),
                "side": b["side"],
                "sources": b["sources"],
                "stability": f.get("stability", "stable"),
            }
            for k in ("details", "example", "deprecated", "see", "errors", "since"):
                if f.get(k):
                    entry[k] = f[k]
            if b.get("cpp_label"):
                entry["node"] = b["cpp_label"]
            ex = examples.get(entry["qualified"], [])
            if ex:
                entry["examples"] = ex
            if draft:
                entry["review"] = f.get("review")
            fns.append(entry)
        for n in by_name:
            if (t, n) not in public:
                stale.append(f"lua:{t}.{n}")
        tables.append({
            "id": f"lua-table:{t}",
            "name": t,
            "module": d.get("module", ""),
            "tip": d.get("tip", ""),
            "doc": d.get("doc", ""),
            **({"page": d["page"]} if d.get("page") else {}),
            "functions": fns,
        })
    for t in docs:
        if t not in {x for x, _ in public}:
            stale.append(f"lua-table:{t}")

    # Hooks: every event the engine runs must be described.
    run = hook_names()
    hook_out = []
    for h in hooks:
        hid = f"lua-hook:{h['name']}"
        check_entry(hid, h, known_types, problems, h.get("review") == "draft")
        hook_out.append({"id": hid, **h})
    described = {h["name"] for h in hooks}
    for n in sorted(run - described):
        missing.append(f"lua-hook:{n}")
    type_out = [{"id": f"lua-type:{t['name']}", **t} for t in types]

    data = {
        "version": 1,
        "generator": "tools/api_index/lua_index.py",
        "counts": counts,
        "tables": tables,
        "hooks": hook_out,
        "types": type_out,
    }
    return data, problems, missing, stale


def hook_names():
    names = set()
    pat = re.compile(r'callHook(?:With)?\(\s*"(\w+)"')
    desc = re.compile(r'\.name\s*=\s*"(\w+)"')
    ternary = re.compile(r'callHookWith\(\s*[\w.]+\s*\?\s*"(\w+)"\s*:\s*"(\w+)"')
    event_list = re.compile(r'^\s*\{\s*"(\w+)"\s*,\s*"[^"]*"\s*,', re.M)
    for dirpath, dirs, files in os.walk(os.path.join(ROOT, "engine", "src")):
        dirs[:] = sorted(d for d in dirs if not d.startswith("."))  # sorted: the same on every PC; .khy/ (assistant undo copies) and other hidden folders are no source
        for n in sorted(files):
            if not n.endswith(".cpp"):
                continue
            with open(os.path.join(dirpath, n), encoding="utf-8") as f:
                code = f.read()
            names.update(pat.findall(code))
            for m in ternary.finditer(code):
                names.update(m.groups())
            # A name kept in a variable first: `const char* hook = ...; case X: hook = "RainStarted";`
            for var in set(re.findall(r"callHook(?:With)?\(\s*([a-z]\w*)\s*,", code)):
                picked = re.compile(r"\b" + var + r'\s*=\s*([^;=]*"\w+"[^;]*);')
                for m in picked.finditer(code):
                    names.update(re.findall(r'"([A-Z]\w+)"', m.group(1)))
            # The ApiEvent lists (playApiEvents(), aiApiEvents(), ...): events the node graph offers.
            for m in re.finditer(r"std::vector<ApiEvent>\s+\w+\(\)\s*\{(.*?)\n\}", code, re.S):
                names.update(event_list.findall(m.group(1)))
    return names


# --- LuaCATS ----------------------------------------------------------------

def lua_type(t):
    t = (t or "any").strip()
    return t


def cats_comment(text):
    return "\n".join("--- " + l if l else "---" for l in (text or "").strip().split("\n"))


def emit_cats(data):
    """{relative path: text} for engine/api/lua./"""
    files = {}
    head = ("---@meta\n-- Generated by tools/api_index/lua_index.py from docs/api/lua/*.yaml.\n"
            "-- Do not edit: change the YAML and re-run (docs/API_INDEX.md).\n\n")
    out = [head]
    for t in data["types"]:
        if t.get("kind") == "alias":
            out.append(cats_comment(t.get("doc", "")))
            out.append(f"---@alias {t['name']} {t.get('type', 'any')}\n")
            continue
        out.append(cats_comment(t.get("doc", "")))
        out.append(f"---@class {t['name']}")
        for fld in t.get("fields", []):
            out.append(f"---@field {fld['name']} {lua_type(fld.get('type'))} {fld.get('doc', '')}".rstrip())
        for op in t.get("operators", []):
            out.append(f"---@operator {op}")
        # A class whose name is also a global function (Vec): the methods go on a
        # local of the class type, the constructor is declared below.
        holder = t["name"] + "Class" if t.get("constructor") else t["name"]
        out.append(f"local {holder} = {{}}\n")
        for m in t.get("methods", []):
            out.append(cats_comment(m.get("doc", "")))
            for p in m.get("params", []):
                out.append(f"---@param {p['name']} {lua_type(p.get('type'))} {p.get('doc', '')}".rstrip())
            for r in m.get("returns", []):
                out.append(f"---@return {lua_type(r.get('type'))} {r.get('name', '')} {r.get('doc', '')}".rstrip())
            out.append(f"function {holder}:{m['name']}({', '.join(p['name'] for p in m.get('params', []))}) end\n")
        c = t.get("constructor")
        if c:
            out.append(cats_comment(c.get("doc", "")))
            for p in c.get("params", []):
                out.append(f"---@param {p['name']}{'?' if p.get('optional') else ''} {lua_type(p.get('type'))} {p.get('doc', '')}".rstrip())
            out.append(f"---@return {t['name']}")
            out.append(f"function {t['name']}({', '.join(p['name'] for p in c.get('params', []))}) end\n")
    if data["hooks"]:
        out.append("---@alias HookName")
        for h in data["hooks"]:
            out.append(f'---| "{h["name"]}" # {h.get("tip", "")}'.rstrip())
        out.append("")
    files["_types.lua"] = "\n".join(out) + "\n"

    for tbl in data["tables"]:
        lines = [head]
        name = tbl["name"]
        if name == "Vec":
            continue
        lines.append(cats_comment(tbl.get("doc") or tbl.get("tip")))
        lines.append(f"{name} = {{}}\n")
        for f in tbl["functions"]:
            lines.append(cats_comment(f.get("doc") or f.get("tip")))
            if f.get("deprecated"):
                lines.append(f"---@deprecated {f['deprecated']}")
            for p in f["params"]:
                pname = p["name"]
                opt = "?" if (p.get("optional") or "default" in p) and pname != "..." else ""
                ptype = lua_type(p.get("type"))
                if p.get("fields") and ptype == "table":
                    inner = ", ".join(f"{x['name']}{'?' if x.get('optional') or 'default' in x else ''}: {lua_type(x.get('type'))}"
                                      for x in p["fields"])
                    ptype = "{" + inner + "}"
                doc = p.get("doc", "")
                if "default" in p:
                    doc = (doc + f" (default {p['default']})").strip()
                lines.append(f"---@param {pname}{opt} {ptype} {doc}".rstrip())
            for r in f["returns"]:
                lines.append(f"---@return {lua_type(r.get('type'))} {r.get('name', '')} {r.get('doc', '')}".rstrip())
            args = ", ".join(p["name"] for p in f["params"])
            lines.append(f"function {name}.{f['name']}({args}) end\n")
        files[f"{name}.lua"] = "\n".join(lines) + "\n"
    return files


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--report", action="store_true")
    ap.add_argument("--strict", action="store_true", help="also fail on drafts and missing docs")
    a = ap.parse_args()
    data, problems, missing, stale = build()
    c = data["counts"]
    if a.report:
        for t in data["tables"]:
            fs = t["functions"]
            d = sum(1 for f in fs if "review" not in f)
            print(f"{t['name']:16} {d:3}/{len(fs):3} documented")
        print(f"\n{c['documented']}/{c['functions']} functions documented, {c['draft']} drafts, {c['missing']} missing")
        print(f"hooks missing: {[m for m in missing if m.startswith('lua-hook:')]}")
        return 0
    rc = 0
    for p in problems:
        print("docs:", p, file=sys.stderr)
    for s in stale:
        print(f"docs: {s} is documented but the engine has no such binding (renamed or removed?)", file=sys.stderr)
    if problems or stale:
        rc = 1
    if missing or c["draft"]:
        msg = f"{c['missing']} functions without docs, {c['draft']} drafts not yet reviewed, {sum(1 for m in missing if m.startswith('lua-hook:'))} hooks not described"
        print(("docs: " if a.strict else "note: ") + msg, file=sys.stderr)
        if a.strict:
            rc = 1
    text = json.dumps(data, indent=1, ensure_ascii=False) + "\n"
    rc |= common.write_or_check(OUT_JSON, text, a.check)
    files = emit_cats(data)
    for rel, body in sorted(files.items()):
        rc |= common.write_or_check(os.path.join(OUT_LUA, rel), body, a.check)
    if os.path.isdir(OUT_LUA):
        for n in os.listdir(OUT_LUA):
            if n not in files:
                if a.check:
                    print(f"engine/api/lua/{n} is left over: run lua_index.py", file=sys.stderr)
                    rc = 1
                else:
                    os.remove(os.path.join(OUT_LUA, n))
    return rc


if __name__ == "__main__":
    sys.exit(main())
