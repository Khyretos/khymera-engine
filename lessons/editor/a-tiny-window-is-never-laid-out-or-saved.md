---
id: editor/a-tiny-window-is-never-laid-out-or-saved
title: "A window squeezed for a moment is never laid out for, measured or saved"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G927]
tags: [editor, layout, docking, prefs, logs]
what: "After a ring drag and typing into Rotation, every panel vanished; the live problems said \"at 32 x 36 the default layout leaves a panel too small to read\" in a 1920 x 1080 window. F2 did not help, and the next start opened with no Inspector or Assistant to be seen."
why: "Shadow-desktop G927 run on c53eef97d, 20 Dec (SEEN); its layout.ini and prefs.json kept."
how: "The panels' dock space was 32 x 36 for a moment (the window squeezed). fitPanelsToWindow fitted it: too narrow for two sides, the default layout was laid afresh with the Inspector and Assistant as tabs behind the scene tree, the shares came out of 12 px panels (0.375) and both files were saved. Back at full size the tabbed layout was taken as the person's own. Now a room under kLayoutMinWidthFonts x kLayoutMinHeightFonts (editor::tooSmallToLayOut) is not fitted or measured and DebugUi::holdLayoutSave keeps ImGui from writing the layout file until it is back; the first fit of a run lays out afresh when a wide window has the Inspector tabbed behind the scene tree or the scene view squeezed under a tenth. A project opened from the launcher now keeps the last run's log as logs/editor-run-previous.log (the restart had replaced the broken run's log), and the launcher's log names the new one."
purpose: "No moment of a strange window size can take the panels away, and the evidence of one is kept."
proof: [engine/src/modules/EditorModule.cpp, engine/src/EditorShell.cpp, engine/src/backends/imgui/DebugUi.cpp, engine/src/ProjectList.cpp, tests/test_editor_shell.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

EditorShell.ADockSpaceTooSmallIsNotLaidOut passes. Start the editor on the broken layout folder from the G927 run (G927-c53eef97d-broken-layout.tar.xz): the log says the saved layout has the inspector as a tab behind the scene tree, and the panels are back where they start (Inspector and Assistant on the right). Shrink the window to its smallest and back: the log says "not laid out or saved until the window is back", then "fitted afresh"; the panels come back as they were; layout.ini is not rewritten while small. Open a project twice from the launcher: logs/editor-run-previous.log holds the first run. Not run here.

## The lesson

A layout fitted to whatever size the window reports will one day be fitted to a nonsense size: refuse sizes nobody can work in, and never save what was made for one.
