# ImGuizmo, vendored

`ImGuizmo.cpp`, `ImGuizmo.h` and `LICENSE` are copied unchanged from
<https://github.com/CedricGuillemet/ImGuizmo> (commit
105e4fde45e4e74aae8973d98750820ef7aca7e2, 2026-10-10), MIT licence. Only the
gizmo itself: the graph editor, curve editor, sequencer and zoom slider in
the same repository are left out.

What it is for: the editor's move/rotate/scale handles in the scene view
(docs/EDITOR.md "The scene view"). It draws through ImGui's draw lists, so it needs
nothing from the renderer, and it works on any ImGui 1.9x (it checks
`IMGUI_VERSION_NUM`).

It is built as its own static library, `kke_imguizmo`, with its warnings
off (it is not our code), and is on the engine's include path as
`<ImGuizmo.h>`, marked SYSTEM. Code that uses it still keeps to the
zero-warnings rule.
