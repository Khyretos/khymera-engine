#!/usr/bin/env python3
"""The examples catalogue for the editor's Examples page (docs/EXAMPLES.md).

Every cookbook recipe (docs/cookbook/recipes/**.lua) and every tutorial
step's script becomes one entry: its title and summary (the file's opening
comment), the cookbook chapter that teaches it, its picture, the engine
functions and hooks it calls, and how long it is. The same file lists, for
each Lua table, the examples that use it, and which tables have none yet.

    python3 tools/api_index/examples_index.py           # write engine/api/khy_examples.json and docs/EXAMPLES.md
    python3 tools/api_index/examples_index.py --check   # CI: fails when either file is out of date

Reads engine/api/khy_lua_api.json (tools/api_index/lua_index.py) for the names
that exist, so run that first.
"""
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RECIPES = "docs/cookbook/recipes"
CHAPTERS = "docs/cookbook"
TUTORIALS = "docs/tutorials"
OUT_JSON = "engine/api/khy_examples.json"
OUT_MD = "docs/EXAMPLES.md"

CALL = re.compile(r"\b([A-Za-z_]\w*)\.([A-Za-z_]\w*)\s*[({\"']")
HOOK = re.compile(r"\bhook\.Add\(\s*\"(\w+)\"")
LEVELS = ["first steps", "intermediate", "advanced"]


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


def header(text, name):
    """The opening comment: 'name.lua: title. More words...' -> (title, summary)."""
    lines = []
    for line in text.splitlines():
        s = line.strip()
        if not s.startswith("--"):
            break
        lines.append(s[2:].strip())
    words = " ".join(l for l in lines if l).strip()
    words = re.sub(r"^" + re.escape(name) + r"\s*:\s*", "", words)
    words = re.sub(r"\s*\((docs/[^)]*)\)\s*$", "", words)  # the "(docs/cookbook/x.md)" pointer
    if not words:
        return name, ""
    m = re.match(r"(.+?[.!?])(\s+|$)(.*)", words)
    title, rest = (m.group(1), m.group(3)) if m else (words, "")
    title = title[0].upper() + title[1:]
    return title.rstrip("."), rest.strip()


def chapter_of(rel_file, chapters):
    base = rel_file[len(CHAPTERS) + 1:] if rel_file.startswith(CHAPTERS) else rel_file
    for ch in chapters:
        if base in ch["text"] or os.path.basename(rel_file) in ch["text"]:
            return ch
    return None


def load_chapters():
    out = []
    index = read(f"{CHAPTERS}/index.md")
    order = re.findall(r"\| \[([^\]]+)\]\(([\w-]+\.md)\) \| ([^|]+) \|", index)
    for i, (title, page, learn) in enumerate(order):
        path = f"{CHAPTERS}/{page}"
        if os.path.isfile(os.path.join(ROOT, path)):
            out.append({"title": title, "page": path, "learn": learn.strip(), "order": i, "text": read(path)})
    return out


def level(entry):
    """A rough level from how much it does: short scripts with few calls are first steps."""
    n, calls = entry["lines"], len(entry["functions"])
    return LEVELS[0] if n <= 40 and calls <= 6 else LEVELS[1] if n <= 120 else LEVELS[2]


def build():
    api = json.load(open(os.path.join(ROOT, "engine/api/khy_lua_api.json"), encoding="utf-8"))
    known = {f["qualified"]: t["name"] for t in api["tables"] for f in t["functions"]}
    tips = {f["qualified"]: f["tip"] for t in api["tables"] for f in t["functions"]}
    hooks = {h["name"] for h in api["hooks"]}
    chapters = load_chapters()
    files = []
    for top in (RECIPES, TUTORIALS):
        for dirpath, dirs, names in os.walk(os.path.join(ROOT, top)):
            dirs.sort()
            for n in sorted(names):
                if n.endswith(".lua"):
                    files.append(os.path.relpath(os.path.join(dirpath, n), ROOT).replace(os.sep, "/"))
    examples = []
    for rel in files:
        text = read(rel)
        name = os.path.basename(rel)
        title, summary = header(text, name)
        code = "\n".join(l.split("--", 1)[0] for l in text.splitlines())
        fns = []
        for m in CALL.finditer(code):
            q = f"{m.group(1)}.{m.group(2)}"
            if q in known and q not in fns:
                fns.append(q)
        # A table that is called itself (Vec(1, 2, 3)): its one function has no dot.
        for q in known:
            if "." not in q and q not in fns and re.search(r"\b" + re.escape(q) + r"\s*\(", code):
                fns.append(q)
        used_hooks = sorted({h for h in HOOK.findall(code) if h in hooks})
        ch = chapter_of(rel, chapters)
        stem = os.path.splitext(name)[0]
        picture = f"{CHAPTERS}/media/{stem}.jpg"
        group = os.path.basename(os.path.dirname(rel))
        e = {
            "id": "example:" + os.path.splitext(rel[len("docs/"):])[0],
            "file": rel,
            "title": title,
            "summary": summary,
            "chapter": ch["title"] if ch else ("Tutorials" if rel.startswith(TUTORIALS) else ""),
            "page": ch["page"] if ch else "",
            "picture": picture if os.path.isfile(os.path.join(ROOT, picture)) else "",
            "lines": len(text.splitlines()),
            "functions": sorted(fns),
            "tables": sorted({known[q] for q in fns}),
            "hooks": used_hooks,
        }
        if group not in ("recipes", "tutorials"):
            e["set"] = group  # files that go together (a host and a player script)
        e["level"] = level(e)
        examples.append(e)
    order = {c["title"]: c["order"] for c in chapters}
    examples.sort(key=lambda e: (order.get(e["chapter"], 99), e["file"]))
    by_table = {}
    for e in examples:
        for t in e["tables"]:
            by_table.setdefault(t, []).append(e["id"])
    tables = sorted({t["name"] for t in api["tables"]})
    by_function = {}
    for e in examples:
        for q in e["functions"]:
            by_function.setdefault(q, []).append(e["id"])
    data = {
        "version": 1,
        "generator": "tools/api_index/examples_index.py",
        "counts": {
            "examples": len(examples),
            "functions_shown": len(by_function),
            "functions": len(known),
            "tables_shown": len(by_table),
            "tables": len(tables),
        },
        "chapters": [{"title": c["title"], "page": c["page"], "learn": c["learn"]} for c in chapters],
        "examples": examples,
        "byTable": {t: by_table.get(t, []) for t in tables},
        "byFunction": dict(sorted(by_function.items())),
        "tablesWithoutExamples": [t for t in tables if t not in by_table],
    }
    return data, tips


