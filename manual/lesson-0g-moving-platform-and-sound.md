# Lesson 0g: a moving platform and background sound

**Needs build 62 or newer** (the steps marked **[proven]** were done on build 63 on 2026-11-26). **[proven]** on a step means a test that points, clicks and types inside the editor (not with a physical mouse), on a hidden screen, did it and its pictures were looked at. **[theory]** means nobody has done it that way.

You make a tiny game with only the editor download: a floor, a cube you steer, a **lift** (a platform that goes up and down) that carries you, and bird song that plays all the time. Time: about 20 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Platform** | Something you can stand on. A **lift** is a platform that goes up and down. |
| **Kinematic** | A body that moves only when the game tells it to: nothing pushes it, but it pushes and carries other things. |
| **Loop** | A sound that starts again each time it ends. |

## The floor and your cube (no code)

1. **[proven]** On the Projects page click **New project**, type a name (for example `lift game`), pick **Blank** and click **Make and open**.
2. **[proven]** In the **Scene** view: **+** > **Plane**. That is the floor.
3. **[proven]** **+** > **Cube**. Type `0`, `0`, `3` into the three **Position** boxes. This is you.
4. **[proven]** Click **Add component** and choose **Rigid body**.
5. **[proven]** Click **Add component** and choose **Player control**. The editor adds **Follow camera** too and says so at the bottom of the window.

## The lift

The editor has no part that moves a platform to and fro (**Spin** only turns; editor gap G106), so the lift needs a few typed lines.

6. **[proven]** **+** > **Cube**. **Position**: `0`, `1.5`, `-1`. **Scale**: `3`, `0.3`, `3` (wide, thin, deep).
7. **[proven]** **Add component** > **Rigid body**. Click the box beside **Type** and choose **Kinematic**.
8. **[proven]** **Add component** > **Script**. The editor makes the lift's own script, `scripts/cube2.lua`, and opens it.
9. **[proven]** Click at the **end of the second line** (the line that starts `-- copy is`), press **Enter** and type:

```lua
local time = 0                                -- seconds the lift has been moving
```

10. **[proven]** Click at the **end of the line** that starts `update = function(copy, dt)`, press **Enter**, type these lines (the `end,` under them stays where it is) and save with **Ctrl+S**. The last line holds the lift's **Position** (`0`, the height, `-1`), its **Turn** (`0`) and its **Scale** (`3, 0.3, 3`):

```lua
        time = time + dt
        local height = 1.5 + math.sin(time) * 1.5      -- between 0 and 3 metres, once every 6 seconds
        models.move(copy, Vec(0, height, -1), 0, Vec(3, 0.3, 3))
```

The lift already moves in the editor too: the script runs while you build. (The script moves the lift itself, not its body's speed: pushed by speed, a Kinematic body carries you while the lift you see stays put, editor gap G105.)

## Background sound (no code)

The editor download holds a few free sounds that loop without a gap. You copy one into your game.

11. **[proven]** In your computer's file manager open the folder you unpacked the editor into, then **runtime**, **assets**, **ambience**. Drag **meadow_day.flac** (bird song) onto the editor window. The line at the bottom says it was imported.
12. **[proven]** Go back to the **Scene** view and click **Cube** (you) in the Scene list. **Add component** > **Sound**. Under **File** it already shows your sound. Put **Volume** on `0.5`.

A **Sound** is loudest close by. On your own cube it goes where you go, so you hear it everywhere in the level.

![The Sound part on your cube, with the bird song picked and Volume 0.50](lessons-media/lesson0g-b63-sound.jpg)
*Build 63: the **Sound** part on your own cube*

## Play it

13. **[proven]** Save with **Ctrl+S** and press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). Birds sing (the test's computer had no speakers: that you hear them is **[theory]**). The lift goes up and down in front of you. Wait until it is down, walk onto it with **W** or the **Up** arrow (press **Space** to hop on), stand still and ride up. **F2** brings the editor back.

![Your cube on the lift](lessons-media/lesson0g-b63-on-lift.jpg)
*Build 63, in the editor's Play: on the lift*

![Riding the lift high up; the camera comes along](lessons-media/lesson0g-b63-riding.jpg)
*Riding up: the camera comes along*

## Make a mistake on purpose, and fix it

The most common mistake is to leave the **Scale** out of the last line.

1. **[proven]** In the lift's script change the last line into `models.move(copy, Vec(0, height, -1))`, save with **Ctrl+S** and press **Play**: the lift **shrinks** into a small cube, because moving a thing this way also sets its size, and the size left out means 1.
2. **[proven]** **F2**, put `, 0, Vec(3, 0.3, 3)` back before the last `)`, save and play: the lift is wide again.

## A character instead of the cube

The editor download holds a free character by **Quaternius** (public domain, CC0) in `runtime/assets/animations`. You can be it. These steps were done on a new project with only a floor **[proven]** (build 63).

1. **[theory]** In this lesson's game, first make the cube stop being you: click **Cube** and take **Player control** and **Follow camera** off with their bin buttons.
2. **[proven]** Drag **UAL1_Standard.fbx** from the download's **runtime**, **assets**, **animations** folder onto the editor window. It is imported and put in the scene.
3. **[proven]** With it picked, scroll the Inspector down to **Prefab** and click **Make prefab**. This character still says **Not a prefab yet** (editor gap G107), so use a copy instead:
4. **[proven]** Open the **Assets** view, click **ual1_standard** under **Prefabs** and click **Place**.
5. **[proven]** Back in the **Scene** view, click the character you dropped (the first of the two) and press **Delete**.
6. **[proven]** Click the new copy. **Add component** > **Rigid body**, then **Add component** > **Player control** (the editor adds **Follow camera** too).
7. **[proven]** Save with **Ctrl+S** and press **Play**: the character walks where you steer, turns that way and jumps with **Space**.

The character keeps its **arms out** while it moves: the editor has no part that plays its walking yet (editor gap G108).

![The free character as the player, in the editor's Play, arms out](lessons-media/lesson0g-b63-character.jpg)
*Build 63: walking with the arrow keys, still in its starting pose*

## Line by line

| Line | In plain words |
|---|---|
| `local time = 0` | A stopwatch for the lift. It starts at 0. |
| `time = time + dt` | `dt` is the seconds since the last frame: add them to the stopwatch. |
| `math.sin(time) * 1.5` | A number that swings smoothly between -1.5 and 1.5: slow at the top and the bottom. |
| `models.move(copy, Vec(0, height, -1), 0, Vec(3, 0.3, 3))` | Put the lift there. Its body follows and carries what stands on it. Leave out the last part and the lift shrinks to a plain cube. |

## What you have

A game you can walk around in, with a lift and sound, made with only the free editor download.
