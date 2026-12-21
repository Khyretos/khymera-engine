# ImGuizmo, vendored

`ImGuizmo.h` and `LICENSE` are copied unchanged, and `ImGuizmo.cpp` with two changes (below), from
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

It is built as its own static library, `khy_imguizmo`, with its warnings
off (it is not our code), and is on the engine's include path as
`<ImGuizmo.h>`, marked SYSTEM. Code that uses it still keeps to the
zero-warnings rule.

The changes. First (20 Dec 2026, G927 check on f6cf67b52): `GetRotateType` meets each ring's plane with the mouse ray, which
misses a ring seen edge-on (drawn as a straight line), so a click on it went to the scene behind. After that test, a ring
within about 12 degrees of edge-on is hit when the mouse is within 8 pixels of the ring as drawn. The block is marked
"Khymera (KHY_VENDORED.md)"; keep it when ImGuizmo is updated, unless the new version hits edge-on rings itself.

Second (20 Dec 2026, cdd03b682 check): a ring grabbed that way did not turn, because `HandleRotation` measures the angle
where the ray meets the ring's plane, and edge-on that point does not move. A ring grabbed within the same 12 degrees
now turns by the mouse's travel along its line on screen, divided by the ring's radius on screen (`mRotationEdgeOn`, also
marked "Khymera (KHY_VENDORED.md)").

Third (21 Dec 2026, G985 on 20392d736): at the click `HandleRotation` measured the angle of the click's direction against
itself with `ComputeAngleOnPlan`, which takes acosf of their dot product; a dot a few float steps under 1 gives up to about
0.035 degrees, not 0. Snapped turns count from that angle, so a 90 degree turn with 15 degree snapping saved yaw 89.9657.
The origin is now 0 at the click (marked "Khymera (KHY_VENDORED.md)").