def markdown(data, tips):
    c = data["counts"]
    out = ["# Examples", "",
           "Every example that comes with the engine, by chapter and by what it uses. Each one is a",
           "small, complete script that runs in the starter game: save it into the game's `scripts/`",
           "folder and it starts at once. The editor's Examples page shows the same list, from",
           "`engine/api/khy_examples.json`; open an example there to read it, run it, or copy it into your game.",
           "",
           f"{c['examples']} examples call {c['functions_shown']} of the engine's {c['functions']} Lua functions,"
           f" from {c['tables_shown']} of its {c['tables']} tables. Every function's own example, one or two"
           " lines, is in the [Lua API reference](reference/lua-api.md) and in the editor's tooltips.",
           "",
           "This page is made by `tools/api_index/examples_index.py`; CI fails when it is out of date.",
           "Don't edit it by hand: change the recipe's opening comment instead.", ""]
    by_id = {e["id"]: e for e in data["examples"]}
    seen_chapters = []
    for e in data["examples"]:
        if e["chapter"] not in seen_chapters:
            seen_chapters.append(e["chapter"])
    for ch in seen_chapters:
        rows = [e for e in data["examples"] if e["chapter"] == ch]
        page = rows[0]["page"]
        link = f"[{ch}]({os.path.relpath(page, 'docs')})" if page else (ch or "Other")
        out += [f"## {ch or 'Other'}", "", f"Taught in {link}." if page else "", ""]
        out += ["| Example | What it shows | Level | Uses |", "|---|---|---|---|"]
        for e in rows:
            file_link = f"[{os.path.basename(e['file'])}]({os.path.relpath(e['file'], 'docs')})"
            uses = ", ".join(f"`{q}`" for q in e["functions"][:6]) + (" ..." if len(e["functions"]) > 6 else "")
            what = e["title"] + ("" if not e.get("set") else f" (with the other `{e['set']}` scripts)")
            out.append(f"| {file_link} | {what} | {e['level']} | {uses} |")
        out.append("")
    out += ["## By table", "",
            "Which examples use each part of the engine. A table with no example yet is listed too,",
            "so the gaps are plain to see.", "",
            "| Table | Examples |", "|---|---|"]
    for t, ids in data["byTable"].items():
        names = ", ".join(f"[{os.path.basename(by_id[i]['file'])}]({os.path.relpath(by_id[i]['file'], 'docs')})" for i in ids[:8])
        out.append(f"| `{t}` | {names + (' ...' if len(ids) > 8 else '') if ids else 'none yet: see its functions in the Lua API reference'} |")
    out += ["", "## In the editor", "",
            "`engine/api/khy_examples.json` holds, for each example: `id`, `file`, `title`, `summary`, `chapter`,",
            "`page`, `picture`, `lines`, `level`, `functions`, `tables` and `hooks`. `byFunction` maps each",
            "function (`physics.box`) to the examples that call it, so a tooltip can offer \"see it in",
            "maze.lua\"; `tablesWithoutExamples` is the list of what still needs one.", ""]
    return "\n".join(l for l in out) + "\n"


def main():
    check = "--check" in sys.argv
    data, tips = build()
    want = {OUT_JSON: json.dumps(data, indent=1, ensure_ascii=False) + "\n", OUT_MD: markdown(data, tips)}
    stale = []
    for rel, text in want.items():
        path = os.path.join(ROOT, rel)
        have = open(path, encoding="utf-8").read() if os.path.isfile(path) else None
        if have == text:
            print(f"{rel}: up to date")
            continue
        if check:
            stale.append(rel)
            continue
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"{rel}: written")
    c = data["counts"]
    print(f"examples: {c['examples']}, calling {c['functions_shown']} of {c['functions']} functions, "
          f"{c['tables_shown']} of {c['tables']} tables; without one: {', '.join(data['tablesWithoutExamples']) or 'none'}")
    if stale:
        print("out of date: " + ", ".join(stale) + " (run tools/api_index/examples_index.py)")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
