# Lesson 1: build the 3D base game from nothing (coding)

**[proven]** on a step means: on 2026-11-25 a test that points, clicks and types inside the editor (not with a physical mouse) did it in the build 41 editor (and again in build 42), and its pictures were looked at. It typed every code block line by line; each block was read back from `main.lua` and matched exactly. **[theory]** means not done that way.

You will start with an empty project and end with a small 3D world you walk around in: a floor, five steps up, and a mannequin
you steer with the keyboard. You type a little code. Every line is explained in plain words, and one line is broken on purpose
so you learn to read an error and fix it. No terminal. Time: about 30 minutes.

> [!TIP]
> Type the code exactly as shown, spaces and all. If something goes wrong, the **Problems** tab at the bottom tells you which line
> and why (step 13 shows how to read it).

> [!NOTE]
> You can also make a floor, a cube and a ball **without any code**, with the editor's **+** (Add) button on the Scene tree: see [Lesson 0b: a cube, a ball and physics](lesson-0b-shapes-and-physics.md). This lesson makes them with a few lines of code, which is how you build a whole level with a loop.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Project** | A folder with your game in it. |
| **Script** | A text file of instructions the game follows. Ours end in `.lua`. |
| **Box** | The one 3D shape we use. Squash it flat and it is a floor, stack boxes and they are steps. |
| **Vec** | Three numbers together: left-right, up-down, forward-back. `Vec(0, 1, 0)` is "one metre up". |
| **Tick** | One small step of the game's clock. Code in a Tick runs again and again, 60 times a second. |

## Steps

1. **[proven]** **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. **[proven]** In the box that opens, click the **Name** field and type `my_first_3d`.
3. **[proven]** Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. **[proven]** Click **Make and open**. The editor opens on your empty project, with the game view in the middle. The Scene list on the left shows your project's name and, under it, a **Camera** (a **Sun** appears under **Lights** once there is something to light).
5. **[proven]** **Open the script.** Click the `</>` icon at the left edge (the Code view). **main.lua** opens in the middle; the **Files** list on the left shows it inside the `scripts` folder. It holds a few comment lines and a `hook.Add("Init"...)` that prints a hello. (If the middle says **No file open**, click the arrow beside `scripts` and double-click **main.lua**.)

   ![The Code view with main.lua open](lessons-media/lesson1-b41-code-view.jpg)
   *The Code view: main.lua is open.*

## Build the world

> [!NOTE]
> From build 44 you may select everything in the Code view (**Ctrl+A**) and delete or retype it; **Ctrl+Z** brings it back (checked with the mouse on 2026-11-25). In builds before 44 that hid the code page and the side panels (gap G49, seen on builds 40 to 42): there, leave the lines that are in the file and type yours **under** them.

6. **[proven]** **Make the floor.** Click below the last line of the file (the few lines already there can stay: they only print a hello message), press **Enter** twice and type:

   ```lua
   -- The floor: a wide, flat, solid box.
   physics.box { pos = Vec(0, -0.2, 0), size = Vec(40, 0.4, 40), static = true, color = Vec(0.35, 0.45, 0.35) }
   ```

   - `physics.box` makes a box that things bump into.
   - `pos = Vec(0, -0.2, 0)` is where its middle is: nothing left or right, a little below zero, nothing forward or back.
   - `size = Vec(40, 0.4, 40)` is how big: 40 wide, 0.4 tall, 40 deep. Wide and thin: a floor.
   - `static = true` means it never moves (a floor must not fall).
   - `color = Vec(...)` is its colour as red, green and blue between 0 and 1: a soft green.
   Press **Ctrl+S** to save. The game reloads by itself. Click the game icon at the top of the left edge (the Scene view): the game view shows a green floor. Click `</>` to come back.

   ![The green floor in the Scene view](lessons-media/lesson1-b41-floor.jpg)
   *The green floor in the Scene view*


7. **[proven]** **Make the steps.** Press **Enter** twice at the end and type:

   ```lua
   -- Five steps up, each a little taller than the one before.
   for i = 1, 5 do
     physics.box { pos = Vec(0, i * 0.1, -3 - i * 0.8), size = Vec(3, i * 0.2, 0.8), static = true, color = Vec(0.8, 0.5, 0.2) }
   end
   ```

   - `for i = 1, 5 do ... end` means "do what is between these words five times, with `i` counting 1, 2, 3, 4, 5".
   - Each box is `i * 0.2` tall (0.2, 0.4, 0.6, ...) and sits so its bottom touches the floor: its middle is half its height up, `i * 0.1`.
   - `-3 - i * 0.8` puts each step a little further forward (negative is forward), so they form a staircase.
   Save with **Ctrl+S**: orange steps appear.

   ![Five orange steps](lessons-media/lesson1-b41-steps.jpg)
   *Five orange steps*


