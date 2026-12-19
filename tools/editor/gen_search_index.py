#!/usr/bin/env python3
"""Writes engine/src/modules/EditorSearchIndex.inc: every named control and section of every editor panel, for the
editor's Search Everything (task 158-40i, docs/EDITOR.md "Search everything").

    python3 tools/editor/gen_search_index.py           # rewrite the file
    python3 tools/editor/gen_search_index.py --check   # fail when it is out of date (CI)

It reads engine/src/modules/Editor*Ui.cpp for the names the panels give their parts, with the tooltip next to them:
ui::section / ui::Section titles, ui::explain, ui::fieldLabel, ui::prop, ui::heading, ui::tile, ui::button and ui::toggle
labels, and the Editor settings rows. Each name gets the command that opens its panel (view.timeline for
EditorTimelineUi.cpp; the table below for the rest), so picking a search result opens the panel and ui::reveal
outlines the control. Only string literals are read: a name built at run time is found by the live part of the search
(the controls the panels drew this session). A panel whose rows come from an engine description (G696: the Zones panel
draws parts::zoneKind(), the Wires panel parts::wireKind(), a prefab's parts parts::prefabPartKind()) gets the described labels and tips from engine/src/EngineKinds.cpp (DESCRIBED below).

The idea is IntelliJ's "Search Everywhere" and VS Code's settings search: one box that finds actions, settings and
the place they live (https://www.jetbrains.com/help/idea/searching-everywhere.html,
https://code.visualstudio.com/docs/getstarted/settings). Standard library only.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "engine" / "src" / "modules"
OUT = SRC / "EditorSearchIndex.inc"

# File stem (EditorXUi.cpp -> X) to the command that opens its panel, where the name alone doesn't say.
COMMAND = {
    "Anim": "view.animation", "Asset": "view.assets", "Clip": "view.clips", "Code": "view.code", "Graph": "view.graph",
    "Lights": "view.lighting", "Look": "view.lighting", "Weather": "view.lighting", "Machine": "view.machine",
    "Ragdoll": "view.ragdolls", "WeaponStyle": "view.weaponstyles", "Sound": "view.sound", "Voxel": "view.voxels", "TwoD": "view.twod",
    "WorldBlueprint": "view.worldBlueprint", "CityPlans": "view.cityPlans", "PathTrace": "view.pathTrace",
    "Export": "file.export", "Projects": "view.projects", "Lod": "view.lod", "Events": "view.events",
    "Process": "view.process", "Things": "view.things", "Docs": "view.docs",
}
# Calls whose arguments name a part: (call, index of the name argument, index of its tooltip or -1).
CALLS = [
    (r"ui::section", 1, 3), (r"ui::Section\s+\w+", 1, 3), (r"ui::explain", 0, 1), (r"ui::fieldLabel", 0, -1),
    (r"ui::prop", 0, 1), (r"ui::heading", 1, -1), (r"ui::tile", 1, 2), (r"ui::button", 1, 2), (r"ui::toggle", 1, 3),
]
# Panels drawing their rows from a kind described in engine/src/EngineKinds.cpp: panel stem -> the kind's function.
# Each described("name", "Label", type, default, "tip", ...) in that function is a row of the panel.
DESCRIBED = {"Zones": "zoneKind", "Wires": "wireKind", "Prefab": "prefabPartKind"}
KINDS = ROOT / "engine" / "src" / "EngineKinds.cpp"
SETTINGS_ROW = (r"\brow", 0, 1)  # EditorShellUi.cpp's Editor settings rows
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')


def args_at(text, start):
    """The top-level arguments of the call whose '(' is at text[start], as source strings."""
    depth, i, cur, out, in_str = 0, start, [], [], None
    while i < len(text):
        c = text[i]
        if in_str:
            cur.append(c)
            if c == "\\":
                cur.append(text[i + 1])
                i += 1
            elif c == in_str:
                in_str = None
        elif c in "\"'":
            in_str = c
            cur.append(c)
        elif c in "([{":
            depth += 1
            if depth > 1:
                cur.append(c)
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                out.append("".join(cur).strip())
                return out
            cur.append(c)
        elif c == "," and depth == 1:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        i += 1
    return out


def literal(arg):
    """An argument made only of string literals ("a" "b"), joined; else None."""
    if not arg or not re.fullmatch(r'(\s*"(?:[^"\\]|\\.)*"\s*)+', arg):
        return None
    return "".join(m.group(1) for m in LITERAL.finditer(arg)).encode().decode("unicode_escape", errors="ignore")


def command_for(stem, commands):
    if stem in COMMAND:
        return COMMAND[stem]
    guess = "view." + stem[0].lower() + stem[1:]
    return guess if guess in commands else ""


def described_rows(function):
    """(label, tip) of every described(...) field in EngineKinds.cpp's `function`, in order."""
    text = KINDS.read_text(encoding="utf-8")
    m = re.search(r"const KindDesc& " + re.escape(function) + r"\(\) \{", text)
    if not m:
        return []
    end = text.find("\n}\n", m.end())
    body = text[m.end():end if end >= 0 else len(text)]
    out = []
    for c in re.finditer(r"\bdescribed\s*\(", body):
        a = args_at(body, c.end() - 1)
        label = literal(a[1]) if len(a) > 1 else None
        if label:
            out.append((label, literal(a[4]) if len(a) > 4 else ""))
    return out


