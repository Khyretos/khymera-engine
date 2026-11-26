# Lesson 0f: an enemy that chases you

**Needs build 58 or newer** (the first with `physics.setPosition`). **[theory]** for every click: nobody has followed these steps with the mouse yet. A step becomes **[proven]** only after a mouse-driven run did it and its pictures were looked at.

You start where [Lesson 0e](lesson-0e-goal-and-score.md) ended: your cube, five coins, a counter and a goal. You add a red ball that rolls after you. If it touches you, your cube goes back to the start, the ball goes home and the coins come back. Time: about 30 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Chase** | Moving towards something again and again, wherever it is now. |
| **Teleport** | Put a thing somewhere else at once, without moving through the places in between. |
| **Distance** | How far apart two things are, in metres. |
| **Normalized** | The same direction with a length of 1: "which way", without "how far". |

## What works without code, and what does not

The ball itself, its colour and its physics are all clicks. In build 58, no part you can add makes a thing chase another one (gap G96), so this lesson does the chasing with a short script.

**Build 59 and newer** also has a **Chase** part (**Add component** > **Chase**, with a **Target** and a **Speed**), which walks one thing towards another without code, and an **Only the player** tick on a trigger area **[theory]**: read in the editor's guide, not tried, and this lesson does not use them yet. What happens when you are caught would still need a script.

## Make the enemy (no code)

1. **+** > **Sphere**. In **Placement**, type `-4`, `0`, `2` into the three **Position** boxes, and `0.8` into each of the three **Scale** boxes. Click the **Tint** box and pick a red.
2. Click **Add component** and choose **Rigid body**. **Type** says **Dynamic**. Under **Collider**, **Shape** must say **Sphere**: pick it if it says **Box**.
3. Click **Add component** again and choose **Script**. The editor makes the ball's own script and opens it. Its name is the ball's name, for example `scripts/sphere2.lua`. It holds the frame with `start`, `update` and `entered`.

## The cube says where it is

4. In the **Code** view open `scripts/cube.lua`. Click at the **end of the line** `local here = physics.position(body)`, press **Enter** and type:

```lua
        me = body
        hook.Run("PlayerAt", here, body)      -- tell the others where the cube is
```

5. In the same file, click at the **end of the line** that starts `input.define("go.near"`, press **Enter** and type:

```lua
local me                                      -- the cube's body, once the game runs
hook.Add("Caught", "cube", function()
    if me then physics.setPosition(me, Vec(0, 0.5, 0)) end    -- back to the start
end)
```

Save with **Ctrl+S**.

## The enemy's script

6. Open the ball's script again. Click at the **end of the second line** (the line that starts `-- copy is`), press **Enter** and type:

```lua
local speed = 1.6                             -- metres a second; the cube does 4, so you can get away
local home                                    -- where the enemy started
local target                                  -- where the cube is
hook.Add("PlayerAt", "enemy", function(where) target = where end)
```

7. Click at the **end of the line** that starts `update = function(copy, dt)`, press **Enter**, type this (the `end,` under it stays where it is), and save with **Ctrl+S**:

```lua
        local body = prefab.body(copy)
        local here = physics.position(body)
        home = home or here
        if not target then return end
        local way = Vec(target.x - here.x, 0, target.z - here.z):normalized()
        local roll = way * speed
        physics.setVelocity(body, Vec(roll.x, physics.velocity(body).y, roll.z))
        if (target - here):length() < 1.2 then    -- touching
            physics.setPosition(body, home)
            target = nil
            hook.Run("Caught")
        end
```

## Coins and the goal are for you only

Until now a coin counted **anything** that moved into it. Your enemy rolls, so it would collect your coins. Teach the coins and the goal to notice only the cube.

8. Open the coin's script (`scripts/sphere.lua`). Click at the **end of the line** `end)` that closes the **NewRound** block near the top, press **Enter** and type:

```lua
local player                                  -- the cube's body, as the cube says
hook.Add("PlayerAt", "coins", function(where, body) player = body end)
```

9. Further down, inside `update`, delete the lines from `if taken[copy] then return end` down to the last `end` above `end,`. Type these in their place, and save with **Ctrl+S**:

```lua
        if taken[copy] then return end
        for _, who in ipairs(prefab.inside(copy)) do
            if who.body == player and not taken[copy] then
                taken[copy] = true
                models.visible(copy, false)
                hook.Run("CoinTaken")
            end
        end
```

10. Open the goal's script (`scripts/cylinder.lua`). Click at the **end of the second line** (the one that starts `-- copy is`), press **Enter** and type:

```lua
local player
hook.Add("PlayerAt", "goal", function(where, body) player = body end)
```

11. Delete the line `if #prefab.inside(copy) > 0 then hook.Run("AtGoal") end`, type these in its place, and save with **Ctrl+S**:

```lua
        for _, who in ipairs(prefab.inside(copy)) do
            if who.body == player then hook.Run("AtGoal") end
        end
```

## Caught: the round starts again

12. Open `scripts/main.lua`. Click at the end of the **last line**, press **Enter** twice, type this, and save with **Ctrl+S**:

```lua
hook.Add("Caught", "round", function()
    coins = 0
    show()
    ui.text(hud, "win", "Caught!")
    hook.Run("NewRound")
end)
hook.Add("CoinTaken", "after caught", function() ui.text(hud, "win", "") end)
```

13. Press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The red ball rolls towards you. Collect the coins and keep away from it. When it touches you, **Caught!** shows, your cube is back in the middle, the ball is back where it started and the coins are back. **F2** brings the editor back.

![The check run: the red ball on its way to the cube](lessons-media/lesson0f-chase.jpg)
*The check run: the red ball on its way to the cube*

![The check run: two coins taken, the ball following](lessons-media/lesson0f-two-coins.jpg)
*The check run: two coins taken, the ball following*

![The check run: Caught! The cube is back in the middle, the ball home, all coins back](lessons-media/lesson0f-caught.jpg)
*The check run: Caught! The cube is back in the middle, the ball home, all coins back*

## Line by line

| Line | In plain words |
|---|---|
| `hook.Run("PlayerAt", here, body)` | The cube calls out where it is and which body it is. Whoever listens can use it. |
| `me = body` | The cube remembers its own body, for when it must be moved. |
| `hook.Add("Caught", "cube", ...)` | Hear **Caught**: |
| `physics.setPosition(me, Vec(0, 0.5, 0))` | put the cube at the start at once, standing still. `0.5` is half its height, so it stands on the floor. |
| `local speed = 1.6` | How fast the enemy rolls. Try `3`: much harder. |
| `hook.Add("PlayerAt", "enemy", ...)` | The enemy listens and writes down where the cube is: `target`. |
| `home = home or here` | The first time only: remember where the enemy started. |
| `if not target then return end` | It has not heard from the cube yet: do nothing. |
| `local way = Vec(target.x - here.x, 0, target.z - here.z):normalized()` | Which way is the cube? Across and away only: the `0` in the middle means "never up or down". |
| `local roll = way * speed` | That way, at the enemy's speed. |
| `physics.setVelocity(...)` | Push the ball that way. `physics.velocity(body).y` keeps what gravity does. |
| `if (target - here):length() < 1.2 then` | Is the cube closer than 1.2 metres, middle to middle? Then they touch. |
| `physics.setPosition(body, home)` | The enemy goes home. |
| `target = nil` | Forget the old place, so it does not rush there. |
| `hook.Run("Caught")` | Call out **Caught**. The cube and the counter hear it. |
| `for _, who in ipairs(prefab.inside(copy)) do` | Look at everything inside the box, one by one. |
| `if who.body == player` | Is this one the cube? Only then it counts. |
| the **Caught** lines in `main.lua` | Counter to 0, write **Caught!**, call **NewRound** so the coins come back. |
| `hook.Add("CoinTaken", "after caught", ...)` | Your next coin wipes the **Caught!** message. |

## Make a mistake on purpose, and fix it

The most common mistake is to point the enemy at the cube in all three directions.

1. In the ball's script, change the line `physics.setVelocity(body, Vec(roll.x, physics.velocity(body).y, roll.z))` into:

```lua
        physics.setVelocity(body, (target - here):normalized() * speed)
```

2. Save, press **Play**, and jump with **Space** as the ball comes near. The ball **lifts off the floor** after you and hangs in the air even when you have landed: it now follows your height too, and it throws away what gravity added, so nothing pulls it down. (In the check run its middle went from 0.40 to 0.75 metres high.)

![With the mistake: the ball off the floor beside the cube](lessons-media/lesson0f-mistake.jpg)
*With the mistake: the ball off the floor beside the cube*

3. Put the line back, save and press **Play**: the ball stays on the floor.

The lesson: a thing that walks follows **across** and **away**, and leaves **up and down** to gravity.

## Check it

What the check run found, last on build 59's editor download (a test <!-- tools/lessons/check_chase.py -->, game frames at 60 a second, no editor; the scene was placed by script lines from files like the ones **+ Add** writes, and the keys were played back from a recording):

| What was done | What happened |
|---|---|
| the cube stood still | the ball reached it after 2.1 seconds; the cube was back in the middle and the ball back home |
| two coins, then caught | the counter went 0, 1, 2, back to 0, and the next coin counted 1 again |
| the ball rolled through two coins | none counted; with Lesson 0e's old coin line the ball collected them |
| jumping as the ball came | it stayed on the floor (middle 0.40 m high) |
| the same with the mistake | it rose to 0.75 m and hung in the air after the cube had landed |

If something is off:

| What you see | Look at |
|---|---|
| The ball does not move | a typed line in `cube.lua` (step 4) is missing, so the cube never says where it is |
| **physics.setPosition** is "not a function" in **Problems** | your editor is older than build 58 |
| The ball takes coins | steps 8 and 9 |
| You are not sent back | step 5: `local me` must be above `prefab.behaviour` |

## What you have

A game you can lose: something to collect, something to avoid, and a new try. Next: [Lesson 1](lesson-1-3d-base.md) gives you a character that walks.