## Add the character

8. **[proven]** **Put the mannequin in.** Press **Enter** twice and type:

   ```lua
   -- The character: the mannequin and its animations.
   local model = assert(models.load("assets/animations/UAL1_Standard.fbx"))
   local clips = {}
   for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
   local man = models.spawn(model, { pos = Vec(0, 0, 3) })
   ```

   - `models.load(...)` reads the mannequin file (it comes with the engine). `assert(...)` around it stops with a clear message if the file can't be read, and tells the editor that `model` is never empty (without it the **Problems** tab shows two yellow warnings).
   - `local clips = {}` makes an empty list we fill next. A **clip** is one animation: standing, walking, jumping.
   - The `for` line gives every clip a short name: the file calls one `Armature|Walk_Loop`, we want to say just `Walk_Loop`.
   - `models.spawn(model, ...)` puts one mannequin into the world, three metres back from the middle.
   Save. The mannequin stands on the floor, but it does not move yet.

## Make it move

9. **[proven]** **Type the movement.** Press **Enter** twice and type this whole block:

   ```lua
   -- The body: an invisible ball. It is what bumps into the floor and the steps.
   input.define("jump", "Jump", "Space", "a")
   local radius = 0.4
   local ball = physics.sphere { pos = Vec(0, 1, 3), radius = radius, friction = 0.9, visible = false }
   local playing, yaw = nil, 0

   hook.Add("Tick", "walk", function(dt)
     local x, y = input.axis("move")
     local v = physics.velocity(ball)
     physics.setVelocity(ball, Vec(x * 4, v.y, -y * 4))
     local p = physics.position(ball)
     local onGround = physics.raycast(p, Vec(0, -1, 0), radius + 0.1) ~= nil
     if onGround and input.pressed("jump") then
       physics.setVelocity(ball, Vec(x * 4, 5, -y * 4))
     end
     local moving = x * x + y * y > 0.01
     if moving then yaw = -math.deg(math.atan(x, y)) end
     models.move(man, p - Vec(0, radius, 0), yaw)
     local clip = moving and "Walk_Loop" or "Idle_Loop"
     if clip ~= playing and clips[clip] then models.play(man, clips[clip]); playing = clip end
     camera.hold(p + Vec(0, 3, 5), p + Vec(0, 1, 0))
   end)
   ```

   Line by line:
   - `input.define("jump", ...)` gives a name, "jump", to the Space key (and the A button on a pad). Players can change it in the settings.
   - `local radius = 0.4` and `physics.sphere {...}` make a ball 0.4 metres wide at its middle. It is invisible (`visible = false`): the mannequin is what you see. We steer a ball because a ball cannot tip over.
   - `local playing, yaw = nil, 0` remembers which animation is on and which way we face.
   - `hook.Add("Tick", "walk", function(dt) ... end)` says: run everything inside again and again, every Tick. `dt` is the time since the last Tick; we do not need it here.
   - `local x, y = input.axis("move")` asks the keyboard: W/A/S/D (or the stick) as two numbers, `x` left-right and `y` forward-back, from -1 to 1.
   - `local v = physics.velocity(ball)` reads how fast the ball moves now.
   - `physics.setVelocity(ball, Vec(x * 4, v.y, -y * 4))` sets it moving at 4 metres a second the way you pushed, and leaves its up-down speed `v.y` alone so gravity still works.
   - `local p = physics.position(ball)` reads where the ball is.
   - `physics.raycast(p, Vec(0, -1, 0), radius + 0.1)` shoots a line straight down a little further than the ball is wide; if it hits something, we are standing on the ground (`onGround`).
   - `if onGround and input.pressed("jump") then ... end` means: only if we stand on something and Space was pressed this moment, set the up speed to 5. That is the jump.
   - `moving` is true when you push any way. `yaw` turns the mannequin to face where you go.
   - `models.move(man, p - Vec(0, radius, 0), yaw)` puts the mannequin at the ball's bottom, facing that way.
   - The `clip` lines play "Walk_Loop" while you move and "Idle_Loop" while you stand still, and only switch when it changes.
   - `camera.hold(...)` keeps the camera above and behind the ball (it glides there in the first half second). Needs build 49 or newer: on older builds the camera trailed far behind (gap G77); add `, { blend = 0 }` after the second place there.
   Save with **Ctrl+S**.

