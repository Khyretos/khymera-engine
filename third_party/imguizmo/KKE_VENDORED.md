# ImGuizmo, vendored

`ImGuizmo.cpp`, `ImGuizmo.h` and `LICENSE` are copied unchanged from
<https://github.com/CedricGuillemet/ImGuizmo> (commit
5b473bc30438dc128520b90b688745bca85c4a91, 2026-11-24; the sources now sit in the repository's `src/`), MIT licence. Only the
gizmo itself: the graph editor, curve editor, sequencer and zoom slider in
the same repository are left out.

What it is for: the editor's move/rotate/scale handles in the scene view
(docs/EDITOR.md "The scene view"). It draws through ImGui's draw lists, so it needs
nothing from the renderer, and it works on any ImGui 1.9x (it checks
`IMGUI_VERSION_NUM`). Checked with Dear ImGui 1.93.0 (2026-11-12): it
compiles unchanged, also with `IMGUI_DISABLE_OBSOLETE_FUNCTIONS`. ImGui 1.93
changed where lines and circles land by half a pixel; the gizmo's drawing
predates that, so the editor draws it inside
`PushDrawFlag(ImDrawFlags_StrokeLegacy)` (EditorViewport.cpp), which is
ImGui's own switch for drawing code written before 1.93.

It is built as its own static library, `kke_imguizmo`, with its warnings
off (it is not our code), and is on the engine's include path as
`<ImGuizmo.h>`, marked SYSTEM. Code that uses it still keeps to the
zero-warnings rule.
