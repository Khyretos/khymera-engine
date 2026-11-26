# Lesson 0f: an enemy that chases you

**Needs build 59 or newer** for the part without code (the **Chase** part and **Only the player**); the script part works from build 58 (`physics.setPosition`). **[proven]** on a step means: on 2026-11-26 a test that points, clicks and types inside the build 59 editor (not with a physical mouse), on a hidden screen, did it and its pictures were looked at. **[theory]** means nobody has done it that way; picking the colours is **[theory]** everywhere (the test left them as they come, so in its pictures the enemy is blue).

You start where [Lesson 0e](lesson-0e-goal-and-score.md) ended: your cube, five coins, a counter and a goal. You add a red ball that rolls after you: first without code, then the same with a script that also sends you back to the start when the ball touches you. Time: about 30 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Chase** | Moving towards something again and again, wherever it is now. |
| **Player** | The thing you steer: a cube with **Player control**, or a game's character. |
| **Teleport** | Put a thing somewhere else at once, without moving through the places in between. |
| **Distance** | How far apart two things are, in metres. |
| **Normalized** | The same direction with a length of 1: "which way", without "how far". |

## Without code (build 59 and newer)

The **Chase** part walks the ball towards the player, so first your cube has to be a **player**.

### Make your cube a player

If your cube already has **Player control** (the "Without code" part of [Lesson 0d](lesson-0d-make-the-cube-a-player.md)), go to step 3. A cube with Lesson 0d's script is replaced by a new one. Taking its **Script** part off is not enough: the file keeps running for that cube (gap G99 **[theory]**), and the editor has no **Delete** for files (gap G100). With the old cube gone, the script stays in the project but has no cube to move.

1. **[proven]** In the **Scene** view click **Cube** in the Scene list and press **Delete**.
2. **[proven]** **+** > **Cube**. In **Placement**, type `0`, `0`, `0` into the three **Position** boxes. Click **Add component** and choose **Player control**, then **Add component** again and choose **Follow camera**.

### Coins and the goal are for the player only

3. **[proven]** Click a coin (**Sphere**) in the Scene list. Under **Trigger area**, tick **Only the player**. All five coins are copies, so all five change.
4. **[proven]** Click the goal (**Cylinder**) and tick **Only the player** there too.

### The red ball

5. **[proven]** **+** > **Sphere**. Type `4.8`, `0`, `0` into the three **Position** boxes (behind two of the coins, in line with your cube) and `0.8` into each of the three **Scale** boxes. Click the **Tint** box and pick a red.
6. **[proven]** Click **Add component** and choose **Chase**. **Target** says **The player**. Type `1.6` into **Speed** (your cube walks at 4, so you can get away) and `0` into **Stop distance** (it rolls right into you). The part gives the ball a **Rigid body** and a **Collider** by itself.
7. **[proven]** Save with **Ctrl+S**, then press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The red ball rolls towards you; the arrows or **W A S D** walk you away, **Space** jumps (**W A S D** and **Space** **[theory]** here). Only you collect coins. **F2** brings the editor back.

