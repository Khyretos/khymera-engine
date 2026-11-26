# Lesson 0e: add a goal and a score

**Needs build b43 or newer.** **[proven]** on a step means: on 2026-11-26 a test that points, clicks and types inside the build 59 editor (not with a physical mouse), on a hidden screen, did it and its pictures were looked at. **[theory]** means nobody has done it that way; The colour picks (steps 2 and 11) were done the same way on build 61, by clicking in the picker (the build 59 pictures were taken without them, so they show blue coins). The typed lines are also checked without the editor: a test script <!-- tools/lessons/check_goal_score.py --> builds the files the way this page tells you to, runs them on a new Blank project with recorded key presses, and reads the score (the numbers are under "Check it").

You start where [Lesson 0d](lesson-0d-make-the-cube-a-player.md) ended: a floor and a cube you steer with the arrows. You add five coins, a counter on the screen, and a goal: collect every coin, then roll to the goal to read **You win!** Time: about 30 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Trigger area** | An invisible box that notices what is inside it, without stopping it. Drawn as a yellow frame in the editor. |
| **Collider** | The solid outline of a thing. A coin must **not** have one, or the cube bumps into it. |
| **HUD** | The words on top of the game's picture: here the coin counter. |
| **Copy** | One coin standing in the scene. All coins are copies of one coin, so they share its parts and its script. |

## What works without code, and what does not

You can place the coins and the goal and give them a **Trigger area** with the mouse. A trigger area on its own does nothing you can see: it only *tells a script* what is inside.

> Without code (build 49 or newer, **[theory]**: read from the source): give a thing **Kind** **Pickup** and the game collects it when a **Player control** cube or a character touches it, shows its own score line at the top, and **Player control**'s **Win at score** shows **You win!** This lesson uses short scripts instead, so you see how counting works.

## Make one coin (no code)

1. **[theory]** If your scene still has the ball from [Lesson 0b](lesson-0b-shapes-and-physics.md), click **Sphere** in the Scene list and press **Delete**. (A coin counts anything that moves into it, so only the cube should move.)
2. **[proven]** **+** > **Sphere**. In **Placement**, type `2`, `0.2`, `0` into the three **Position** boxes, and `0.6` into each of the three **Scale** boxes. Click the **Tint** box and pick a yellow. A new ball is blue and **Tint** colours on top of that blue, so the coin turns **green**: that is expected (editor gap G1xx).
3. **[proven]** Under **Collider**, click the **bin** button at the right of the word **Collider**. <!-- source: EditorAddUi.cpp "Take the " ... " off this prefab" --> Now things can pass through the coin.
4. **[proven]** Click **Add component** and choose **Trigger area**. A yellow frame appears around the coin.
5. **[proven]** Leave **Kind** as **Prop**. (With **Pickup** the game would also count the coin by itself and put its own score line on the screen, see the note above.)
6. **[proven]** Click **Add component** and choose **Script**. The editor makes the coin's script file (`scripts/sphere.lua`, or `sphere2.lua` if you made a sphere before) and opens it. It already holds the frame with `start`, `update` and `entered`.

## The coin's script

7. **[proven]** Click at the **end of the second line** (the line that starts `-- copy is`), press **Enter** and type:

```lua
local taken = {}                      -- the coins that are picked up
hook.Add("NewRound", "coins", function()
    for copy in pairs(taken) do models.visible(copy, true) end
    taken = {}
end)
```

8. **[proven]** Click at the **end of the line** that starts `update = function(copy, dt)`, press **Enter** and type (the `end,` under it stays where it is):

```lua
        if taken[copy] then return end
        if #prefab.inside(copy) > 0 then
            taken[copy] = true
            models.visible(copy, false)
            hook.Run("CoinTaken")
        end
```

Save with **Ctrl+S**.

## Four more coins

9. **[proven]** Click **Scene** at the left edge, click your coin in the list and press **Ctrl+D** (Duplicate). The copy keeps the size and colour, and shares the coin's parts and script. Type its **Position**: `4`, `0.2`, `0`.
10. **[proven]** Do the same three more times, with these positions: `4`, `0.2`, `-2`, then `4`, `0.2`, `-4`, then `2`, `0.2`, `-4`.

You now have five coins.

## The goal

11. **[proven]** **+** > **Cylinder**. **Position**: `-1`, `0`, `-4`. **Tint**: green.
12. **[proven]** Take its **Collider** off with the bin button, **Add component** > **Trigger area**, then **Add component** > **Script**.
13. **[proven]** In the file that opens, click at the **end of the line** that starts `update = function(copy, dt)`, press **Enter**, type this line, and save with **Ctrl+S**:

```lua
        if #prefab.inside(copy) > 0 then hook.Run("AtGoal") end
```

## The counter and the win

14. **[proven]** In the **Code** view open `scripts/main.lua` (no list of files? Click the **</>** icon once more: clicking it while the Code view is open hides the list). Click at the end of the **last line**, press **Enter** twice and type:

```lua
local total = 5                       -- how many coins stand in the scene
local coins = 0
local hud = ui.open([[<rml><body style="width: 100%; height: 100%; font-family: Noto Sans;">
<div id="score" style="display: block; position: absolute; top: 20dp; left: 24dp; font-size: 32dp; color: #ffffff;"></div>
<div id="win" style="display: block; position: absolute; top: 30%; width: 100%; text-align: center; font-size: 64dp; color: #ffffff;"></div>
</body></rml>]])

local function show()
    ui.text(hud, "score", "Coins " .. coins .. "/" .. total)
end
show()

hook.Add("CoinTaken", "score", function()
    coins = coins + 1
    show()
end)

hook.Add("AtGoal", "win", function()
    if coins >= total then ui.text(hud, "win", "You win!") end
end)

input.define("round.new", "New round", "R")
hook.Add("Tick", "new round", function()
    if input.pressed("round.new") then
        coins = 0
        show()
        ui.text(hud, "win", "")
        hook.Run("NewRound")
    end
end)
```

15. **[proven]** Save with **Ctrl+S**, then press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). (On build 47 and older, click the **Scene** view, the game-pad icon at the left edge, before **Play**: from the **Code** view the words on screen do not show there, gap G71, fixed in build 48.) **Coins 0/5** stands in the top left. Hold **Right** through the first two coins, then **Up** through the next two, then **Left**: through the last coin and on to the green goal. Each coin disappears and the counter goes up; at the goal you read **You win!**
16. **[proven]** Press **R** for a new round: the coins come back and the counter starts again. If the cube rolls off the floor, press **F2** and then **F5**: the cube starts from its place again **[theory]**.

![The five coins, the goal and the cube in the editor](lessons-media/lesson0e-b59-scene.jpg)
*In the editor, build 59: the five coins placed (the test left the colours as they come)*

![All five taken and You win!](lessons-media/lesson0e-b59-win.jpg)
*Build 59, in the editor's Play: all five coins and the goal: **You win!***

![The check run: two coins taken, three to go](lessons-media/lesson0e-two-coins.jpg)
*The check run: two coins taken, three to go*

![The check run: all five taken, at the goal](lessons-media/lesson0e-win.jpg)
*The check run: all five taken, at the goal*

## Line by line

| Line | In plain words |
|---|---|
| `local taken = {}` | A list of the coins that are already picked up. It starts empty. |
| `hook.Add("NewRound", ...)` | When somebody calls out **NewRound**: show every taken coin again and empty the list. |
| `if taken[copy] then return end` | This coin is picked up already: do nothing more. |
| `if #prefab.inside(copy) > 0 then` | Is anything inside this coin's yellow box? (`#` means "how many".) |
| `taken[copy] = true` | Write down: this coin is taken. |
| `models.visible(copy, false)` | Hide the coin. |
| `hook.Run("CoinTaken")` | Call out **CoinTaken**. Scripts do not see each other's names; calling out is how they talk. |
| `hook.Run("AtGoal")` | The goal calls out while the cube is in its box. |
| `local total = 5`, `local coins = 0` | How many there are, and how many you have. Add a sixth coin and change `total` to 6. |
| `ui.open([[<rml> ... ]])` | Puts two empty boxes of words on the screen: **score** at the top left, **win** in the middle. |
| `ui.text(hud, "score", ...)` | Writes into the box called **score**. `..` glues words and numbers together. |
| `hook.Add("CoinTaken", ...)` | Hear **CoinTaken**: count one more and write it. |
| `if coins >= total then ...` | At the goal, only with every coin: write **You win!** |
| the **R** lines | **R** puts the counter back to 0, clears the message and calls out **NewRound** for the coins. |

## Make a mistake on purpose, and fix it

The most common mistake is to forget to write down that something happened.

1. **[proven]** In the coin's script, delete the line `taken[copy] = true`.
2. **[proven]** Save and press **Play**. Roll into a coin: it disappears, but the counter races (in the check run it read **15/5** after only two coins, and 105/5 by the goal). The script asks "is something inside?" again every moment, and nothing says this coin is done, so it counts again and again while the cube is inside.
![With the mistake: two coins taken and the counter reads 15/5](lessons-media/lesson0e-mistake.jpg)
*With the mistake: two coins taken and the counter reads 15/5*

3. **[proven]** Put the line back, save, press **R** for a new round: each coin counts once.

## Check it

What the check run found (a test <!-- tools/lessons/check_goal_score.py -->, game frames at 60 a second, no editor; the floor, cube, coins and goal were placed by script lines from files like the ones **+ Add** writes, and the keys were played back from a recording):

| What was done | What happened |
|---|---|
| drive **Right**, **Up**, **Left** along the coins | the counter went 1, 2, 3, 4, 5 (at 1.9, 2.5, 3.3, 3.8 and 4.6 seconds), each coin once |
| ... and on into the goal | the goal was reached at 5.3 seconds with 5 coins: **You win!** |
| **R** | the counter went back to 0, the message went away, the coins came back; one taken again counted 1 |
| straight to the goal without a coin | the goal was reached with 0 coins: no **You win!** |
| the route with the mistake | 15/5 after two coins, 105/5 at the goal |

If something is off:

| What you see | Look at |
|---|---|
| The cube bumps into a coin | that coin still has a **Collider** |
| Nothing counts | the **Trigger area** is missing, or the script was not saved |
| The counter starts above 0 or counts by itself | something else that moves sits in a coin's box (the ball from Lesson 0b) |
| No **You win!** at the goal | not all coins are taken, or you have fewer than `total` coins |

## What you have

A tiny whole game: a player, things to collect, a counter, a goal and a new round. Next: [Lesson 0f](lesson-0f-enemy-that-chases-you.md) adds an enemy that chases you.
