---
id: editor/every-control-has-a-tooltip
title: Tooltips everywhere - ImGui's item hooks list every control drawn without one
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, tooltips, imgui, audit, ci, test engine hooks, item hooks, work light, dark level]
what: Nothing checked that every editor control had a tooltip; a grep for SetTooltip cannot tell which widget a tip belongs to, and new panels kept adding bare sliders, fields and tabs.
why: "Kees (editor vision, 158-11): an audit tool lists every control without a tooltip; zero left. Runs in CI like the warnings check."
how: "IMGUI_ENABLE_TEST_ENGINE turns on ImGui's item hooks (one branch per item while off). kke/TooltipAudit.h implements ImGuiTestEngineHook_ItemInfo inside the imgui library: every button, box, slider, field, tab, tree row and menu entry drawn is recorded by id; ui::tip, ui::explain, ui::itemTip and ui::hasTip mark the item they follow whether hovered or not. KKE_EDITOR_TIP_AUDIT=file walks every view (palette commands, 12 frames each) and writes the unmarked ones; tools/editor/tip_audit.sh runs it per program and pick and fails on any gap (CI step). Dock tabs, open combo entries and table headers are skipped."
purpose: Keep every editor control self-explaining as panels grow, without reading every file.
settings:
  - name: frames per view
    default: 12
    range: kFramesPerView
    does: how long the audit shows each view before the next (EditorModule::tipAuditStep)
  - name: KKE_TIP_PICKS
    default: "torch;light;sound"
    range: "names separated by ;"
    does: what tip_audit.sh picks in turn so the inspector's sections are drawn too
  - name: work light range
    default: "max(60 m, 2.5 x camera focus)"
    range: "EditorViewport.cpp"
    does: how far the editor's work light reaches (a whole level seen from above stays lit)
proof: [showcase/editor/task158-11/]
---

## What happened

Tooltips are a rule for the editor (`ui::tip` asserts its text), but plain
ImGui calls slipped past it: the Lighting panel's sliders, the sky's radio
buttons, the Animation panel's tabs, search fields, the Lua console. Nothing
counted them, so nobody knew how many there were (27 in the dungeon demo).

While making the proof pictures for 158-7 and 158-8 a second gap showed: the
dungeon is dark by design, and the editor had no light of its own, so a wall
or a generated level could not be seen in the editor's view.

## The fix

`engine/src/imgui_hooks/TooltipAudit.cpp` (built into the imgui library,
which calls the hooks) and `kke/TooltipAudit.h`. `ui::tip`/`ui::explain`
mark; new `ui::itemTip` (for `ImGui::SetItemTooltip`) and `ui::hasTip` (for
tooltips drawn by hand while hovered). `EditorModule::tipAuditStep` walks
the views. `tools/editor/tip_audit.sh` and a CI step. Every gap found got a
tooltip (Lighting rows show their row's explanation on the slider too:
`look_rows::rowTip`).

The work light: `EditorModule::updateWorkLight`, one of the many lights (no
shadows) at the camera each frame while on; toolbar light-bulb button,
palette Toggle Work Light, `KKE_EDITOR_WORKLIGHT=1`. The dungeon's look
switches turn it on.

## How to check it

`VK_ICD_FILENAMES=... tools/editor/tip_audit.sh build/bin /tmp/tips dungeon_demo kke_editor`
prints "0 control(s) without a tooltip". Take away a `ui::tip` line, run it
again: that control is listed with its panel. Work light: open the dungeon
demo with the editor, click the light-bulb in the scene toolbar: the floor,
walls and the player show around the camera.

## Lesson

Count what the UI really draws (the library's own item hooks) rather than
grepping source: the hook knows each widget's id, and marking the id right
after the widget, hovered or not, tells a tooltip apart from a widget that
has none. An editor needs its own light for dark levels; a lamp at the
camera costs one clustered light and leaves the game's lighting untouched.