def entries():
    shell = (SRC / "EditorShellUi.cpp").read_text(encoding="utf-8")
    commands = set(re.findall(r'add\("([\w.]+)"', shell))
    seen, rows = set(), []
    for path in sorted(SRC.glob("Editor*Ui.cpp")):
        stem = path.name[len("Editor"):-len("Ui.cpp")]
        text = path.read_text(encoding="utf-8")
        calls = [SETTINGS_ROW] if stem == "Shell" else CALLS
        cmd = "view.settings" if stem == "Shell" else command_for(stem, commands)
        for call, ni, ti in calls:
            for m in re.finditer(call + r"\s*\(", text):
                a = args_at(text, m.end() - 1)
                if ni >= len(a):
                    continue
                name = literal(a[ni])
                if not name:
                    continue
                name = name.split("##")[0].strip()
                if len(name) < 2 or not re.search(r"[A-Za-z]", name):
                    continue
                tip = literal(a[ti]) if 0 <= ti < len(a) else ""
                key = (name.lower(), cmd)
                if key in seen:
                    continue
                seen.add(key)
                panel = stem if stem != "Shell" else "Settings"
                rows.append((name, (tip or "")[:200], panel, cmd))
        for name, tip in described_rows(DESCRIBED[stem]) if stem in DESCRIBED else []:
            key = (name.lower(), cmd)
            if key not in seen:
                seen.add(key)
                rows.append((name, (tip or "")[:200], stem, cmd))
    rows.sort(key=lambda r: (r[2], r[0].lower()))
    return rows


def cpp(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", " ") + '"'


def render(rows):
    lines = ["// Generated by tools/editor/gen_search_index.py from engine/src/modules/Editor*Ui.cpp: do not edit.",
             "// Every named control and section of the editor's panels: { name, tooltip, panel, command that opens it }.",
             f"// {len(rows)} entries."]
    lines += [f"{{ {cpp(n)}, {cpp(t)}, {cpp(p)}, {cpp(c)} }}," for n, t, p, c in rows]
    return "\n".join(lines) + "\n"


def main(argv):
    text = render(entries())
    if "--check" in argv:
        if not OUT.is_file() or OUT.read_text(encoding="utf-8") != text:
            print(f"{OUT.relative_to(ROOT)} is out of date: run python3 tools/editor/gen_search_index.py", file=sys.stderr)
            return 1
        print("search index: up to date")
        return 0
    OUT.write_text(text, encoding="utf-8")
    print(f"search index: {text.count(chr(10)) - 3} entries in {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
