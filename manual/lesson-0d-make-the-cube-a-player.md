# Lesson 0d: make the cube a player

**Needs build b43 or newer** (the build where a script may push the cube you added). **[proven]** on a step means: on 2026-11-25 a test that points, clicks and types inside the editor (not with a physical mouse) did it in the build 43 editor on a new Blank project with the same floor and cube, and its pictures were looked at; the typed lines were read back from `cube.lua` and matched. The script itself is checked without the editor: a test script <!-- tools/lessons/check_cube_player.py --> builds the file the way this page tells you to, runs it with recorded key presses, and reads where the cube is (the numbers are under "Check it").

You start where [Lesson 0b](lesson-0b-shapes-and-physics.md) ended: a floor and a cube with a **Rigid body** (**Type** **Dynamic**) at height 3. You make that cube a player: first without code (build 48), then the same with a script: the arrow keys push it around, **Space** makes it jump, and the camera follows it. Time: about 20 minutes. You type one short script.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Script** | A text file of instructions the game follows while it runs. |
| **Copy** | One cube standing in the scene. The script is written once and runs for every cube made from the same file. |
| **Body** | The physics world's name for the cube it looks after. |
| **Speed** | Called *velocity* in code: how fast and which way a body moves, in metres a second. |
| **x, y, z** | The three ways: **x** across, **y** up, **z** towards you (minus is away). |

## Without code (build 48 and newer)

Two components do it: **Player control** walks the cube and makes it jump, **Follow camera** follows it. **[proven]** on the three steps below: on 2026-11-25 a mouse-driven run did them in build 45 on a new Blank project and its play pictures were looked at (the numbers in the boxes were read from the saved file: Speed 4.0, Jump 5.0, Distance 5.0, Height 3.0).

1. Click **Cube** in the Scene list. In the Inspector click **Add component** and choose **Player control**. It has two numbers: **Speed** (how fast it walks, 4.0 metres a second to start) and **Jump** (how hard it jumps, 5.0: about one metre high). <!-- source: EditorAddUi.cpp "Player control" -->
2. Click **Add component** again and choose **Follow camera**. **Distance** (5.0 metres behind) and **Height** (3.0 metres above). <!-- source: EditorAddUi.cpp "Follow camera" -->
3. Save with **Ctrl+S**, then press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The cube falls to the floor. The **arrow keys or W A S D** walk it (**Up** or **W** away, **Down** or **S** towards you), **Space** jumps, and the camera follows. **F2** brings the editor back and the cube returns to its place.

In the mouse run **D** held for three quarters of a second moved the cube 3.05, **W** 2.08 away, **Space** took it about 1 metre up. A second run in build 50 pressed the arrow keys too (**[proven]**): **Left** held half a second moved the cube 2.08 left, **Down** 2.08 back towards you (**W A S D** and **Space** moved it the same as before).

What the check run found (a test <!-- tools/lessons/check_nocode_player.py -->, build 48, a new Blank project, no editor, keys played back from a recording): the cube fell and rested at height 0.50; **D** for one second moved it 3.90 across; **S** for three quarters of a second 2.92 towards you; **Space** took it up to 1.71 and it landed again; the camera stayed 5.00 behind and 2.5 above the cube's middle; the **Right** arrow held three quarters of a second moved it 2.96 across (and off the edge of the floor, which is why it ends below it).

![Without code: the cube in the air after Space](lessons-media/lesson0d-nocode-jump.jpg)
*Without code, in the editor's Play: the cube in the air after **Space**, apart from its shadow*

![Without code, build 50: after the Left arrow the floor has moved to the right under the following camera](lessons-media/lesson0d-nocode-arrow.jpg)
*Build 50, after the **Left** arrow: the camera followed the cube to the left*

## The same thing in code

A script does the same, and you can change every line of it. **First take both components off** (the bin button at the right of **Player control** and of **Follow camera**), or both would push the cube.

### Give the cube a script

1. **[proven]** Open your project from Lesson 0b. Click **Cube** in the Scene list.
2. **[proven]** In the Inspector click **Add component** and choose **Script**. <!-- source: EditorAddUi.cpp: it writes scripts/<prefab>.lua and opens it --> The editor makes the file `scripts/cube.lua` and opens it in the Code view. It already holds an empty frame: a few comment lines and `prefab.behaviour("cube", { ... })` with `start`, `update` and `entered`.

![Add component > Script](lessons-media/lesson0d-component-menu.jpg)
*Add component > Script*

![The file the editor made: cube.lua with its empty frame](lessons-media/lesson0d-script-opened.jpg)
*The file the editor made: cube.lua with its empty frame*

3. **[proven]** Name the keys. Click at the **end of the second line** (the line that starts `-- copy is`), press **Enter** and type:

```lua
input.define("go.left", "Go left", "Left")
input.define("go.right", "Go right", "Right")
input.define("go.away", "Go away", "Up")
input.define("go.near", "Come near", "Down")
```

4. **[proven]** Say what happens every moment. Click at the **end of the line** that starts `update = function(copy, dt)`, press **Enter** and type (the `end,` under it stays where it is):

```lua
        local body = prefab.body(copy)
        local here = physics.position(body)
        local speed = physics.velocity(body)
        local x, z = 0, 0
        if input.held("go.left") then x = x - 4 end
        if input.held("go.right") then x = x + 4 end
        if input.held("go.away") then z = z - 4 end
        if input.held("go.near") then z = z + 4 end
        local under = physics.raycast(here - Vec(0, 0.52, 0), Vec(0, -1, 0), 0.1)
        local up = speed.y
        if under and input.pressed("jump") then up = 5 end
        physics.setVelocity(body, Vec(x, up, z))
        camera.hold(here + Vec(0, 6, 9), here, { blend = 0 })
```

