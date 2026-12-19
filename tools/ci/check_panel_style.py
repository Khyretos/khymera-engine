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

4. Every border is one pixel (Kees 19 Dec 16:09 NL: "the borders of all of the windows that are in the editor to be 1
   pixel wide"): a pushed *BorderSize is a literal 0 or 1, the theme makes every border 1 after ScaleAllSizes
   (bordersOnePixel) and a panel's outline is 1 (panelEdgeWidth).
5. The Scene view's toolbar strip wears the panels' grey, not black (Kees 19 Dec 16:09 NL: "black on black"): it pushes
   the theme's WindowBg as its WindowBg and ChildBg.
6. Every tree shows its guide lines (Kees 19 Dec 16:09 NL: "everything that is a tree view ... should have the indicator
   lines"): ImGui's tree nodes keep DrawLinesToNodes from the theme (no DrawLinesNone anywhere), and a list drawn as a
   tree by hand (a row stepped in by float(depth) * ...) in engine/src/modules calls ui::treeGuide, or draws its lines
   in ui::treeLineColour, in the same function (a line marked "not a tree list" is let through).

Comments are ignored. Exit 1 on any.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BACKEND = os.path.join("engine", "src", "backends", "imgui")
SCAN = ["engine", "games", "demos", "editor", "tools"]
RAW = re.compile(r"\bImGui::(BeginChild|EndChild|Separator)\s*\(")
BORDER_PUSH = re.compile(r"(StyleVar::|ImGuiStyleVar_)\w*BorderSize\s*,\s*([^)]*)\)")
ONE_OR_NONE = re.compile(r"^(0|1)(\.0*)?f?$")
DEPTH_STEP = re.compile(r"(float\([^;]*\bdepth\b[^;]*\)\s*\*|\*\s*float\([^;]*\bdepth\b)")
TREE_LINES = re.compile(r"([tT]reeGuide\(|treeLineColour\()")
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
                lines = list(code_lines(path))
                raw_lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
                in_modules = rel_dir == os.path.join("engine", "src", "modules")
                for n, line in lines:
                    push = BORDER_PUSH.search(line)
                    if push and not ONE_OR_NONE.match(push.group(2).strip()) and not rel.endswith("GuiFlagChecks.inc"):
                        bad.append("%s:%d: a border of %s px: every border is 0 or 1 (Kees 19 Dec)" % (rel, n, push.group(2).strip()))
                    if "DrawLinesNone" in line and not rel.endswith("GuiFlagChecks.inc") and not rel.endswith("Gui.h"):
                        bad.append("%s:%d: a tree without its guide lines (DrawLinesNone): every tree shows them" % (rel, n))
                    if in_modules and DEPTH_STEP.search(line) and "not a tree list" not in raw_lines[n - 1]:
                        window = "\n".join(l for _, l in lines[max(0, n - 60):n + 700])
                        if not TREE_LINES.search(window):
                            bad.append("%s:%d: rows stepped in by depth with no guide lines: call ui::treeGuide (khy/EditorUi.h)" % (rel, n))
                for n, line in lines:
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
    theme_path = os.path.join(ROOT, BACKEND, "EditorUi.cpp")
    with open(theme_path, encoding="utf-8") as f:
        theme = f.read()
    rel_theme = os.path.relpath(theme_path, ROOT)
    scale = theme.find("s.ScaleAllSizes(")
    if scale < 0 or theme.find("bordersOnePixel(s);", scale) < 0 or theme.find("bordersOnePixel(s);", scale) > theme.find("\n}\n", scale):
        bad.append("%s: applyTheme must call bordersOnePixel(s) after ScaleAllSizes (2 px borders at twice the size)" % rel_theme)
    if not re.search(r"float panelEdgeWidth\(bool\)\s*\{\s*return 1(\.0)?f?;\s*\}", theme):
        bad.append("%s: panelEdgeWidth must return 1: a panel's outline is one pixel" % rel_theme)
    if "s.TreeLinesFlags = ImGuiTreeNodeFlags_DrawLinesToNodes;" not in theme:
        bad.append("%s: the theme must give every tree node its guide lines (TreeLinesFlags DrawLinesToNodes)" % rel_theme)
    shell_path = os.path.join(ROOT, "engine", "src", "modules", "EditorShellUi.cpp")
    with open(shell_path, encoding="utf-8") as f:
        shell = f.read()
    if not re.search(r"stripFill = [^;]*gui::colorU32\(gui::StyleColor::WindowBg\)", shell) or "pushStyleColor(gui::StyleColor::ChildBg, stripFill)" not in shell:
        bad.append("%s: the Scene view's toolbar strip must fill with the panels' WindowBg (WindowBg and ChildBg), not black" % os.path.relpath(shell_path, ROOT))
    for b in bad:
        print(b)
    if bad:
        print("check_panel_style: %d problem(s)" % len(bad))
        return 1
    print("check_panel_style: every panel goes through the shared scroll bar, divider, border, strip and tree-line look")
    return 0


if __name__ == "__main__":
    sys.exit(main())
