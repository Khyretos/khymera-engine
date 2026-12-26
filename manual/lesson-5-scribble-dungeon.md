# Lesson 5: Scribble Dungeon in three views (the whole game)

This is the game from lessons 2, 3 and 4 as **one script for all three views**. You make the dungeon once in the 2D panel, choose how it is drawn (**Top-down**, **Isometric** or
**Side-scroller**), and the same script plays it: a green bean with a **sword**, a **bow** and a **spear**, **two red beans in every room**, **five coins**, and a door at the exit that opens
only when you have **all five** and press ++e++. In the side view you can also beat a red bean by **jumping on its head**. The art is Kenney's *Scribble Dungeons* and *Scribble Platformer* (CC0); the
credit is on the screen.

To change the view later: 2D panel > Dungeon > **View** > pick another > **Make dungeon** > **Save**. The script does not change; it reads the view from the dungeon, and when the dungeon changes the game rebuilds itself.

You start from a **Blank** project, import Kenney's pictures (two more than in lessons 2 and 3) and type the whole script yourself. The
finished game is the same as the **Scribble Dungeon in three views** kit in **New project**.

**Needs build b48 or newer** (older builds have no **New script** button and do not find imported pictures).

> [!NOTE]
> Clicked and typed by a test inside the editor (not with a physical mouse) on build 51 on 2026-11-25: every typed line matched the page with no errors and no warnings in the Code view, and the level was won in all three views (in the top-down and isometric views a program held the keys, steering by where the hero stood; in the side view it put the hero at each coin and at the door, because it can not steer through a view with gravity). One line changed after that run (`local b = body {...}`, to remove a checker note); checked with the engine's Lua checker and headless. Steps marked **[proven]** were done by that run and its pictures were looked at; the rest is **[theory]**
> (see [proof tags](../lessons/feel/proof-tags.md)). The game was also run and looked at without the editor:
> the finished script ran headless in all three views with frame-locked input tapes <!-- tools/lessons/check_dungeon_game.py -->: sword, bow and spear, the door locked with no coins and won with five, and in the side view the jump-kill (red beans left 18 became 17). The pictures below are from that run (2026-11-25).

> [!NOTE]
> The script exactly as typed on this page, in a Blank project with the table's pictures in `assets/textures/`, also ran headless on builds 48 and 49
> with no script error and no missing picture, and its pictures were looked at (a test <!-- tools/lessons/check_series1_import.py -->, 2026-11-25).

## What the words mean

| Word | What it is |
|---|---|
| **Project** | One folder with everything of your game: pictures, scripts, the dungeon you made. |
| **Tile** | One small square picture. A level is made of many tiles, like a mosaic. |
| **Tile picture** | One big picture that holds many tiles side by side (a *sheet*). The editor cuts it into tiles. |
| **Script** | A text file of instructions the game reads while it runs. Ours is written in a language called Lua. |
| **Sprite** | One picture that is drawn on the screen and can move: the bean, a coin, a sword. |
| **Body** | An invisible box the game pushes around and stops at walls. A sprite follows a body. |
| **Problems tab** | A list at the bottom of the editor. When your script has a mistake, the mistake appears here. |

## Build the world (clicking)

1. **[proven]** Open the editor and click **New project** at the top of the Projects page. Click the **Name** field and type a
   name (for example `my scribble dungeon`). Under **Start with**, **Blank** (the first tile, top left, with a sheet-of-paper picture) is already picked.