Before build 44, do not select all the text and replace it: that hid the code page (gap G49, seen on builds 40 to 42; solved in 44).
![cube.lua with the lines typed in](lessons-media/lesson0d-typed.jpg)
*cube.lua with the lines typed in*


5. **[proven]** Save with **Ctrl+S**, then press **Play** (**F5**). The cube falls to the floor. The **arrow keys** push it around; **Space** makes it jump. **F2** brings the editor back. (The test pressed **Right**, **Up** and **Space**: across 3.05, away 2.08, jump from 0.50 to 1.70 and back. **Left** and **Down** were not pressed.)
![Playing: the cube on the floor](lessons-media/lesson0d-play.jpg)
*Playing: the cube on the floor*

![After holding Right: the camera followed the cube](lessons-media/lesson0d-play-right.jpg)
*After holding Right: the camera followed the cube*

![Space: the cube in the air, apart from its shadow](lessons-media/lesson0d-play-jump.jpg)
*Space: the cube in the air, apart from its shadow*


## Line by line

| Line | In plain words |
|---|---|
| `input.define("go.left", "Go left", "Left")` | "There is an action called *go.left*, on the **Left** arrow key." Players can change the key in the settings. The next three lines do the other arrows. |
| `prefab.behaviour("cube", { ... })` | "This is what every **cube** does." The editor wrote this frame for you. |
| `update = function(copy, dt)` | Runs again and again while the game plays. `copy` is this cube; `dt` is the time since the last turn (not needed here). |
| `local body = prefab.body(copy)` | The physics body of this cube: what you can push. |
| `local here = physics.position(body)` | Where the cube's middle is now. |
| `local speed = physics.velocity(body)` | How fast it moves now. |
| `local x, z = 0, 0` | Start with: not pushed anywhere. |
| the four `if input.held(...)` lines | While an arrow is held down, ask for 4 metres a second that way. Left and right change `x`; up and down change `z`. |
| `local under = physics.raycast(...)` | Shoot a very short line straight down from just below the cube. If it hits something, the cube stands on it. |
| `local up = speed.y` | Keep the up-and-down speed the cube already has: that is what gravity is doing. |
| `if under and input.pressed("jump") then up = 5 end` | Only when the cube stands on something and **Space** was pressed this moment: go up at 5 metres a second. *jump* needs no `input.define` line here: a new 3D project already has it, on **Space** (and the A button on a pad). |
| `physics.setVelocity(body, Vec(x, up, z))` | Push: give the body the new speed. Walls still stop it, because the physics does the moving. |
| `camera.hold(here + Vec(0, 6, 9), here, { blend = 0 })` | Keep the camera 6 metres up and 9 metres back from the cube, looking at it. `blend = 0` means: be there at once, not gliding over. |

## Make a mistake on purpose, and fix it

The most common mistake is to throw away the up-and-down speed.

1. **[proven]** Change the line `local up = speed.y` into:

```lua
        local up = 0
```

2. **[proven]** Save and press **Play**. The cube **floats**: it only sinks very slowly (in the check run from 3.50 to 3.26 in a second and a half), because every turn you tell it "your up-and-down speed is zero", which throws away what gravity added. **Space** does nothing either: the cube is not standing on anything.


![With the mistake, in the editor's Play: the cube floats above its shadow](lessons-media/lesson0d-play-mistake.jpg)
*With the mistake, in the editor's Play: the cube floats above its shadow*

3. **[proven]** Put `local up = speed.y` back, save, press **Play**: it falls and jumps again.

The lesson: when you set a body's speed, **keep the part you do not mean to change**.

## The camera

The last line of the script follows the cube. Change `Vec(0, 6, 9)` to look from somewhere else: `Vec(0, 12, 0.1)` looks almost straight down.

Without code, the **Follow camera** component does this (above).

## Check it

What the check run found (a test <!-- tools/lessons/check_cube_player.py -->, game frames at 60 a second, no editor, no picture of the keys):

| What was pressed | What the cube did |
|---|---|
| nothing at first | fell from height 3.50 (its middle, put at height 3) and rested at 0.50 |
| **Right** held for 60 turns (one second) | moved across from 0.00 to 3.83, then stopped when the key was let go |
| **Space**, and **Space** again while in the air | went up from 0.50 to 1.71 and landed at 0.49; the second press did nothing |
| **Right** with a second cube in the way | stopped at 2.03, against the other cube |


![After holding Right: the cube has moved and the camera followed](lessons-media/lesson0d-move-after-right.jpg)
*After holding Right: the cube has moved and the camera followed*

![Space: the cube in the air, its shadow below](lessons-media/lesson0d-move-jump.jpg)
*Space: the cube in the air, its shadow below*

![A second cube in the way: the player stops against it](lessons-media/lesson0d-wall-after-right.jpg)
*A second cube in the way: the player stops against it*

These runs used a scene made by the check (the floor and the cube placed by two script lines, from files like the ones **+ Add** writes, not by clicking); the keys were played back from a recording.

## What you have

A cube you steer with the arrows, that jumps only from the ground, followed by the camera: your first player. Next: [Lesson 0e](lesson-0e-goal-and-score.md) adds coins, a score and a goal.
