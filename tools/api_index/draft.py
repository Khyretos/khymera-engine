"""Writes a first draft of docs/api/lua/<table>.yaml for bindings that have none.

The draft takes what the source shows (lua_scan.py's guesses: arguments,
table fields, results, error messages), the C++ doc of documented bindings,
and the text docs/SCRIPTING.md already has about the function. Every drafted
function is marked `review: draft`; lua_index.py counts those as not yet
documented until a person (or Claude) has checked and finished them.

    python3 tools/api_index/draft.py            # drafts every missing table/function
    python3 tools/api_index/draft.py physics    # only these tables
"""

import os
import re
import sys

import yaml

import common
import lua_scan
import lua_index

ROOT = common.ROOT


def scripting_rows():
    """docs/SCRIPTING.md: the API table rows, by table, and the per-function rows (`play.spawn(...)` | what)."""
    rows, fn_rows = {}, {}
    with open(os.path.join(ROOT, "docs", "SCRIPTING.md"), encoding="utf-8") as f:
        for line in f:
            m = re.match(r"^\|\s*`(\w+)`\s*\|\s*(.+?)\s*\|\s*$", line)
            if m:
                rows[m.group(1)] = m.group(2)
                continue
            m = re.match(r"^\|\s*`(\w+)\.(\w+)([^`]*)`(.*?)\|\s*(.+?)\s*\|\s*$", line)
            if m:
                fn_rows[(m.group(1), m.group(2))] = (m.group(1) + "." + m.group(2) + m.group(3) + m.group(4).strip(), m.group(5))
    return rows, fn_rows


def snippet(row, name, names):
    """The part of a SCRIPTING.md table row about one function."""
    if not row:
        return ""
    pat = re.compile(r"`" + re.escape(name) + r"\b[^`]*`")
    m = pat.search(row)
    if not m:
        return ""
    start = m.start()
    others = [n for n in names if n != name]
    nxt = len(row)
    if others:
        o = re.compile(r"`(" + "|".join(re.escape(n) for n in others) + r")\b[^`]*`")
        mo = o.search(row, m.end())
        if mo:
            nxt = mo.start()
    text = row[start:nxt].strip().rstrip(",;/ ")
    return text


def draft_function(b, row_text, fn_row):
    g = b.get("guess") or {}
    params = []
    args = {int(k): v for k, v in (g.get("args") or {}).items()}
    fields = {int(k): v for k, v in (g.get("fields") or {}).items()}
    if b.get("lua_args"):
        for a in b["lua_args"]:
            params.append({"name": a.replace("...", "..."), "type": "any", "doc": ""})
    else:
        top = max(list(args) + [k for k in fields if k > 0] + [0])
        for i in range(1, top + 1):
            a = args.get(i, {"type": "any", "optional": False})
            p = {"name": f"arg{i}", "type": a["type"], "doc": ""}
            if i in fields:
                p["type"] = "table"
                p["name"] = "opts"
                p["fields"] = [{"name": k, "type": t, "optional": True, "doc": ""} for k, t in sorted(fields[i].items())]
            if a.get("optional"):
                p["optional"] = True
            params.append(p)
    returns = []
    pushes = [p for p in g.get("pushes", []) if p != "nil"]
    if g.get("returns") and max(g["returns"]) > 0:
        returns = [{"type": pushes[0] if len(pushes) == 1 else "any", "doc": ""}]
    doc = b.get("cpp_doc") or ""
    sig_hint = ""
    if fn_row:
        sig_hint, doc2 = fn_row
        doc = doc or doc2
    elif row_text:
        sig_hint = row_text
    entry = {"name": b["name"], "tip": "", "doc": doc, "params": params, "returns": returns, "review": "draft"}
    if sig_hint:
        entry["scripting_md"] = sig_hint
    if g.get("errors"):
        entry["errors_seen"] = g["errors"]
    entry["source"] = b["sources"][0]
    return entry


def main():
    only = set(sys.argv[1:])
    bindings = lua_scan.scan()
    docs = lua_index.load_docs()
    rows, fn_rows = scripting_rows()
    by_table = {}
    for (t, n), b in bindings.items():
        if t.startswith("__"):
            continue
        by_table.setdefault(t, []).append(b)
    for t, bs in sorted(by_table.items()):
        if only and t not in only:
            continue
        path = os.path.join(lua_index.DOCS_DIR, f"{t}.yaml")
        have = docs.get(t)
        existing = {f["name"] for f in (have or {}).get("functions", [])}
        missing = [b for b in sorted(bs, key=lambda b: b["name"]) if b["name"] not in existing]
        if not missing:
            continue
        names = [b["name"] for b in bs]
        data = have or {"table": t, "module": "", "tip": "", "doc": rows.get(t, ""), "functions": []}
        for b in missing:
            data["functions"].append(draft_function(b, snippet(rows.get(t, ""), b["name"], names), fn_rows.get((t, b["name"]))))
        data["functions"].sort(key=lambda f: f["name"])
        os.makedirs(lua_index.DOCS_DIR, exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(lua_index.dump_yaml(data))
        print(f"drafted {len(missing)} in {os.path.relpath(path, ROOT)}")


if __name__ == "__main__":
    main()