10. **[proven]** **Play.** Click the green **Play** button at the top (or press **F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The game gets the whole window. Walk with **W A S D**, jump with **Space**, climb the steps. **F2** brings the editor back.

   ![Playing: the floor, the steps and the mannequin](lessons-media/lesson1-b41-play.jpg)
   *Playing: the floor, the steps and the mannequin*

   In the test run, holding **W** walked the mannequin up onto the steps and **D** turned it to the right.

   ![On top of the steps](lessons-media/lesson1-b41-climbed.jpg)
   *On top of the steps*


   ![Walking to the right](lessons-media/lesson1-b41-turned.jpg)
   *Walking to the right*

   **Space**: the jump was checked without the editor, by running the same script for 160 frames: the ball under the mannequin went from height 0.38 up to 1.60 and back down to 0.38. In the editor's pictures the jump is hard to see, because the camera rises with you.

## Make a mistake on purpose, and fix it

11. **[proven]** Press **F2** to return to the editor. In your script change `physics.setVelocity` on the jump line to `physics.setVelocty` (take the second *i* out of *Velocity*). Save with **Ctrl+S**.
12. **[proven]** Click **Play** and press **Space** to jump. The game stops doing what you want. Press **F2**.
13. **[proven]** Look at the bottom of the editor and click the **Problems** tab. It has red rows (errors) and yellow rows (warnings). One yellow row says: `physics.setVelocty is not an engine function; did you mean physics.setVelocity?`. A red row from `main.lua` says: `attempt to call a nil value (field 'setVelocty')`, with the line number. The same red text is in the **Scripts (Lua)** panel beside it. (Other red rows from **VulkanDevice** are the editor's own, gap G51: ignore them.)
    If the **Scripts (Lua)** panel covers the **Problems** tab after **F2** (build 44 and older, with the **Files** list open), click the **`</>`** icon at the left edge once: the Files list folds away and the **Problems** tab shows left of the panel. Build 45 puts the panel back by itself (gap G54).

   ![The Problems tab with the misspelt name](lessons-media/lesson1-b41-problems.jpg)
   *The Problems tab and the Scripts panel after the mistake.*

14. **[proven]** Click that yellow row **near its left end** (the **Scripts (Lua)** panel may lie over the middle of it, gap G54): the cursor jumps to line 43, the line with the mistake. Put the *i* back, save and press **Play**: the game runs with no new script error.

   ![The cursor on the mistaken line after clicking the row](lessons-media/lesson1-b42-jumped.jpg)
   *The click put the cursor on line 43.*

> [!NOTE]
> Reading the message is the skill: it names the file, the line and the thing that does not exist. Most mistakes (a missing letter, a wrong name) show up exactly like this.

## Extra, no code: make a cube that falls

**[proven]** on build 41. You do not need any code to add one more thing to this world:

15. **[proven]** Press **F2** if the game is running. In the Scene tree click the **+** button (left of **Filter nodes**) and choose **Cube**.
16. **[proven]** In the Inspector type `3` into the **Y** number of its **Position**, click **Add component** and choose **Rigid body**. Leave **Type** on **Dynamic**.
17. **[proven]** Click **Play** (**F5**): the orange cube falls onto your floor (in the test run from height 3 to 0). **F2** brings you back; the cube is at 3 again.

   ![The cube has fallen in front of the steps](lessons-media/lesson1-b41-cube.jpg)
   *The cube has fallen in front of the steps*


[Lesson 0b](lesson-0b-shapes-and-physics.md) does this slowly, step by step, and shows the mistake to look for if the cube hangs in the air.

## What you have

A project with one script of about 30 lines: a floor, five steps, a mannequin that walks, turns, jumps and animates, and a camera that follows. That is the **3D base**; the project's **New project > 3D base** is the same thing ready made.

## What is not there yet (so you are not surprised)

- **No real character controller in Lua.** The engine's own walking (vaulting fences, climbing ledges, stepping up stairs) is in C++ (the **3D base** kit has it); from Lua we steer a ball. The ball can roll on steps and slopes; that is gap G18 in [the gaps list](../lessons/EDITOR-GAPS.md).
- **The world is typed here on purpose.** The editor's **+** menu can add shapes one by one ([Lesson 0b](lesson-0b-shapes-and-physics.md)); code is how you build many with a loop.
- **Saving this as your own starter kit** from the editor is not a button yet.

Next: [Lesson 2: a dungeon from above](lesson-2-top-down.md).
