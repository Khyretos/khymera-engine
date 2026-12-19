#!/usr/bin/env python3
"""Every editor panel has one look: scroll bars on the panel's edge, dividers across it (khy/PanelEdges.h).

    python3 tools/ci/check_panel_style.py

Kees 19 Dec: "Why is the margin of the scroll bar of the project and the scene viewer so far to the left? ... Why do all
the screens not have the same styling?" The look lives in one place, gui::beginChild / gui::endChild / gui::separator in
engine/src/backends/imgui/GuiImGui.cpp, so a new panel gets it without code of its own. This check keeps it that way:

1. No code outside engine/src/backends/imgui/ calls ImGui::BeginChild, ImGui::EndChild or ImGui::Separator (a panel
   that did would draw its own edges again).
2. gui::beginChild still grows to the panel's edges (childToEdges) and gui::separator still spans the panel
   (edges::divider).
3. No panel sets its own scroll bar size, rounding or colours (StyleVar::ScrollbarSize / ScrollbarRounding,
   StyleColor::Scrollbar*) outside the backend: the theme (engine/src/backends/imgui/EditorUi.cpp) sets them for all.

Comments are ignored. Exit 1 on any.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BACKEND = os.path.join("engine", "src", "backends", "imgui")
SCAN = ["engine", "games", "demos", "editor", "tools"]
RAW = re.compile(r"\bImGui::(BeginChild|EndChild|Separator)\s*\(")
OWN_SCROLL = re.compile(r"\b(StyleVar::Scrollbar(Size|Rounding)|StyleColor::Scrollbar\w*|ImGuiStyleVar_Scrollbar\w*|ImGuiCol_Scrollbar\w*)\b")


def code_lines(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    for n, line in enumerate(text.split("\n"), 1):
        yield n, re.sub(r'"(\\.|[^"\\])*"', '""', line).split("//")[0]


def main():
    bad = []
    for top in SCAN:
        for dirpath, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [d for d in dirs if d not in ("third_party", "build", "_deps", "node_modules", ".git")]
            rel_dir = os.path.relpath(dirpath, ROOT)
            in_backend = rel_dir == BACKEND or rel_dir.startswith(BACKEND + os.sep)
            for name in files:
                if not name.endswith((".cpp", ".h", ".inc")):
                    continue
                path = os.path.join(dirpath, name)
                rel = os.path.relpath(path, ROOT)
                for n, line in code_lines(path):
                    if not in_backend and RAW.search(line):
                        bad.append("%s:%d: calls ImGui directly for a scrolled part or divider: use gui::beginChild / gui::separator" % (rel, n))
                    if OWN_SCROLL.search(line) and not in_backend:
                        bad.append("%s:%d: sets its own scroll bar look: the theme (EditorUi.cpp) sets it for every panel" % (rel, n))
    gui = os.path.join(ROOT, BACKEND, "GuiImGui.cpp")
    with open(gui, encoding="utf-8") as f:
        src = f.read()
    for sig, need in (("bool beginChild(const char* id", "childToEdges("), ("bool beginChild(Id id", "childToEdges("),
                      ("void separator() {", "edges::divider(")):
        at = src.find(sig)
        body = src[at:src.find("\n}\n", at)] if at >= 0 else ""
        if need not in body:
            bad.append("%s: %s no longer uses %s (khy/PanelEdges.h): every panel's edges come from there" % (os.path.relpath(gui, ROOT), sig, need))
    for b in bad:
        print(b)
    if bad:
        print("check_panel_style: %d problem(s)" % len(bad))
        return 1
    print("check_panel_style: every panel goes through the shared scroll bar and divider look")
    return 0


if __name__ == "__main__":
    sys.exit(main())
