---
id: editor/handles-over-a-running-game
title: Editor handles over a running game without the game noticing
area: editor
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [editor, input, gizmos, undo]
what: Pick, drag handles and fly a free camera while gameplay never sees the editor's input.
why: Editing a running game.
how: Take input before the game sees it; see the body.
source: thread lesson file editor/phase2/lesson.md
---

## The lesson as written by its thread

**Goal.** Click to pick, drag handles and fly a free camera over a game that keeps running, with
undo, while gameplay code never sees the editor's mouse, keys or camera.

**1. Take input before the game sees it, but still feed the UI.** The engine already had event
claims (`Application::addEventClaim`): a claim that returns true stops the event for everyone,
ImGui included. So the editor's claim forwards the event to ImGui itself (so the handle library
sees the mouse) and only then returns true:

```cpp
app.addEventClaim([this](const SDL_Event& e) {
    if (!overSceneView(e) || ImGui::GetIO().WantCaptureMouse && !m_overHandle) return false;
    m_app->debugUi().processEvent(e);   // ImGuizmo reads the mouse through ImGui
    return true;                         // the game never hears it
});
```

Trap: ImGuizmo asks ImGui for the mouse (`SetNextFrameWantCaptureMouse`) while you hover a handle,
so "the UI wants the mouse" turns true exactly when the editor needs the click. Remember last
frame's "over a handle" and let that win.

**2. Draw from another camera for one frame, then put the game's back.** After the updates the
engine swaps in the override camera, draws, and swaps gameplay's camera back before the next
frame's updates. Gameplay code reads and writes its own camera as always; the UI drawn after the
swap gets the camera the frame was really drawn with, so handles line up.

**3. One undo step per drag, whatever the target is.** Every handle target is just
"a matrix and a setter". On the frame the drag starts, keep the matrix from before the drag; on
the frame it ends, push `{set(before), set(after)}`. Script-placed models, point lights, the sun
(rings turn the mood's From and Height) and physics bodies all use the same three lines.

**4. Test real mouse input with a tape, and know its trap.** `KKE_INPUT_PLAYBACK` pushes recorded
clicks and drags. ImGui's SDL backend also polls the real pointer every frame when no button is
held, so a taped hover was overwritten by Xvfb's pointer in the middle of the screen. The harness
now warps the real pointer to each taped motion.

**Verify.** `kke_tests --gtest_filter='EditorView.*:EditorProps.*'` (fly camera, picking order,
sun angles round trip, line clipping, property clamping). Then a tape: click a fence, drag its
green arrow up (centre y 0.50 to 2.35), Ctrl+Z (back to 0.50).

From the thread lesson file editor/phase2/lesson.md.
