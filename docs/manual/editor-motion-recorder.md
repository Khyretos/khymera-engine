# See what code does to a pose: the Motion Recorder

Some motion is not in any clip: feet placed on stairs by code, a head turning to look at something, hands reaching.
It only happens while the game runs, so a clip preview can't show it. The Motion Recorder records it so you can play
it back slowly, frame by frame. Open it with **View > Motion Recorder**, or the **Motion Recorder** button in the
[Animation Studio](editor-animation-studio.md).

![The Motion Recorder after a recording: the stretch graph, the clipping graph and the worst clipping frame shown in the scene](media/editor/motion-recorder.jpg)

## Record

1. Pick your character in the scene and press **Record**. Choose how many seconds to keep (2 to 30).
2. Play the game (Ctrl+G) and do the thing you want to look at: turn round fast, run, jump.
3. Press **Stop**. The game slows right down and your character shows the recorded moment.

## Look

- Drag the frame slider, step with the arrows, or play it again at 0.05x to 1x. Fly round it with the free camera.
- The scene shows that frame's skeleton in orange and the path of each foot in blue.
- The first graph shows how much the bones were stretched. A good pose stays near 0; legs that turn to noodles show as
  peaks. **Worst frame** jumps to the biggest, and the bone furthest out is drawn red and named.
- The second graph shows clipping: how far a limb went into the body. **Worst clipping** jumps to the deepest.
- **Done** gives the character back to the game.

More detail for developers: [EDITOR.md](../EDITOR.md) "The Motion Recorder".
