# Look at, fix and pose animations: the Animation Studio

The Animation Studio is where you watch animations safely, on a copy of your character, before the game uses them.
Nothing you do here changes the game's own character. Open it with **View > Animation Studio** (it lives in the
Animation view, the person icon on the left bar).

![The Studio playing a clip on a copy: the bones drawn in lilac, the clipping graph and the fixes strip under it](media/editor/studio-play-fixes.jpg)

## Put a character on the stage

1. Pick your character in the box at the top left, or open a file in the **Library** and press **Stage**.
2. A copy stands beside the game's character. **Isolate** hides everything else, **Frame** flies the camera to it,
   **Clear** takes it away again.

## Play any clip

- Click a clip in the list. **Used by the game** lists the clips your scripts name, with the file and line, and plays
  them at the speed the script asks for.
- A clip from a file made for another skeleton is fitted to your character for you (retargeting). The panel says how
  many bones matched, so you can see when it only half works.
- Play, pause, step one frame, loop, change the speed, or drag the frame slider.

## See where it goes wrong

- **Clipping** checks every frame for an arm or leg going into the body. The graph shows how deep, in centimetres.
  **Worst frame** jumps to the worst one, and the parts that meet are named and drawn red.
- **Body parts** shows the capsules the check uses.

## Fix a bone

Your fixes play here exactly as the game plays them.

- **Bones** draws every bone as a lilac line, with a square in the middle and a ring at the tip. Point at one to see
  its name. Click the square to turn that bone, or the ring to aim it: the **Clip Viewer** opens on the same frame with
  that bone picked, and you fix it there over a few frames.
- The **fixes strip** under the graph has a row for each bone you fixed. Each fix is a bar, with the faded ends where
  it eases in and out, and the orange line is where you are. Click a bar to open that fix in the Clip Viewer, or click
  anywhere else on the strip to jump there.

![Point at a bone: its name and what a click does](media/editor/studio-bone-click.jpg)

![A click on a fix opens the Clip Viewer on that frame, with the bone picked and its fix in the inspector](media/editor/studio-to-clip-viewer.jpg)

Fixes are saved by clip name in `scripts/editor_animation.json`, so the game uses them too.

## Pose a character on a thing (bone posing)

Use this to sit a rider on a bike, a person on a chair, or hands on a box.

1. Pick the vehicle, chair or box in the scene.
2. Open **Pose on a thing** and press **Use the picked thing**. The copy sits on it.
3. **Sitting clip** picks the clip it sits in, from the character's own clips. Default uses `Driving_Loop`, else
   `Sitting_Idle_Loop`. The choice is kept on the thing's seat.
4. Green dots are where the hips, hands and feet go. Click one and move it with the gizmo; the body follows.
5. Every bone shows as a line. Click a bone's square and turn it with the rings, or drag its tip ring to point it
   somewhere. This works the same for any bone: a spine, a head, a hand, a finger, a tail.
6. **Ctrl+Z** undoes a drag. **Save interactions** (Ctrl+S) keeps the pose for every copy of that thing and for the
   game's rider.

If the game's own HUD covers the body, press **Hide the game's UI** in that section.

![Bone posing: the copy seated on a stool, its head aimed with the tip ring](media/editor/studio-bone-posing.jpg)

## Watch what the game's code does: the Motion Recorder

A clip only shows what was animated. Feet placed by code, looking at things and reaching only happen while the game
runs. The [Motion Recorder](editor-motion-recorder.md) records that so you can step through it.

More detail for developers: [EDITOR.md](../EDITOR.md) "The Animation Studio (G157)".