2. **[proven]** Click **Make and open**. The editor opens on your new project, with nothing in it. That is right.
3. **Get Kenney's pictures** (once; keep the folders for later lessons). In your web browser open
   [Scribble Dungeons](https://kenney.nl/assets/scribble-dungeons), click **Download** and unpack the zip file. Do the same with
   [Scribble Platformer](https://kenney.nl/assets/scribble-platformer). Both are free for anyone (CC0, public domain).
   The files this lesson needs:

   | In the pack | Folder | Files |
   |---|---|---|
   | Scribble Dungeons | `Tilesheet` | `tilesheet.png` |
   | Scribble Dungeons | `PNG/Default (64px)/Characters` | `green_character.png`, `green_hand.png`, `red_character.png` |
   | Scribble Dungeons | `PNG/Default (64px)/Items` | `weapon_sword.png`, `weapon_bow.png`, `weapon_arrow.png` |
   | Scribble Platformer | `PNG/Default` | `tile_door.png`, `tile_coin.png`, `item_spear.png` |

4. **[proven]** by dragging the files onto the window; the **Import** button's file window is **[theory]**. **Import them.** Click the **Assets** view (the box icon on the left edge), then **Import**. In the window that opens, go to the first
   folder, select its files (hold ++ctrl++ and click each) and click **Open**. A small **Import** window lists them; click its **Import**
   button. Do this once for each folder of the table. (Or drag the files from your file manager onto the editor window: they are copied
   at once.) The line at the bottom of the editor says **Imported ... as assets/textures/...**. Keep the names as they are: the script
   asks for them by name.
5. **[proven]** Only now press ++ctrl+shift+p++, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the 2D tab reads the
   list of pictures once, gap G78. If a picture is missing from the list, close the project and open it again.)
6. **[proven]** In the 2D tab find **Tile picture**. Click the **Picture** box, click `assets/textures/tilesheet.png` in the list, leave **Tile size** at 64
   and click **Add tile picture**. The editor says how many tiles it cut the sheet into.
7. **[proven]** Scroll down in the 2D tab to **Dungeon**. Click the round button beside **View** for the view you want to start with: **Top-down** (already
   chosen), **Isometric** or **Side-scroller**. **Enemies per room** `2`, **Coins** `5`, **Floor tile** `1` and **Wall tile** `7` are already right
   (the cream floor and brown walls differ on purpose, in colour and in brightness). Click **Make dungeon**: the dungeon appears in the game view.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon, with its view, is kept in your project (`twod_project.json`); the script below reads it.

![Step 7: Make dungeon, the top-down dungeon in the game view](lessons-media/lesson5-b51-made.jpg)
*Step 7: Make dungeon, the top-down dungeon in the game view*

## Type the game (the Code tab)

1. **[proven]** Open the **Code** view (the `</>` icon on the left edge) and click **New script** in the **Files** list. Type `dungeon_game` in the
   **Script name** box and click **Make**. The file `scripts/dungeon_game.lua` opens, with a few starting lines in it.
2. **[proven]** Click in the text, press ++ctrl+a++ (select everything) and then **Delete**. ++ctrl+z++ brings it back.
3. **[proven]** Type the pieces below one after another into the empty file, in this order, exactly as shown: the spaces at the start of a line only make it
   easier to read, but keep them so your lines line up with the page. The pieces are parts of one script, so the game only works once the
   last piece is in. Press ++ctrl+s++ now and then to save. When you have typed them all, go to **Play it** below.

### Piece 1: what the file is

Four lines of comment say what the file is and whose pictures it uses. The words after `--` are comments. Always keep the credit line: Kenney made these pictures.

```lua
-- dungeon_game.lua: Scribble Dungeon in three views. One game for a top-down, an isometric and a side-scroller dungeon: it reads the view the
-- dungeon was made in (2D panel > Dungeon > View). Collect the 5 coins, beat the red beans with the sword, the bow or the spear (in the side view also
-- by jumping on them), and press E at the door once you have all 5 coins.
-- Credit: all pictures are Kenney's Scribble Dungeons and Scribble Platformer (https://kenney.nl, CC0, public domain).
```

### Piece 2: the paper

`twod.background(...)` paints the paper colour behind everything (red, green, blue, each from 0 to 1).

```lua
twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on
```

### Piece 3: the game's settings: tick boxes and sliders

These lines let you change the game **without touching the code**. `tune.flag` makes a **tick box**: its words in order are the setting's short name, whether it starts ticked (`true`), the label you see, and a sentence of help. `tune.number` makes a **slider**: the short name, the starting number, the smallest, the biggest, the label and the help. So `speed = tune.number("speed", 4, 1, 12, ...)` is a slider called **Walk speed** that starts at 4 and goes from 1 to 12. Here: tick boxes for the **Sword**, the **Bow**, the **Spear** and **Jump on enemies**, and sliders for **Jump strength**, **Walk speed** and **Red bean speed** (the jump ones only matter in the side view). We keep all of them in one little function, `settings()`, which hands back their values *as they are right now*. The last line calls it once, so the editor already lists the settings before you press Play. To use them, click the game's row at the top of the scene tree and look in the Inspector **[theory]**; what you choose is kept in `tuning.json`.

```lua
-- The game's settings: tick boxes and sliders in the editor (click the game's row at the top of the scene tree; the
-- Inspector shows them). Each is read where it is used, so a change shows at once; tuning.json keeps them.
local function settings()
  return {
    sword = tune.flag("weapons.sword", true, "Sword", "The hero can carry and swing the sword (key 1)."),
    bow = tune.flag("weapons.bow", true, "Bow", "The hero can shoot arrows with the bow (key 2)."),
    spear = tune.flag("weapons.spear", true, "Spear", "The hero can thrust the spear (key 3): the longest reach."),
    stomp = tune.flag("stomp", true, "Jump on enemies", "Side view: landing on a red bean's head beats it, and the hero bounces up."),
    jump = tune.number("jump", 11, 4, 20, "Jump strength", "Side view: how fast the hero leaves the ground: higher numbers jump higher."),
    speed = tune.number("speed", 4, 1, 12, "Walk speed", "How many tiles a second the hero walks."),
    chase = tune.number("enemies.speed", 1.3, 0, 5, "Red bean speed", "How many tiles a second a red bean walks towards the hero (0: they stand still)."),
  }
end
settings()                                      -- declared now, so the editor lists them before a dungeon is made
```

### Piece 4: a message while there is no dungeon

`ui.open` puts a little page on the screen: this one says what to do if you forgot to make a dungeon. It sits in a small function, `waitingNote`, that the last piece calls.

```lua
-- Until a dungeon exists (made in the 2D panel, Dungeon > Make dungeon) the screen says what to do; the game starts the moment there is one.
local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">
  No dungeon yet. Open the 2D panel (Ctrl+Shift+P, type 2D), add the tile picture, choose a View and press Make dungeon.</div></body></rml>]]) end
```

### Piece 5: one script, three views

`start(d)` runs once the dungeon exists; `d` is the dungeon, and `d.view` says how it is drawn. Three yes/no answers, `iso` and `side`, decide everything that differs: the size of a world unit on the screen (`ppu`, 32 dots on a diamond, 64 otherwise), how big the pictures are (`k`), and **`screen`**: where a point of the dungeon's flat grid is drawn. In the isometric view `screen` turns it into a place on the diamond; in the other two it is just the point itself.

```lua
local function start(d)                         -- d: the dungeon: view, start, exit, enemies, coins, walls
  local iso = d.view == "isometric"             -- the three views: "top-down", "isometric", "side-scroller"
  local side = d.view == "side-scroller"
  local ppu = iso and 32 or 64                  -- screen pixels in one world unit: the 64 pixel pictures are drawn 1 to 1
  twod.pixelsPerUnit(ppu)
  local k = iso and 1.4 or 1.0                  -- pictures are a little bigger on the diamond
```

### Piece 6: keeping track of what the game makes

The game notes every picture (`sprite`) and every body (`body`) it makes in the list `made`. The last line, `screen`, says where a point of the dungeon is drawn: on the diamond in the isometric view, as it is in the others. When you make the dungeon again with another view or seed, the game takes all of them away and builds itself again for the new dungeon; without the list the old bean would stay where the old dungeon put it.

```lua
  -- Everything this game makes is noted, so it can all be taken away when the dungeon is made again (a new view, a new seed).
  local made = { sprites = {}, bodies = {} }
  local function sprite(o) local id = twod.sprite(o); made.sprites[#made.sprites + 1] = id; return id end
  local function body(o) local id = twod.body(o); made.bodies[#made.bodies + 1] = id; return id end
  local alive = true                            -- false once taken away: a hook that is still running this frame stops at once

  -- Where a point of the dungeon's flat grid is drawn: in the isometric view on the diamond, in the others where it is.
  local function screen(p) if iso then return twod.isoScreen("dungeon", p) or p end return p end
```

### Piece 7: the pictures

`picture` loads one Kenney picture under a name. `smooth = true` blends its dots, right for hand-drawn art.

```lua
  -- Pictures: each one a 64 pixel picture. smooth = true blends its pixels, right for hand-drawn art.
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  picture("hero", "green_character.png")
  picture("hand", "green_hand.png")
  picture("enemy", "red_character.png")
  picture("sword", "weapon_sword.png")
  picture("bow", "weapon_bow.png")
  picture("spear", "item_spear.png")
  picture("arrow", "weapon_arrow.png")
  picture("coin", "tile_coin.png")
  picture("door", "tile_door.png")
```

### Piece 8: the bean, the hand and the three weapons

The hero is a **body** that cannot walk through walls. `gravity = side and 1 or 0`: gravity only in the side view; from above or on the diamond nothing falls. The picture is placed with `screen(...)`. The three weapons are a list; each has a `reach` (how far it hits) and a `width` (how wide). The bow has no reach: it shoots arrows. The line ending in `---@type integer?` carries a note for the editor's checker: `current` holds a whole number, or nothing (`nil`).

```lua
  -- The hero: a body that cannot walk through walls (gravity only in the side view) and the bean picture that follows it.
  local size = side and Vec(0.7, 1.0) or Vec(0.7, 0.7)
  local hero = body { pos = d.start, size = size, gravity = side and 1 or 0 }
  local heroSprite = sprite { atlas = "hero", pos = screen(d.start), size = Vec(0, 1.0 * k), z = 3 }
  local hand = sprite { atlas = "hand", pos = screen(d.start), size = Vec(0, 0.3 * k), z = 5 }
  local weapons = {
    { name = "Sword", atlas = "sword", size = Vec(0, 0.8 * k), reach = 1.2, width = 0.8, setting = "sword", key = "1" },
    { name = "Bow", atlas = "bow", size = Vec(0, 1.1 * k), reach = 0, setting = "bow", key = "2" },
    { name = "Spear", atlas = "spear", size = Vec(0, 1.6 * k), reach = 2.0, width = 0.6, setting = "spear", key = "3" },
  }
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)
  for i, w in ipairs(weapons) do
    w.sprite = sprite { atlas = w.atlas, pos = screen(d.start), size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == current })      -- only the weapon in hand shows
  end
```

### Piece 9: the red beans

A `for` loop does the same for every red bean the dungeon placed: two in every room.

```lua
  -- The red beans: two in every room, from the dungeon. Each is a body with a picture that follows it.
  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local b = body { pos = p, size = size, gravity = side and 1 or 0 }
    enemies[i] = { body = b, sprite = sprite { atlas = "enemy", pos = screen(p), size = Vec(0, 1.0 * k), z = 2 }, alive = true }
  end
```

### Piece 10: the coins and the door

Five coins and the door at the exit. In the side view the door is lifted a little so it stands on the floor.

```lua
  -- The coins: five, from the dungeon. The door: where the dungeon says the exit is.
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = sprite { atlas = "coin", pos = screen(p), size = Vec(0, 0.6 * k), z = 1 } } end
  local totalCoins, got = #coins, 0
  sprite { atlas = "door", pos = screen(d.exit) + Vec(0, side and 0.4 or (iso and 0.5 or 0)), size = Vec(0, 1.5 * k), z = 0 }
```

### Piece 11: the keys

**A D W S** walk (in the side view only **A** and **D**), **Space** jumps in the side view, **1 2 3** pick the sword, the bow or the spear, **J** attacks, **E** uses the door. The last words (`dpad_left`...) are the same actions on a game controller.

```lua
  -- The controls: rebindable in the game's settings.
  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.up", "Walk up", "W", "dpad_up")
  input.define("move.down", "Walk down", "S", "dpad_down")
  input.define("move.jump", "Jump", "Space", "a")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.spear", "Spear", "3")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the door", "E", "y")
```

### Piece 12: the words on the screen

A second little page: the top line (weapon, coins, red beans left), a red note line, the label above the door and Kenney's credit.

```lua
  -- The words on screen: the weapon, the coins, the beans left, a note, the label above the door, and Kenney's credit.
  local hud = ui.open([[
  <rml><head><style>
    body { width: 100%; height: 100%; font-family: Noto Sans; color: #2b2622; }
    div { display: block; }
    #top { position: absolute; top: 12dp; left: 16dp; font-size: 20dp; padding: 6dp 12dp; background-color: #f8f6f2ee; border-radius: 8dp; }
    #exit { position: absolute; left: 50%; top: 50%; width: 72px; text-align: center; font-size: 16dp; font-weight: bold; color: #2b2622; background-color: #f8f6f2ee; border-radius: 6dp; }
    #note { position: absolute; top: 56dp; left: 16dp; font-size: 22dp; font-weight: bold; color: #b02a2a; padding: 4dp 12dp; background-color: #f8f6f2ee; border-radius: 8dp; }
    #credit { position: absolute; bottom: 8dp; left: 16dp; font-size: 16dp; color: #4a443e; padding: 3dp 10dp; background-color: #f8f6f2ee; border-radius: 6dp; }
  </style></head><body>
    <div id="top"></div><div id="note"></div><div id="exit">Exit (E)</div>
    <div id="credit">Art: Kenney (kenney.nl), CC0</div>
  </body></rml>]])
```

### Piece 13: the things we remember

`facing` is which way the bean looks. `swing` times the sword. `won` becomes true at the end. `beat(e)`: a beaten red bean loses its picture and its body is parked far away. `near(a, b, r)` asks whether two points are closer than `r`. `drawnAngle` turns a direction of the flat grid into the angle a picture must turn to point that way *as drawn*: on the diamond the same direction looks different.

```lua
  local facing = Vec(1, 0)                        -- which way the hero looks
  local swing, won, hint = 0, false, 0
  local arrows = {}

  local function beat(e)                          -- a red bean is beaten: its picture goes and its body is parked far away
    e.alive = false
    twod.remove(e.sprite)
    twod.position(e.body, -100, -100)
    twod.velocity(e.body, 0, 0)
  end

  local function near(a, b, r) return (a - b):length() < r end

  -- The angle a picture turns to point along a direction of the flat grid as it is drawn (the pictures point up).
  local function drawnAngle(at, dir)
    local s = screen(at + dir) - screen(at)
    return -math.atan(s.x, s.y)
  end
```

### Piece 14: every frame: walking, jumping and choosing a weapon

`hook.Add("Tick", ...)` runs again and again; `dt` is the tiny time since the last time. The first lines read the settings (`speed` and `jump` come from their sliders). The keys make `want`, a little arrow of where the player wants to go. In the side view the sideways speed is set and the up and down speed is left to gravity, and a jump is allowed only when `twod.state(hero).ground` says the bean stands on something. Everywhere else both speeds are set. Keys 1, 2 and 3 swap to a weapon that is ticked on; if the one in your hand gets switched off, the next one that is on is picked, or none.

```lua
  hook.Add("Tick", "dungeon_game", function(dt)
    if not alive then return end
    -- Walking: the arrow keys the player holds make a little arrow, `want`; the side view only walks left and right.
    local s = settings()                        -- the editor's tick boxes and sliders, as they are now
    local speed, jump = s.speed, s.jump
    local want = Vec(0, 0)
    if input.held("move.left") then want.x = want.x - 1 end
    if input.held("move.right") then want.x = want.x + 1 end
    if not side then
      if input.held("move.down") then want.y = want.y - 1 end
      if input.held("move.up") then want.y = want.y + 1 end
    end
    if want:length() > 0 then want = want:normalized(); facing = want end
    local _, vy = twod.velocity(hero)
    if won then want = Vec(0, 0) end
    if side then
      twod.velocity(hero, want.x * speed, vy)                  -- gravity owns the up and down speed
      if twod.state(hero).ground and input.pressed("move.jump") and not won then twod.velocity(hero, want.x * speed, jump) end
    else
      twod.velocity(hero, want.x * speed, want.y * speed)
    end
    for i, x in ipairs(weapons) do if input.pressed("weapon." .. x.setting) and s[x.setting] then current = i end end
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, x in ipairs(weapons) do if s[x.setting] then current = i; break end end end
    for i, x in ipairs(weapons) do twod.set(x.sprite, { visible = i == current }) end
```

### Piece 15: attacking: the sword, the bow and the spear

J starts a swing that lasts 0.3 seconds. The bow also lets an arrow go. The spear's hand reaches out and back (`thrust`). Then the hand and the weapon are put in front of the bean, turned the way it looks; the sword's angle sweeps across during the swing. The side view draws them its own way: the sword and bow flip to face left, the spear lies flat.

```lua
    local hx, hy = twod.position(hero)
    local hp = Vec(hx, hy)
    twod.set(heroSprite, { pos = screen(hp) })
    -- Attack: the sword swings and the spear thrusts in front of the hero; the bow lets an arrow fly the way he looks.
    if current and input.pressed("weapon.attack") and swing <= 0 and not won then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = sprite { atlas = "arrow", pos = screen(hp), size = Vec(0, 0.8 * k), z = 4 }, pos = hp + facing * 0.6, dir = facing, life = 1.2 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    local w = current and weapons[current]
    -- The hand and the weapon in front of the bean, turned the way he looks.
    local thrust = (current == 3 and swing > 0) and 0.9 * math.sin(t * math.pi) or 0
    local handPos = hp + facing * (0.6 + thrust)
    twod.set(hand, { pos = screen(handPos) })
    if w and side then                          -- (no weapon switched on: an empty hand)
      local f = facing.x
      local rot = current == 1 and -f * (swing > 0 and (1.2 - 2.4 * t) or 0.6) or (current == 2 and 0 or -f * math.pi / 2)
      twod.set(w.sprite, { pos = screen(handPos + Vec(current == 3 and f * 0.8 or 0, current == 1 and 0.28 or -0.1)), rotation = rot, flip = f < 0 and current ~= 3 })
    elseif w then
      local swingAngle = (current == 1 and swing > 0) and (1.2 - 2.4 * t) or 0
      twod.set(w.sprite, { pos = screen(handPos + facing * (current == 3 and 0.8 or 0.35)), rotation = drawnAngle(hp, facing) + swingAngle })
    end
```

### Piece 16: hitting the red beans, and the arrows

For every red bean still alive: the sword or the spear hits it if it is *ahead* of the bean (`along`, how far in front) and not too far to the side (`across`); in the side view landing on its head beats it too, if **Jump on enemies** is ticked (`vy` below zero: falling), and you bounce. An arrow hits what it flies into and stops at a wall. A red bean that sees the hero (closer than 5.5) walks towards him; in the side view only sideways.

```lua
    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        local ep = Vec(ex, ey)
        twod.set(e.sprite, { pos = screen(ep) })
        -- Hit it: with the sword or the spear in front of you (along is how far ahead, across how far to the side), with an arrow,
        -- or (side view) by landing on its head.
        local along = (ex - hx) * facing.x + (ey - hy) * facing.y
        local across = math.abs((ex - hx) * facing.y - (ey - hy) * facing.x)
        if swing > 0 and w and w.reach > 0 and along > 0 and along < w.reach + 0.4 and across < w.width then beat(e)
        elseif side and s.stomp and vy < -0.5 and math.abs(ex - hx) < 0.7 and hy > ey + 0.6 and hy < ey + 1.4 then beat(e); twod.velocity(hero, want.x * speed, 8)    -- it is beaten and you bounce
        else
          for _, a in ipairs(arrows) do if near(a.pos, ep, 0.55) then beat(e); a.life = 0 end end
        end
        -- A red bean that sees the hero walks towards him.
        if e.alive then
          local _, evy = twod.velocity(e.body)
          if near(hp, ep, 5.5) and not near(hp, ep, 0.8) then
            local to = (hp - ep):normalized()
            twod.velocity(e.body, to.x * s.chase, side and evy or to.y * s.chase)
          else
            twod.velocity(e.body, 0, side and evy or 0)
          end
        end
      end
    end
    for i = #arrows, 1, -1 do
      local a = arrows[i]
      a.pos = a.pos + a.dir * 12 * dt
      a.life = a.life - dt
      if twod.tile(d.map, math.floor(a.pos.x), math.floor(a.pos.y)) == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = screen(a.pos), rotation = side and 0 or drawnAngle(a.pos, a.dir), flip = side and a.dir.x < 0 })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end
```

### Piece 17: coins, the door and the 5-coin rule, and the camera

Walking into a coin removes it and adds one to `got`. The door only opens with every coin: `missing` is how many are left; E with some missing shows a hint for 2.5 seconds, with none missing it sets `won`. The note says "Need 2 more coins", "The door is locked..." or "Level won!". The camera goes on the bean (a little above it in the side view) and the "Exit (E)" label above the door. The last lines are what `start` hands back: a little function that takes everything away again (pictures removed, bodies parked far away, the screen page closed) when the dungeon is made again.

```lua
    -- Coins: walk into one.
    for i = #coins, 1, -1 do
      if near(hp, coins[i].pos, side and 0.8 or 0.7) then twod.remove(coins[i].sprite); table.remove(coins, i); got = got + 1 end
    end
    local atExit = near(hp, d.exit, 1.2)

    local left = 0
    for _, e in ipairs(enemies) do if e.alive then left = left + 1 end end
    local keys = {}
    for _, x in ipairs(weapons) do if s[x.setting] then keys[#keys + 1] = x.key .. " " .. x.name:lower() end end
    if w then keys[#keys + 1] = "J attack" end
    if side then keys[#keys + 1] = "Space jump" end
    if side and s.stomp then keys[#keys + 1] = "land on a bean" end
    ui.text(hud, "top", (w and (w.name .. " in hand") or "No weapon") .. (#keys > 0 and (" (" .. table.concat(keys, ", ") .. ")") or "")
      .. "   coins " .. got .. "/" .. totalCoins .. "   red beans left " .. left)
    -- The door only opens with every coin: with fewer, the note says how many are missing and E shows a short hint.
    local missing = totalCoins - got
    if atExit and input.pressed("use.exit") then
      if missing <= 0 then won = true else hint = 2.5 end
    end
    if hint > 0 then hint = hint - dt end
    local note = ""
    if won then note = "Level won!  Coins " .. got .. " of " .. totalCoins
    elseif hint > 0 then note = "The door is locked: collect " .. missing .. " more coin" .. (missing == 1 and "" or "s") .. " first!"
    elseif atExit then note = missing > 0 and ("Need " .. missing .. " more coin" .. (missing == 1 and "" or "s")) or "Press E to leave" end
    ui.text(hud, "note", note)
    ui.property(hud, "note", "display", note == "" and "none" or "block")
    -- The camera follows the hero, and the "Exit (E)" label rides above the door (one world unit is `ppu` pixels).
    local cam = screen(hp) + Vec(0, side and 1 or 0)
    local door = screen(d.exit)
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (door.x - cam.x) * ppu - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(door.y + (side and 1.6 or (iso and 1.9 or 1.0)) - cam.y) * ppu - 10))
    twod.camera(cam.x, cam.y, 10)
  end)

  return function()                              -- take everything away: the dungeon was made again
    alive = false
    hook.Remove("Tick", "dungeon_game")
    for _, id in ipairs(made.sprites) do twod.remove(id) end
    for _, id in ipairs(made.bodies) do twod.position(id, -1000, -1000); twod.velocity(id, 0, 0) end   -- twod.remove can not take a body away
    ui.close(hud)
  end
end
```

### Piece 18: starting the game, and starting it again

A last little hook looks at the dungeon every frame. With none yet it shows the waiting message; the moment there is one it closes the message and calls `start(d)`. It remembers a `signature` (the view, where you start and where the door is, how many coins); when you make the dungeon again and the signature changes, it calls the old game's clean-up function and starts a new game for the new dungeon.

```lua
-- The game starts the moment a dungeon exists, and starts again whenever the dungeon changes (the 2D panel's Make dungeon with another View).
local cleanup, signature
local function sign(d) return d.view .. ":" .. d.start.x .. "," .. d.start.y .. ":" .. d.exit.x .. "," .. d.exit.y .. ":" .. #d.coins end
hook.Add("Tick", "dungeon_wait", function()
  local d = twod.dungeon("dungeon")
  if not d and not waiting and not signature then waiting = waitingNote() end  -- no dungeon yet: say what to do
  if not d or sign(d) == signature then return end
  if cleanup then cleanup() end
  if waiting then ui.close(waiting); waiting = nil end
  signature = sign(d)
  cleanup = start(d)
end)
```

## Play it

1. **[proven]** Press **Play**. If the game's title menu shows, choose **Play** on it (or press **Enter**). The bean appears in the first room, drawn the way you chose, with the top line and the credit on the screen.
2. **[proven]** Walk with **A D W S** (or **A D** and **Space** in the side view). Press **1**, **2**, **3** for the sword, the bow and the spear, **J** to attack. Beat red beans, collect the five coins.
3. **[proven]** Walk to the door. With fewer than five coins the label says "Need N more coins" and **E** shows the red hint; with all five, **E** shows "Level won!".
4. **[proven]** Try the other views: change **View** in the Dungeon section, **Make dungeon**, **Save**, **Play** again.

![Top-down: all five coins, E at the door](lessons-media/lesson5-b51-won-topdown.jpg)
*Top-down: all five coins, E at the door*

![Step 4: Isometric picked, Make dungeon again](lessons-media/lesson5-b51-change-view.jpg)
*Step 4: Isometric picked, Make dungeon again*

![Isometric: E at the door without the coins](lessons-media/lesson5-b51-locked-iso.jpg)
*Isometric: E at the door without the coins*

![Isometric: won](lessons-media/lesson5-b51-won-iso.jpg)
*Isometric: won*

![Side view: won (the test put the hero at the coins and the door)](lessons-media/lesson5-b51-won-side.jpg)
*Side view: won (the test put the hero at the coins and the door)*

## What it looks like (headless, frame-locked)

A test script <!-- tools/lessons/check_dungeon_game.py --> runs the kit in all three views, headless, with input tapes (keys played in game frames, so a busy computer changes nothing), and fails when a run reports an error. The door and jump pictures start the bean beside the door or above a red bean (one line of the script is changed in the temporary copy; the kit is not changed) so a tape can reach them. Looked at on 2026-11-25:

![top-down: the green bean in a cream room with the sword in hand, red beans in the next rooms; `Sword in hand` and `coins 0/5` on the top line, Kenney's credit bottom left](lessons-media/lesson5-topdown-1.jpg)
*top-down: the green bean in a cream room with the sword in hand, red beans in the next rooms; `Sword in hand` and `coins 0/5` on the top line, Kenney's credit bottom left*

![top-down, spear in hand (3, then J): the spear lies long and thin in front of the bean, thrust out](lessons-media/lesson5-topdown-2.jpg)
*top-down, spear in hand (3, then J): the spear lies long and thin in front of the bean, thrust out*

![top-down, bean beside the door, no coins, E: the red note says `The door is locked: collect 5 more coins first!` and the door's label reads `Exit (E)`](lessons-media/lesson5-topdown-3.jpg)
*top-down, bean beside the door, no coins, E: the red note says `The door is locked: collect 5 more coins first!` and the door's label reads `Exit (E)`*

![top-down, bean beside the door, all five coins counted, E: `Level won! Coins 5 of 5`](lessons-media/lesson5-topdown-4.jpg)
*top-down, bean beside the door, all five coins counted, E: `Level won! Coins 5 of 5`*

![isometric: the same game on diamonds; the bean in a diamond room with a sword, red beans in the others](lessons-media/lesson5-iso-1.jpg)
*isometric: the same game on diamonds; the bean in a diamond room with a sword, red beans in the others*

![isometric, spear thrust along the diagonal](lessons-media/lesson5-iso-2.jpg)
*isometric, spear thrust along the diagonal*

![isometric, the door locked: the same red note with the door on its diamond](lessons-media/lesson5-iso-3.jpg)
*isometric, the door locked: the same red note with the door on its diamond*

![isometric, `Level won! Coins 5 of 5`](lessons-media/lesson5-iso-4.jpg)
*isometric, `Level won! Coins 5 of 5`*

![side-scroller: the bean stands on the floor of the first chamber with the sword, a coin floats above, and the top line adds `Space jump, land on a bean`](lessons-media/lesson5-side-1.jpg)
*side-scroller: the bean stands on the floor of the first chamber with the sword, a coin floats above, and the top line adds `Space jump, land on a bean`*

![side-scroller, bow in hand and J: an arrow flies ahead of the bean](lessons-media/lesson5-side-2.jpg)
*side-scroller, bow in hand and J: an arrow flies ahead of the bean*

![side-scroller, spear thrust flat in front of the bean](lessons-media/lesson5-side-3.jpg)
*side-scroller, spear thrust flat in front of the bean*

![side-scroller jump-kill, before: the bean is in the air above the red beans; `red beans left 18`](lessons-media/lesson5-side-4.jpg)
*side-scroller jump-kill, before: the bean is in the air above the red beans; `red beans left 18`*

![side-scroller jump-kill, after: the bean has landed on a red bean's head; `red beans left 17`](lessons-media/lesson5-side-5.jpg)
*side-scroller jump-kill, after: the bean has landed on a red bean's head; `red beans left 17`*

![side-scroller, at the door with all five coins, E: `Level won! Coins 5 of 5`](lessons-media/lesson5-side-6.jpg)
*side-scroller, at the door with all five coins, E: `Level won! Coins 5 of 5`*

## Make a mistake on purpose, and fix it

Programmers make small mistakes all the time. Reading the message is a skill, so let us make one on purpose.

1. **[proven]** In the **Code** view find the line that starts `if input.held("move.left") then`. Change `held` into `helld` (one letter too many).
   Press ++ctrl+s++ to save.
2. **[proven]** Press **Play**. The bean no longer answers to the keys. (The view stops following it too, so it may even be off the screen.)
3. **[proven]** Click the **Problems** tab at the bottom. A red entry appears: the **file** (`dungeon_game.lua`), a **line number** and the message
   `attempt to call a nil value (field 'helld')`. In plain words: "you asked the game to do `helld`, and there is no such thing." Above it, a
   yellow row from the editor's checker says the same, more kindly: `input.helld is not an engine function; did you mean input.held?`
4. **Click the yellow row.** The editor jumps to that line. Compare the word in the message with the word on the line: it is the word
   you typed, `helld`. Take the extra *l* away so it reads `held`, press ++ctrl+s++. No new red entry appears and the bean walks again (the old entry can stay in the list).

The same message shape (`attempt to call a nil value (field 'xxx')`) always means: *the name xxx is spelled wrong or does not exist.*

## Add a sound

**Needs the build after batch 52** (older builds can not play a project's own sound file, gap G89). **[theory]** by mouse; checked without
the editor <!-- tools/lessons/check_series1_import.py --sound -->.

1. Download Kenney's [RPG Audio](https://kenney.nl/assets/rpg-audio) pack (free, CC0) and unpack it.
2. Drag `handleCoins.ogg` (in the pack's `Audio` folder) onto the editor window, or use **Assets > Import**. The bottom line says it landed in
   `assets/sounds/handleCoins.ogg`.
3. In the **Code** view find the line that ends in `got = got + 1 end` (the coins) and add one line of code inside it, so it ends in
   `got = got + 1; audio.play("assets/sounds/handleCoins.ogg") end`. Press ++ctrl+s++.
4. Press **Play** and walk into a coin: it clinks.
5. Say whose sound it is: change `Art: Kenney (kenney.nl), CC0` in the screen's words to `Art and sounds: Kenney (kenney.nl), CC0`.

The 2D kits in **New project** come with more of Kenney's sounds wired in (steps, sword, bow, hits, the door): open one and look for `sfx(`.

## What you have

The whole game as one script of about 270 lines and a dungeon made in the 2D panel, playable in three views. Keep the project: [Lesson 6](lesson-6-send-to-a-friend.md) sends it to a friend. **[proven]** for the script, in the check run.

## What is not there yet (so you are not surprised)

- The view is chosen when the dungeon is made (the panel's **View**), not in the game: switching means **Make dungeon** again. A key that changes the view while you play would need the three dungeons side by side in the project (not built).
- The red beans only chase and never hurt you, and there is no health: a game with damage is a later lesson.
- Painting walls by hand into the generated dungeon from the editor is still missing (gap in [the gaps list](../lessons/EDITOR-GAPS.md)).

## The whole script

This is the finished file, the kit's script, loading the pictures from `assets/textures/`, where Import puts them. It is only here so you can compare yours with it.

```lua
-- dungeon_game.lua: Scribble Dungeon in three views. One game for a top-down, an isometric and a side-scroller dungeon: it reads the view the
-- dungeon was made in (2D panel > Dungeon > View). Collect the 5 coins, beat the red beans with the sword, the bow or the spear (in the side view also
-- by jumping on them), and press E at the door once you have all 5 coins.
-- Credit: all pictures are Kenney's Scribble Dungeons and Scribble Platformer (https://kenney.nl, CC0, public domain).

twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on

-- The game's settings: tick boxes and sliders in the editor (click the game's row at the top of the scene tree; the
-- Inspector shows them). Each is read where it is used, so a change shows at once; tuning.json keeps them.
local function settings()
  return {
    sword = tune.flag("weapons.sword", true, "Sword", "The hero can carry and swing the sword (key 1)."),
    bow = tune.flag("weapons.bow", true, "Bow", "The hero can shoot arrows with the bow (key 2)."),
    spear = tune.flag("weapons.spear", true, "Spear", "The hero can thrust the spear (key 3): the longest reach."),
    stomp = tune.flag("stomp", true, "Jump on enemies", "Side view: landing on a red bean's head beats it, and the hero bounces up."),
    jump = tune.number("jump", 11, 4, 20, "Jump strength", "Side view: how fast the hero leaves the ground: higher numbers jump higher."),
    speed = tune.number("speed", 4, 1, 12, "Walk speed", "How many tiles a second the hero walks."),
    chase = tune.number("enemies.speed", 1.3, 0, 5, "Red bean speed", "How many tiles a second a red bean walks towards the hero (0: they stand still)."),
  }
end
settings()                                      -- declared now, so the editor lists them before a dungeon is made

-- Until a dungeon exists (made in the 2D panel, Dungeon > Make dungeon) the screen says what to do; the game starts the moment there is one.
local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">
  No dungeon yet. Open the 2D panel (Ctrl+Shift+P, type 2D), add the tile picture, choose a View and press Make dungeon.</div></body></rml>]]) end

local function start(d)                         -- d: the dungeon: view, start, exit, enemies, coins, walls
  local iso = d.view == "isometric"             -- the three views: "top-down", "isometric", "side-scroller"
  local side = d.view == "side-scroller"
  local ppu = iso and 32 or 64                  -- screen pixels in one world unit: the 64 pixel pictures are drawn 1 to 1
  twod.pixelsPerUnit(ppu)
  local k = iso and 1.4 or 1.0                  -- pictures are a little bigger on the diamond

  -- Everything this game makes is noted, so it can all be taken away when the dungeon is made again (a new view, a new seed).
  local made = { sprites = {}, bodies = {} }
  local function sprite(o) local id = twod.sprite(o); made.sprites[#made.sprites + 1] = id; return id end
  local function body(o) local id = twod.body(o); made.bodies[#made.bodies + 1] = id; return id end
  local alive = true                            -- false once taken away: a hook that is still running this frame stops at once

  -- Where a point of the dungeon's flat grid is drawn: in the isometric view on the diamond, in the others where it is.
  local function screen(p) if iso then return twod.isoScreen("dungeon", p) or p end return p end

  -- Pictures: each one a 64 pixel picture. smooth = true blends its pixels, right for hand-drawn art.
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  picture("hero", "green_character.png")
  picture("hand", "green_hand.png")
  picture("enemy", "red_character.png")
  picture("sword", "weapon_sword.png")
  picture("bow", "weapon_bow.png")
  picture("spear", "item_spear.png")
  picture("arrow", "weapon_arrow.png")
  picture("coin", "tile_coin.png")
  picture("door", "tile_door.png")

  -- The hero: a body that cannot walk through walls (gravity only in the side view) and the bean picture that follows it.
  local size = side and Vec(0.7, 1.0) or Vec(0.7, 0.7)
  local hero = body { pos = d.start, size = size, gravity = side and 1 or 0 }
  local heroSprite = sprite { atlas = "hero", pos = screen(d.start), size = Vec(0, 1.0 * k), z = 3 }
  local hand = sprite { atlas = "hand", pos = screen(d.start), size = Vec(0, 0.3 * k), z = 5 }
  local weapons = {
    { name = "Sword", atlas = "sword", size = Vec(0, 0.8 * k), reach = 1.2, width = 0.8, setting = "sword", key = "1" },
    { name = "Bow", atlas = "bow", size = Vec(0, 1.1 * k), reach = 0, setting = "bow", key = "2" },
    { name = "Spear", atlas = "spear", size = Vec(0, 1.6 * k), reach = 2.0, width = 0.6, setting = "spear", key = "3" },
  }
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)
  for i, w in ipairs(weapons) do
    w.sprite = sprite { atlas = w.atlas, pos = screen(d.start), size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == current })      -- only the weapon in hand shows
  end

  -- The red beans: two in every room, from the dungeon. Each is a body with a picture that follows it.
  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local b = body { pos = p, size = size, gravity = side and 1 or 0 }
    enemies[i] = { body = b, sprite = sprite { atlas = "enemy", pos = screen(p), size = Vec(0, 1.0 * k), z = 2 }, alive = true }
  end

  -- The coins: five, from the dungeon. The door: where the dungeon says the exit is.
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = sprite { atlas = "coin", pos = screen(p), size = Vec(0, 0.6 * k), z = 1 } } end
  local totalCoins, got = #coins, 0
  sprite { atlas = "door", pos = screen(d.exit) + Vec(0, side and 0.4 or (iso and 0.5 or 0)), size = Vec(0, 1.5 * k), z = 0 }

  -- The controls: rebindable in the game's settings.
  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.up", "Walk up", "W", "dpad_up")
  input.define("move.down", "Walk down", "S", "dpad_down")
  input.define("move.jump", "Jump", "Space", "a")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.spear", "Spear", "3")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the door", "E", "y")

  -- The words on screen: the weapon, the coins, the beans left, a note, the label above the door, and Kenney's credit.
  local hud = ui.open([[
  <rml><head><style>
    body { width: 100%; height: 100%; font-family: Noto Sans; color: #2b2622; }
    div { display: block; }
    #top { position: absolute; top: 12dp; left: 16dp; font-size: 20dp; padding: 6dp 12dp; background-color: #f8f6f2ee; border-radius: 8dp; }
    #exit { position: absolute; left: 50%; top: 50%; width: 72px; text-align: center; font-size: 16dp; font-weight: bold; color: #2b2622; background-color: #f8f6f2ee; border-radius: 6dp; }
    #note { position: absolute; top: 56dp; left: 16dp; font-size: 22dp; font-weight: bold; color: #b02a2a; padding: 4dp 12dp; background-color: #f8f6f2ee; border-radius: 8dp; }
    #credit { position: absolute; bottom: 8dp; left: 16dp; font-size: 16dp; color: #4a443e; padding: 3dp 10dp; background-color: #f8f6f2ee; border-radius: 6dp; }
  </style></head><body>
    <div id="top"></div><div id="note"></div><div id="exit">Exit (E)</div>
    <div id="credit">Art: Kenney (kenney.nl), CC0</div>
  </body></rml>]])

  local facing = Vec(1, 0)                        -- which way the hero looks
  local swing, won, hint = 0, false, 0
  local arrows = {}

  local function beat(e)                          -- a red bean is beaten: its picture goes and its body is parked far away
    e.alive = false
    twod.remove(e.sprite)
    twod.position(e.body, -100, -100)
    twod.velocity(e.body, 0, 0)
  end

  local function near(a, b, r) return (a - b):length() < r end

  -- The angle a picture turns to point along a direction of the flat grid as it is drawn (the pictures point up).
  local function drawnAngle(at, dir)
    local s = screen(at + dir) - screen(at)
    return -math.atan(s.x, s.y)
  end

  hook.Add("Tick", "dungeon_game", function(dt)
    if not alive then return end
    -- Walking: the arrow keys the player holds make a little arrow, `want`; the side view only walks left and right.
    local s = settings()                        -- the editor's tick boxes and sliders, as they are now
    local speed, jump = s.speed, s.jump
    local want = Vec(0, 0)
    if input.held("move.left") then want.x = want.x - 1 end
    if input.held("move.right") then want.x = want.x + 1 end
    if not side then
      if input.held("move.down") then want.y = want.y - 1 end
      if input.held("move.up") then want.y = want.y + 1 end
    end
    if want:length() > 0 then want = want:normalized(); facing = want end
    local _, vy = twod.velocity(hero)
    if won then want = Vec(0, 0) end
    if side then
      twod.velocity(hero, want.x * speed, vy)                  -- gravity owns the up and down speed
      if twod.state(hero).ground and input.pressed("move.jump") and not won then twod.velocity(hero, want.x * speed, jump) end
    else
      twod.velocity(hero, want.x * speed, want.y * speed)
    end
    for i, x in ipairs(weapons) do if input.pressed("weapon." .. x.setting) and s[x.setting] then current = i end end
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, x in ipairs(weapons) do if s[x.setting] then current = i; break end end end
    for i, x in ipairs(weapons) do twod.set(x.sprite, { visible = i == current }) end

    local hx, hy = twod.position(hero)
    local hp = Vec(hx, hy)
    twod.set(heroSprite, { pos = screen(hp) })
    -- Attack: the sword swings and the spear thrusts in front of the hero; the bow lets an arrow fly the way he looks.
    if current and input.pressed("weapon.attack") and swing <= 0 and not won then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = sprite { atlas = "arrow", pos = screen(hp), size = Vec(0, 0.8 * k), z = 4 }, pos = hp + facing * 0.6, dir = facing, life = 1.2 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    local w = current and weapons[current]
    -- The hand and the weapon in front of the bean, turned the way he looks.
    local thrust = (current == 3 and swing > 0) and 0.9 * math.sin(t * math.pi) or 0
    local handPos = hp + facing * (0.6 + thrust)
    twod.set(hand, { pos = screen(handPos) })
    if w and side then                          -- (no weapon switched on: an empty hand)
      local f = facing.x
      local rot = current == 1 and -f * (swing > 0 and (1.2 - 2.4 * t) or 0.6) or (current == 2 and 0 or -f * math.pi / 2)
      twod.set(w.sprite, { pos = screen(handPos + Vec(current == 3 and f * 0.8 or 0, current == 1 and 0.28 or -0.1)), rotation = rot, flip = f < 0 and current ~= 3 })
    elseif w then
      local swingAngle = (current == 1 and swing > 0) and (1.2 - 2.4 * t) or 0
      twod.set(w.sprite, { pos = screen(handPos + facing * (current == 3 and 0.8 or 0.35)), rotation = drawnAngle(hp, facing) + swingAngle })
    end

    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        local ep = Vec(ex, ey)
        twod.set(e.sprite, { pos = screen(ep) })
        -- Hit it: with the sword or the spear in front of you (along is how far ahead, across how far to the side), with an arrow,
        -- or (side view) by landing on its head.
        local along = (ex - hx) * facing.x + (ey - hy) * facing.y
        local across = math.abs((ex - hx) * facing.y - (ey - hy) * facing.x)
        if swing > 0 and w and w.reach > 0 and along > 0 and along < w.reach + 0.4 and across < w.width then beat(e)
        elseif side and s.stomp and vy < -0.5 and math.abs(ex - hx) < 0.7 and hy > ey + 0.6 and hy < ey + 1.4 then beat(e); twod.velocity(hero, want.x * speed, 8)    -- it is beaten and you bounce
        else
          for _, a in ipairs(arrows) do if near(a.pos, ep, 0.55) then beat(e); a.life = 0 end end
        end
        -- A red bean that sees the hero walks towards him.
        if e.alive then
          local _, evy = twod.velocity(e.body)
          if near(hp, ep, 5.5) and not near(hp, ep, 0.8) then
            local to = (hp - ep):normalized()
            twod.velocity(e.body, to.x * s.chase, side and evy or to.y * s.chase)
          else
            twod.velocity(e.body, 0, side and evy or 0)
          end
        end
      end
    end
    for i = #arrows, 1, -1 do
      local a = arrows[i]
      a.pos = a.pos + a.dir * 12 * dt
      a.life = a.life - dt
      if twod.tile(d.map, math.floor(a.pos.x), math.floor(a.pos.y)) == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = screen(a.pos), rotation = side and 0 or drawnAngle(a.pos, a.dir), flip = side and a.dir.x < 0 })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end

    -- Coins: walk into one.
    for i = #coins, 1, -1 do
      if near(hp, coins[i].pos, side and 0.8 or 0.7) then twod.remove(coins[i].sprite); table.remove(coins, i); got = got + 1 end
    end
    local atExit = near(hp, d.exit, 1.2)

    local left = 0
    for _, e in ipairs(enemies) do if e.alive then left = left + 1 end end
    local keys = {}
    for _, x in ipairs(weapons) do if s[x.setting] then keys[#keys + 1] = x.key .. " " .. x.name:lower() end end
    if w then keys[#keys + 1] = "J attack" end
    if side then keys[#keys + 1] = "Space jump" end
    if side and s.stomp then keys[#keys + 1] = "land on a bean" end
    ui.text(hud, "top", (w and (w.name .. " in hand") or "No weapon") .. (#keys > 0 and (" (" .. table.concat(keys, ", ") .. ")") or "")
      .. "   coins " .. got .. "/" .. totalCoins .. "   red beans left " .. left)
    -- The door only opens with every coin: with fewer, the note says how many are missing and E shows a short hint.
    local missing = totalCoins - got
    if atExit and input.pressed("use.exit") then
      if missing <= 0 then won = true else hint = 2.5 end
    end
    if hint > 0 then hint = hint - dt end
    local note = ""
    if won then note = "Level won!  Coins " .. got .. " of " .. totalCoins
    elseif hint > 0 then note = "The door is locked: collect " .. missing .. " more coin" .. (missing == 1 and "" or "s") .. " first!"
    elseif atExit then note = missing > 0 and ("Need " .. missing .. " more coin" .. (missing == 1 and "" or "s")) or "Press E to leave" end
    ui.text(hud, "note", note)
    ui.property(hud, "note", "display", note == "" and "none" or "block")
    -- The camera follows the hero, and the "Exit (E)" label rides above the door (one world unit is `ppu` pixels).
    local cam = screen(hp) + Vec(0, side and 1 or 0)
    local door = screen(d.exit)
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (door.x - cam.x) * ppu - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(door.y + (side and 1.6 or (iso and 1.9 or 1.0)) - cam.y) * ppu - 10))
    twod.camera(cam.x, cam.y, 10)
  end)

  return function()                              -- take everything away: the dungeon was made again
    alive = false
    hook.Remove("Tick", "dungeon_game")
    for _, id in ipairs(made.sprites) do twod.remove(id) end
    for _, id in ipairs(made.bodies) do twod.position(id, -1000, -1000); twod.velocity(id, 0, 0) end   -- twod.remove can not take a body away
    ui.close(hud)
  end
end

-- The game starts the moment a dungeon exists, and starts again whenever the dungeon changes (the 2D panel's Make dungeon with another View).
local cleanup, signature
local function sign(d) return d.view .. ":" .. d.start.x .. "," .. d.start.y .. ":" .. d.exit.x .. "," .. d.exit.y .. ":" .. #d.coins end
hook.Add("Tick", "dungeon_wait", function()
  local d = twod.dungeon("dungeon")
  if not d and not waiting and not signature then waiting = waitingNote() end  -- no dungeon yet: say what to do
  if not d or sign(d) == signature then return end
  if cleanup then cleanup() end
  if waiting then ui.close(waiting); waiting = nil end
  signature = sign(d)
  cleanup = start(d)
end)
```