If the counter still shows an old number, press **R**. If the camera does not follow your new cube (in the test it stayed where the old cube's script had left it, gap G102), close the editor and open the project again **[theory]**. Back in the editor, coins you collected may still look hidden (a crossed eye in the **Scene** list, gap G101); a new round (**R**) in Play shows them again.

![The Chase part on the ball: Target The player, Speed 1.6](lessons-media/lesson0f-b59-chase-part.jpg)
*Build 59: the ball's **Chase** part*

![The ball rolls into the cube](lessons-media/lesson0f-b59-nocode-play.jpg)
*Build 59, in the editor's Play: the ball has rolled through two coins into the cube, and the counter is still 0*

When the ball reaches you it pushes you and keeps coming. Sending you back to the start, and bringing the coins back, needs the script below.

### Make a mistake on purpose, and fix it (without code)

The most common mistake is to forget **Only the player**.

1. **[proven]** Click a coin, untick **Only the player**, save and press **Play**, then press **R** for a new round. Stand still: the ball rolls through the coins on its way and **the counter goes up by itself** (to **1/5** in the test), because a coin counts anything that moves into it.

![With the tick off: the ball has taken a coin and the counter reads 1/5](lessons-media/lesson0f-b59-nocode-mistake.jpg)
*Build 59, in the editor's Play: standing still, the counter went to **1/5** by itself*
2. **[proven]** Press **F2**, tick **Only the player** again, save, press **Play** and **R**: the counter stays at **0** until you fetch a coin.

## Want to see how it works? The same thing as a script

A script can do what **Chase** does, and more: here the ball also sends you home. **First take the clicks back**, so that two things do not push at once **[theory]** (the test ran this part on Lesson 0e's project, without the clicks above):

- Click the red ball and take **Chase** off (the bin button at the right of the word **Chase**). Type `-4`, `0`, `2` into its **Position** boxes.
- Click a coin and **untick** **Only the player**; do the same on the goal. In this part your cube is not a "player", so with the tick nothing would count.
- If you made a new player cube above: click it and press **Delete**, then in the file list open **prefabs**, right-click **cube.prefab.json** and choose **Place in Scene** (your Lesson 0d cube, with its script). Type `0`, `0`, `0` into its **Position** boxes.

### The red ball

1. **[proven]** Click the red ball in the **Scene** list.
2. **[proven]** It needs a **Rigid body** with **Type** **Dynamic** and, under **Collider**, **Shape** **Sphere** (**Chase** may have left both; pick **Sphere** if it says **Box**; with no **Rigid body**, add it with **Add component**).
3. **[proven]** Click **Add component** and choose **Script**. The editor makes the ball's own script and opens it. Its name is the ball's name, for example `scripts/sphere2.lua`. It holds the frame with `start`, `update` and `entered`. (The new file may not show in the file list yet, gap G98: its tab at the top of the Code view is open.)

### The cube says where it is

4. **[proven]** In the **Code** view open `scripts/cube.lua`. Click at the **end of the line** `local here = physics.position(body)`, press **Enter** and type:

```lua
        me = body
        hook.Run("PlayerAt", here, body)      -- tell the others where the cube is
```

5. **[proven]** In the same file, click at the **end of the line** that starts `input.define("go.near"`, press **Enter** and type:

```lua
local me                                      -- the cube's body, once the game runs
hook.Add("Caught", "cube", function()
    if me then physics.setPosition(me, Vec(0, 0.5, 0)) end    -- back to the start
end)
```

Save with **Ctrl+S**.

### The enemy's script

6. **[proven]** Open the ball's script again. Click at the **end of the second line** (the line that starts `-- copy is`), press **Enter** and type:

```lua
local speed = 1.6                             -- metres a second; the cube does 4, so you can get away
local home                                    -- where the enemy started
local target                                  -- where the cube is
hook.Add("PlayerAt", "enemy", function(where) target = where end)
```

7. **[proven]** Click at the **end of the line** that starts `update = function(copy, dt)`, press **Enter**, type this (the `end,` under it stays where it is), and save with **Ctrl+S**:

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

### Coins and the goal are for you only

Until now a coin counted **anything** that moved into it. Your enemy rolls, so it would collect your coins. Teach the coins and the goal to notice only the cube.

8. **[proven]** Open the coin's script (`scripts/sphere.lua`). Click at the **end of the line** `end)` that closes the **NewRound** block near the top, press **Enter** and type:

```lua
local player                                  -- the cube's body, as the cube says
hook.Add("PlayerAt", "coins", function(where, body) player = body end)
```

9. **[proven]** Further down, inside `update`, delete the lines from `if taken[copy] then return end` down to the last `end` above `end,`. Type these in their place, and save with **Ctrl+S**:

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

10. **[proven]** Open the goal's script (`scripts/cylinder.lua`). Click at the **end of the second line** (the one that starts `-- copy is`), press **Enter** and type:

```lua
local player
hook.Add("PlayerAt", "goal", function(where, body) player = body end)
```

11. **[proven]** Delete the line `if #prefab.inside(copy) > 0 then hook.Run("AtGoal") end`, type these in its place, and save with **Ctrl+S**:

```lua
        for _, who in ipairs(prefab.inside(copy)) do
            if who.body == player then hook.Run("AtGoal") end
        end
```

### Caught: the round starts again

12. **[proven]** Open `scripts/main.lua`. Click at the end of the **last line**, press **Enter** twice, type this, and save with **Ctrl+S**:

```lua
hook.Add("Caught", "round", function()
    coins = 0
    show()
    ui.text(hud, "win", "Caught!")
    hook.Run("NewRound")
end)
hook.Add("CoinTaken", "after caught", function() ui.text(hud, "win", "") end)
```

13. **[proven]** Press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The red ball rolls towards you. Collect the coins and keep away from it. When it touches you, **Caught!** shows, your cube is back in the middle, the ball is back where it started and the coins are back. **F2** brings the editor back.

![In the editor test: Caught! the counter back at 0 and the coins back](lessons-media/lesson0f-b59-caught.jpg)
*Build 59, in the editor's Play: **Caught!** after two coins; the counter is 0 and the coins are back*

![The check run: the red ball on its way to the cube](lessons-media/lesson0f-chase.jpg)
*The check run: the red ball on its way to the cube*

![The check run: two coins taken, the ball following](lessons-media/lesson0f-two-coins.jpg)
*The check run: two coins taken, the ball following*

![The check run: Caught! The cube is back in the middle, the ball home, all coins back](lessons-media/lesson0f-caught.jpg)
*The check run: Caught! The cube is back in the middle, the ball home, all coins back*

### Line by line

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

### Make a mistake on purpose, and fix it (with the script)

The most common mistake is to point the enemy at the cube in all three directions.

1. **[proven]** In the ball's script, change the line `physics.setVelocity(body, Vec(roll.x, physics.velocity(body).y, roll.z))` into:

```lua
        physics.setVelocity(body, (target - here):normalized() * speed)
```

2. **[theory]** by hand (the check run below showed it; in the editor test's pictures the lift is too small to see): Save, press **Play**, and jump with **Space** as the ball comes near. The ball **lifts off the floor** after you and hangs in the air even when you have landed: it now follows your height too, and it throws away what gravity added, so nothing pulls it down. (In the check run its middle went from 0.40 to 0.75 metres high.)

![With the mistake: the ball off the floor beside the cube](lessons-media/lesson0f-mistake.jpg)
*With the mistake: the ball off the floor beside the cube*

3. **[proven]** Put the line back, save and press **Play**: the ball stays on the floor.

The lesson: a thing that walks follows **across** and **away**, and leaves **up and down** to gravity.

### Check it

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
