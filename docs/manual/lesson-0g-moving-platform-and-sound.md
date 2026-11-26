# Lesson 0g: a moving platform and background sound

**Needs build 62 or newer.** **[proven]** on a step means a test that points, clicks and types inside the editor (not with a physical mouse), on a hidden screen, did it and its pictures were looked at. **[theory]** means nobody has done it that way.

You make a tiny game with only the editor download: a floor, a cube you steer, a **lift** (a platform that goes up and down) that carries you, and bird song that plays all the time. Time: about 20 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Platform** | Something you can stand on. A **lift** is a platform that goes up and down. |
| **Kinematic** | A body that moves only when the game tells it to: nothing pushes it, but it pushes and carries other things. |
| **Velocity** | How fast something moves, and which way. |
| **Loop** | A sound that starts again each time it ends. |

## The floor and your cube (no code)

1. **[theory]** On the Projects page click **New project**, type a name (for example `lift game`), pick **Blank** and click **Make and open**.
2. **[theory]** In the **Scene** view: **+** > **Plane**. That is the floor.
3. **[theory]** **+** > **Cube**. Type `0`, `0`, `3` into the three **Position** boxes. This is you.
4. **[theory]** Click **Add component** and choose **Rigid body**.
5. **[theory]** Click **Add component** and choose **Player control**. The editor adds **Follow camera** too and says so at the bottom of the window.

## The lift

The editor has no part that moves a platform to and fro (**Spin** only turns), so the lift needs a few typed lines.

6. **[theory]** **+** > **Cube**. **Position**: `0`, `1.5`, `-1`. **Scale**: `3`, `0.3`, `3` (wide, thin, deep).
7. **[theory]** **Add component** > **Rigid body**. Click the box beside **Type** and choose **Kinematic**.
8. **[theory]** **Add component** > **Script**. The editor makes the lift's own script, `scripts/cube2.lua`, and opens it.
9. **[theory]** Click at the **end of the second line** (the line that starts `-- copy is`), press **Enter** and type:

```lua
local time = 0                                -- seconds the lift has been moving
```

10. **[theory]** Click at the **end of the line** that starts `update = function(copy, dt)`, press **Enter**, type these lines (the `end,` under them stays where it is) and save with **Ctrl+S**:

```lua
        time = time + dt
        local up = math.cos(time) * 1.5       -- metres a second: up, then down, once every 6 seconds
        physics.setVelocity(prefab.body(copy), Vec(0, up, 0))
```

## Background sound (no code)

The editor download holds a few free sounds that loop without a gap. You copy one into your game.

11. **[theory]** In your computer's file manager open the folder you unpacked the editor into, then **runtime**, **assets**, **ambience**. Drag **meadow_day.flac** (bird song) onto the editor window. The line at the bottom says it was imported.
12. **[theory]** Go back to the **Scene** view and click **Cube** (you) in the Scene list. **Add component** > **Sound**. Under **File** it already shows your sound. Put **Volume** on `0.5`.

A **Sound** is loudest close by. On your own cube it goes where you go, so you hear it everywhere in the level.

## Play it

13. **[theory]** Save with **Ctrl+S** and press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). Birds sing. The lift goes up and down in front of you. Wait until it is down, walk onto it with **W** or the **Up** arrow (press **Space** to hop on), stand still and ride up. **F2** brings the editor back.

## Make a mistake on purpose, and fix it

1. **[theory]** Click the lift (**Cube 2**) and change its **Rigid body** **Type** to **Dynamic**. Save, press **Play**: the lift **drops** onto the floor, because gravity pulls a dynamic body.
2. **[theory]** **F2**, set **Type** back to **Kinematic**, save and play: the lift floats again.

## Line by line

| Line | In plain words |
|---|---|
| `local time = 0` | A stopwatch for the lift. It starts at 0. |
| `time = time + dt` | `dt` is the seconds since the last frame: add them to the stopwatch. |
| `math.cos(time) * 1.5` | A number that swings smoothly between 1.5 and -1.5: up fast, slow at the top, down, slow at the bottom. |
| `physics.setVelocity(prefab.body(copy), Vec(0, up, 0))` | Move the lift's body that fast, up or down only. |

## What you have

A game you can walk around in, with a lift and sound, made with only the free editor download.
