# Lesson 1: build the 3D base game from nothing (coding)

**[theory]** Nobody has followed these steps in the editor yet. Every step below becomes **[proven]** only after a mouse-driven
run did it and its pictures were looked at. Where a step names something the editor may not do yet, it says so.

You will start with an empty project and end with a small 3D world you walk around in: a floor, five steps up, and a mannequin
you steer with the keyboard. You type a little code. Every line is explained in plain words, and one line is broken on purpose
so you learn to read an error and fix it. No terminal. Time: about 30 minutes.

> [!TIP]
> Type the code exactly as shown, spaces and all. If something goes wrong, the **Problems** tab at the bottom tells you which line
> and why (step 9 shows how to read it).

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

1. **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. In the box that opens, click the **Name** field and type `my_first_3d`.
3. Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. Click **Make and open**. The editor opens on your empty project, with the game view in the middle. The Scene list on the left shows your project's name and, under it, a **Camera**. (Seen on build 40 on 2026-11-25 in the lesson 0b test run; older builds also list a **Mood** and the **Lights**.)
5. **Open the script.** Click the `</>` icon at the left edge (the Code view). The **Files** list shows `assets`, `scripts`, `game.json` and `README.md`. Click the little **arrow** beside `scripts` to open that folder, then double-click **main.lua**. It holds a few comment lines and a `hook.Add("Init"...)` that prints a hello. (Until you open a file the middle of the Code view says **No file open**: nothing you type goes anywhere.)

## Build the world

> [!WARNING]
> In build 40, selecting all the text in the Code view (**Ctrl+A**) and deleting or replacing it **hides the code page and the side panels** (gap G49, seen in a test run on 2026-11-25). Until it is fixed, do not clear the file: type your lines **under** what is already there.

6. **Make the floor.** Click below the last line of the file (the few lines already there can stay: they only print a hello message), press **Enter** twice and type:

   ```lua
   -- The floor: a wide, flat, solid box.
   physics.box { pos = Vec(0, -0.2, 0), size = Vec(40, 0.4, 40), static = true, color = Vec(0.35, 0.45, 0.35) }
   ```

   - `physics.box` makes a box that things bump into.
   - `pos = Vec(0, -0.2, 0)` is where its middle is: nothing left or right, a little below zero, nothing forward or back.
   - `size = Vec(40, 0.4, 40)` is how big: 40 wide, 0.4 tall, 40 deep. Wide and thin: a floor.
   - `static = true` means it never moves (a floor must not fall).
   - `color = Vec(...)` is its colour as red, green and blue between 0 and 1: a soft green.
   Press **Ctrl+S** to save. The game reloads by itself; the game view shows a green floor.

7. **Make the steps.** Press **Enter** twice at the end and type:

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

## Add the character

8. **Put the mannequin in.** Press **Enter** twice and type:

   ```lua
   -- The character: the mannequin and its animations.
   local model = models.load("assets/animations/UAL1_Standard.fbx")
   local clips = {}
   for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
   local man = models.spawn(model, { pos = Vec(0, 0, 3) })
   ```

   - `models.load(...)` reads the mannequin file (it comes with the engine).
   - `local clips = {}` makes an empty list we fill next. A **clip** is one animation: standing, walking, jumping.
   - The `for` line gives every clip a short name: the file calls one `Armature|Walk_Loop`, we want to say just `Walk_Loop`.
   - `models.spawn(model, ...)` puts one mannequin into the world, three metres back from the middle.
   Save. The mannequin stands on the floor, but it does not move yet.

## Make it move

9. **Type the movement.** Press **Enter** twice and type this whole block:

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
   - `camera.hold(...)` keeps the camera above and behind the ball.
   Save with **Ctrl+S**.

10. **Play.** Click the green **Play** button at the top (or press **F5**). The game gets the whole window. Walk with **W A S D**, jump with **Space**, climb the steps. **F2** brings the editor back.

## Make a mistake on purpose, and fix it

11. Press **F2** to return to the editor. In your script change `physics.setVelocity` on the jump line to `physics.setVelocty` (take the second *i* out of *Velocity*). Save with **Ctrl+S**.
12. Click **Play** and press **Space** to jump. The game stops doing what you want. Press **F2**.
13. Look at the bottom of the editor and click the **Problems** tab. It shows a red entry: the **file** (`main.lua`), the **line number** and a message that says the function **`setVelocty`** does not exist (it is something like "attempt to call a nil value (field 'setVelocty')": the first run of this lesson records the exact words).
14. **Click the red entry.** The editor jumps to that line. Read the name in the message and the name in your line: one letter is missing. Put the *i* back, save, and press **Play**: jumping works again, and the Problems tab is empty.

> [!NOTE]
> Reading the message is the skill: it names the file, the line and the thing that does not exist. Most mistakes (a missing letter, a wrong name) show up exactly like this.

## Extra, no code: make a cube that falls

**[theory]** (needs build b40 or newer; the same clicks are **[proven]** in a Blank project in [Lesson 0b](lesson-0b-shapes-and-physics.md), not in this world.) You do not need any code to add one more thing to this world:

15. Press **F2** if the game is running. In the Scene tree click the **+** button (left of **Filter nodes**) and choose **Cube**.
16. In the Inspector type `3` into the **Y** number of its **Position**, click **Add component** and choose **Rigid body**. Leave **Type** on **Dynamic**.
17. Give it a colour so you can see it: type `1`, `0.55`, `0.1` in its **Tint** boxes. Then click **Play** (**F5**): the cube falls onto your floor. **F2** brings you back; the cube is where you put it.

[Lesson 0b](lesson-0b-shapes-and-physics.md) does this slowly, step by step, and shows the mistake to look for if the cube hangs in the air.

## What you have

A project with one script of about 30 lines: a floor, five steps, a mannequin that walks, turns, jumps and animates, and a camera that follows. That is the **3D base**; the project's **New project > 3D base** is the same thing ready made.

## What is not there yet (so you are not surprised)

- **No real character controller in Lua.** The engine's own walking (vaulting fences, climbing ledges, stepping up stairs) is in C++ and the starter game; from Lua we steer a ball. The ball can roll on steps and slopes; that is gap G18 in [the gaps list](../lessons/EDITOR-GAPS.md).
- **No menu to add a box.** There is no Add > Box in the editor yet, so the world is typed. That is why this lesson is "coding".
- **Saving this as your own starter kit** from the editor is not a button yet.

Next: [Lesson 2: a 2D game with Kenney art](lesson-2-kenney-game.md).
