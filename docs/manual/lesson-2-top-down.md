# Lesson 2: a dungeon seen from above (2D top-down)

You make a small dungeon game seen from above, like a map. A green bean walks through rooms, picks up **5 coins**, beats red
beans with a **sword** or a **bow**, and presses ++e++ at the door. The door only opens when you have all 5 coins.
The art is Kenney's *Scribble Dungeons* (CC0). The game shows the credit on screen: "Art: Kenney (kenney.nl), CC0".

You start from a **Blank** project, import Kenney's pictures and type the whole script yourself. The finished game is the same as the
**2D top-down dungeon** kit in **New project**.

**Needs build b48 or newer** (older builds have no **New script** button and do not find imported pictures).

> [!NOTE]
> Clicked and typed by a test inside the editor (not with a physical mouse) on build 48 on 2026-11-25: every typed line matched the page, the hero was walked through all five coins (a program held the keys, steering by where the hero stood), the locked door and "Level won!" were seen, and a click on the Problems row jumped to the line with the mistake. One line changed after that run: `local current = 1` got its checker note (the run showed a yellow warning there); checked with lua-language-server 3.19 (no warnings) and headless, not retyped by mouse. Steps marked **[proven]** were done by that run and its pictures were looked at; the rest is **[theory]**
> (see [proof tags](../lessons/feel/proof-tags.md)). The game was also run and looked at without the editor:
> the finished script ran headless on a made dungeon: the bean walks, the sword and bow differ, E at the door with fewer coins shows "The door is locked", with 5 of 5 it shows "Level won!" (pictures in the proof folder, 2026-11-25). Those runs were of the script before the settings were added; the script with the settings ran again headless for 150 frames at their starting values with no error. Moving the sliders and boxes has not been tried.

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
   name (for example `my dungeon from above`). Under **Start with**, **Blank** (the first tile, top left, with a sheet-of-paper picture) is already picked.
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
   | Scribble Platformer | `PNG/Default` | `tile_door.png` |

4. **[proven]** by dragging the files onto the window; the **Import** button's file window is **[theory]**. **Import them.** Click the **Assets** view (the box icon on the left edge), then **Import**. In the window that opens, go to the first
   folder, select its files (hold ++ctrl++ and click each) and click **Open**. A small **Import** window lists them; click its **Import**
   button. Do this once for each folder of the table. (Or drag the files from your file manager onto the editor window: they are copied
   at once.) The line at the bottom of the editor says **Imported ... as assets/textures/...**. Keep the names as they are: the script
   asks for them by name.
5. **[proven]** Only now press ++ctrl+shift+p++, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the 2D tab reads the
   list of pictures once, gap G78. If a picture is missing from the list, close the project and open it again.)
6. **[proven]** In the 2D tab find **Tile picture**. Click the **Picture** box, click `assets/textures/tilesheet.png` in the list, leave **Tile size** at 64
   and click **Add tile picture**. The editor says how many tiles it cut the sheet into.
7. **[proven]** Scroll down in the 2D tab to **Dungeon**. **View** is already **Top-down**, and **Floor tile** `1` and **Wall tile** `7` are already
   the pale cream floor and the brown plank wall (the two colour boxes under them show the colours): leave them as they are. Walls and floor
   differ on purpose, in colour and in brightness. Click **Make dungeon**. The dungeon appears in the game view at once. The same **Seed**
   always makes the same dungeon; **New seed** makes another.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon is kept in your project (`twod_project.json`); the script below reads it.

![Step 4: the pictures dropped on the window; the bottom line says where they went](lessons-media/lesson2-b48-dropped.jpg)
*Step 4: the pictures dropped on the window; the bottom line says where they went*

![Step 6: the picture list](lessons-media/lesson2-b48-picture-list.jpg)
*Step 6: the picture list*

![Step 7: Make dungeon, the dungeon in the game view](lessons-media/lesson2-b48-made.jpg)
*Step 7: Make dungeon, the dungeon in the game view*

## Type the game (the Code tab)

1. **[proven]** Open the **Code** view (the `</>` icon on the left edge) and click **New script** in the **Files** list. Type `dungeon_game` in the
   **Script name** box and click **Make**. The file `scripts/dungeon_game.lua` opens, with a few starting lines in it.
2. **[proven]** Click in the text, press ++ctrl+a++ (select everything) and then **Delete**. ++ctrl+z++ brings it back.
3. **[proven]** Type the pieces below one after another into the empty file, in this order, exactly as shown: the spaces at the start of a line only make it
   easier to read, but keep them so your lines line up with the page. The pieces are parts of one script, so the game only works once the
   last piece is in. Press ++ctrl+s++ now and then to save. When you have typed them all, go to **Play it** below.

### Piece 1: what the file is

Three lines of comment at the very top say what the file is and whose pictures it uses. A line that starts with `--` is a *comment*: words for people, the game skips it. Always keep the credit line: Kenney made these pictures.

```lua
-- dungeon_game.lua: the top-down Scribble Dungeon. Collect the coins, beat the red beans with the sword or the bow, press E at the exit.
-- Credit: all pictures are Kenney's Scribble Dungeons and Scribble Platformer (https://kenney.nl, CC0, public domain).
```

### Piece 2: the settings

Two lines at the very top. `twod.pixelsPerUnit(64)` says: one tile is 64 dots on the screen, which is the size of Kenney's pictures, so they are drawn sharp and not stretched. `twod.background(...)` paints the paper colour behind everything (the three numbers are red, green and blue, from 0 to 1).

```lua
twod.pixelsPerUnit(64)                          -- one tile is 64 screen pixels: the 64 pixel pictures are drawn 1 to 1
twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on
```

### Piece 3: the game's settings: tick boxes and sliders

These lines let you change the game **without touching the code**. `tune.flag` makes a **tick box**: its words in order are the setting's short name, whether it starts ticked (`true`), the label you see, and a sentence of help. `tune.number` makes a **slider**: the short name, the starting number, the smallest, the biggest, the label and the help. So `speed = tune.number("speed", 4, 1, 12, ...)` is a slider called **Walk speed** that starts at 4 and goes from 1 to 12. Here: tick boxes for the **Sword** and the **Bow**, and sliders for **Walk speed** and **Red bean speed**. We keep all of them in one little function, `settings()`, which hands back their values *as they are right now*. The last line calls it once, so the editor already lists the settings before you press Play. To use them, click the game's row at the top of the scene tree and look in the Inspector **[theory]**; what you choose is kept in `tuning.json`.

```lua
-- The game's settings: tick boxes and sliders in the editor (click the game's row at the top of the scene tree; the
-- Inspector shows them). Each is read where it is used, so a change shows at once; tuning.json keeps them.
local function settings()
  return {
    sword = tune.flag("weapons.sword", true, "Sword", "The hero can carry and swing the sword (key 1)."),
    bow = tune.flag("weapons.bow", true, "Bow", "The hero can shoot arrows with the bow (key 2)."),
    speed = tune.number("speed", 4, 1, 12, "Walk speed", "How many tiles a second the hero walks."),
    chase = tune.number("enemies.speed", 1.4, 0, 5, "Red bean speed", "How many tiles a second a red bean walks towards the hero (0: they stand still)."),
  }
end
settings()                                      -- declared now, so the editor lists them before a dungeon is made
```

### Piece 4: a message while there is no dungeon

`ui.open` puts a little page on the screen. This one says what to do when you forgot to make a dungeon. We wrap it in a small function, `waitingNote`, so the page only appears when the last piece calls it: not behind a title menu in a game you send to a friend. The lines between `<style>` and `</style>` say where the words sit and how big they are. The words after `--` are comments.

```lua
-- Until a dungeon exists (made in the 2D panel, Dungeon > Make dungeon) the screen says what to do; the game starts the moment there is one.
local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #2b2622; }
  div { display: block; }
  #todo { position: absolute; top: 35%; left: 10%; width: 80%; font-size: 24dp; text-align: center; }
</style></head><body>
  <div id="todo">No dungeon yet. In the 2D tab at the bottom of the editor (or View > Panels > 2D): pick assets/textures/tilesheet.png
  as the tile picture, press Add tile picture, then Make dungeon.</div>
</body></rml>]]) end
```

### Piece 5: the pictures

`local function start(d)` opens a block of instructions that runs once the dungeon exists. `d` is the dungeon: where you start, the enemies, the coins, the exit. `picture` is a little helper of ours that loads one Kenney picture under a name. `smooth = true` blends the dots, which is right for hand-drawn art.

```lua
local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls

  -- Pictures: each one a 64 pixel picture. smooth = true blends its pixels, right for hand-drawn art.
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  picture("hero", "green_character.png")
  picture("hand", "green_hand.png")
  picture("enemy", "red_character.png")
  picture("sword", "weapon_sword.png")
  picture("bow", "weapon_bow.png")
  picture("arrow", "weapon_arrow.png")
```

### Piece 6: the bean, the hand and the weapons

A **body** is the invisible box that cannot walk through walls. `gravity = 0` because we look from above, so nothing falls. A **sprite** is the picture; `body = hero` glues it to the body. The hand and the weapons are separate pictures we move ourselves. `visible = i == 1` hides every weapon except the first. The line ending in `---@type integer?` carries a note for the editor's checker: `current` holds a whole number, or nothing (`nil`).

```lua
  -- The hero: a body that cannot walk through walls (no gravity: we look from above) and the bean picture that follows it.
  local hero = twod.body { pos = d.start, size = Vec(0.7, 0.7), gravity = 0 }
  twod.sprite { atlas = "hero", body = hero, size = Vec(0, 1.0), z = 3 }
  local hand = twod.sprite { atlas = "hand", pos = d.start, size = Vec(0, 0.3), z = 5 }
  local weapons = { { name = "Sword", atlas = "sword", size = Vec(0, 0.8), setting = "sword", key = "1" },
                   { name = "Bow", atlas = "bow", size = Vec(0, 1.1), setting = "bow", key = "2" } }
  for i, w in ipairs(weapons) do
    w.sprite = twod.sprite { atlas = w.atlas, pos = d.start, size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == 1 })      -- only the weapon in hand shows
  end
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)
```

### Piece 7: the red beans

A `for` loop does the same thing for every item of a list. Here it makes one body and one sprite for every red bean the dungeon placed (two in every room).

```lua
  -- The red beans: two in every room, from the dungeon. Each is a body with a picture that follows it.
  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local body = twod.body { pos = p, size = Vec(0.7, 0.7), gravity = 0 }
    enemies[i] = { body = body, sprite = twod.sprite { atlas = "enemy", body = body, size = Vec(0, 1.0), z = 2 }, alive = true }
  end
```

### Piece 8: the coins and the door

Five coins, each one a picture from the tile sheet (picture number 116). `got` counts the ones you picked up. The door is one picture at the exit.

```lua
  -- The coins: five, from the dungeon. The yellow coin is cell 116 of Kenney's tile sheet (the project's tile picture "tiles").
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = twod.sprite { atlas = "tiles", frame = 116, pos = p, size = Vec(0.7, 0.7), z = 1 } } end
  local totalCoins, got = #coins, 0

  -- The exit: Kenney's door.
  picture("door", "tile_door.png")
  twod.sprite { atlas = "door", pos = d.exit, size = Vec(0, 1.5), z = 1 }
```

### Piece 9: the keys

`input.define` gives an action a name and a key: **A D W S** walk, **1** the sword, **2** the bow, **J** attacks, **E** uses the door. The last words (`dpad_left`...) are the same actions on a game controller. People can change them later in the game's settings.

```lua
  -- The controls: rebindable in the game's settings.
  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.up", "Walk up", "W", "dpad_up")
  input.define("move.down", "Walk down", "S", "dpad_down")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the exit", "E", "y")
```

### Piece 10: the words on the screen

A second little page: the top line (weapon, coins, red beans left), a red note line, the label above the door, and Kenney's credit at the bottom. The `#top`, `#note`... parts say where each one sits and how it looks.

```lua
  -- The words on screen: the weapon, the coins, the beans left, and Kenney's credit.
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

### Piece 11: the things we remember

`facing` remembers which way the bean looks. `swing` is a little timer for the sword. `won` becomes true at the end. `beat(e)` is a tiny helper: a beaten red bean loses its picture and its body is parked far away. `near(a, b, r)` answers: are these two points closer than `r`? (The walking speed is not here: it comes from its slider, every frame.)

```lua
  local facing = Vec(1, 0)                        -- which way the hero looks
  local swing, won, hint = 0, false, 0
  local arrows = {}

  local function beat(e)                          -- a red bean is beaten: its picture goes and its body is parked far away
    e.alive = false
    twod.remove(e.sprite)
    twod.position(e.body, -100, -100)
  end

  local function near(a, b, r) return (a - b):length() < r end
```

### Piece 12: every frame: walking and choosing a weapon

`hook.Add("Tick", ...)` says: run this block again and again, many times a second. `dt` is the tiny time since the last time. The first two lines read the settings: `s` is what `settings()` says now, and `speed` comes from the **Walk speed** slider. Then we read the keys into `want`, a little arrow that says where the player wants to go, make it one step long (`normalized`), and give it to the body as a speed. Keys 1 and 2 swap the weapon in hand, if that weapon is ticked on; if the weapon in your hand gets switched off, the other one is picked, or none.

```lua
  hook.Add("Tick", "dungeon_game", function(dt)
    local s = settings()                        -- the editor's tick boxes and sliders, as they are now
    local speed = s.speed
    local want = Vec(0, 0)
    if input.held("move.left") then want.x = want.x - 1 end
    if input.held("move.right") then want.x = want.x + 1 end
    if input.held("move.down") then want.y = want.y - 1 end
    if input.held("move.up") then want.y = want.y + 1 end
    if want:length() > 0 then want = want:normalized(); facing = want end
    if not won then twod.velocity(hero, want.x * speed, want.y * speed) else twod.velocity(hero, 0, 0) end
    if input.pressed("weapon.sword") and s.sword then current = 1 elseif input.pressed("weapon.bow") and s.bow then current = 2 end
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, x in ipairs(weapons) do if s[x.setting] then current = i; break end end end
    for i, x in ipairs(weapons) do twod.set(x.sprite, { visible = i == current }) end
```

### Piece 13: attacking: the sword and the bow

J starts a swing (it lasts 0.3 seconds), if you hold a weapon at all. With the bow it also lets an arrow go. Then the hand and the weapon are put in front of the bean, turned the way it looks; while the sword swings, its angle sweeps from one side to the other.

```lua
    local hx, hy = twod.position(hero)
    local hp = Vec(hx, hy)
    -- Attack: the sword swings in front of the hero, the bow lets an arrow fly the way he looks.
    if current and input.pressed("weapon.attack") and swing <= 0 and not won then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = twod.sprite { atlas = "arrow", pos = hp, size = Vec(0, 0.8), z = 4 }, pos = hp + facing * 0.6, dir = facing, life = 1.0 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    -- The hand and the weapon in front of the bean, turned the way he looks.
    local angle = math.atan(facing.x, facing.y)    -- 0 looks up, the pictures point up
    local handPos = hp + facing * 0.6
    twod.set(hand, { pos = handPos })
    local w = current and weapons[current]
    local swingAngle = (current == 1 and swing > 0) and (1.2 - 2.4 * t) or 0
    if w then twod.set(w.sprite, { pos = handPos + facing * 0.35, rotation = -angle + swingAngle }) end
```

### Piece 14: hitting the red beans, and the arrows

For every red bean still alive: the sword hits it if it is within reach in front of you while swinging; an arrow hits it if it flies into it. A red bean that sees you (closer than 5) walks towards you, as fast as the **Red bean speed** slider says. The arrows fly 12 steps a second and vanish at a wall or after one second.

```lua
    -- A sword hits what is within reach in front of the hero; an arrow hits what it flies into or dies at a wall.
    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        local ep = Vec(ex, ey)
        if swing > 0 and current == 1 and near(hp + facing * 0.9, ep, 0.9) then beat(e) end
        for _, a in ipairs(arrows) do if near(a.pos, ep, 0.55) then beat(e); a.life = 0 end end
        -- A red bean that sees the hero walks towards him.
        if e.alive and near(hp, ep, 5) and not near(hp, ep, 0.8) then
          local to = (hp - ep):normalized()
          twod.velocity(e.body, to.x * s.chase, to.y * s.chase)
        else
          twod.velocity(e.body, 0, 0)
        end
      end
    end
    for i = #arrows, 1, -1 do
      local a = arrows[i]
      a.pos = a.pos + a.dir * 12 * dt
      a.life = a.life - dt
      local cell = twod.tile(d.map, math.floor(a.pos.x), math.floor(a.pos.y))
      if cell == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = a.pos, rotation = -math.atan(a.dir.x, a.dir.y) })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end
```

### Piece 15: coins, the door and the 5-coin rule

Walking into a coin removes it and adds one to `got`. The door only opens with every coin: `missing` is how many are left. Standing at the door with E and `missing` above zero does not win; it shows a hint for 2.5 seconds. With none missing, E sets `won`. The note line says "Need 2 more coins", "The door is locked..." or "Level won!". The last lines keep the label above the door and the camera on the bean.

```lua
    -- Coins: walk into one.
    for i = #coins, 1, -1 do
      if near(hp, coins[i].pos, 0.7) then twod.remove(coins[i].sprite); table.remove(coins, i); got = got + 1 end
    end
    local atExit = near(hp, d.exit, 1.2)

    local left = 0
    for _, e in ipairs(enemies) do if e.alive then left = left + 1 end end
    local keys = {}
    for _, x in ipairs(weapons) do if s[x.setting] then keys[#keys + 1] = x.key .. " " .. x.name:lower() end end
    if w then keys[#keys + 1] = "J attack" end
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
    -- The "Exit (E)" label rides above the door: 1 world unit is 64 pixels here (twod.pixelsPerUnit).
    local ex = d.exit
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (ex.x - hx) * 64 - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(ex.y + 1.0 - hy) * 64 - 10))
    twod.camera(hx, hy, 10)
  end)
end
```

### Piece 16: starting the game

A last little hook looks every frame: with no dungeon yet it puts the waiting message on screen; the moment there is one it closes the message and calls `start(d)` once.

```lua
local started = false
hook.Add("Tick", "dungeon_wait", function()
  if started then return end
  local d = twod.dungeon("dungeon")
  if d then
    started = true
    if waiting then ui.close(waiting) end
    start(d)
  elseif not waiting then
    waiting = waitingNote()                     -- no dungeon yet: say what to do
  end
end)
```

![New script: the name typed, Make](lessons-media/lesson2-b48-new-script.jpg)
*New script: the name typed, then Make*

![All sixteen pieces typed and saved](lessons-media/lesson2-b48-typed.jpg)
*All sixteen pieces typed and saved*

## Play it

1. **[proven]** Press **Play** (the triangle at the top), from the Code view is fine. If the game's title menu shows, choose **Play** on it (or press **Enter**). The bean appears in the first room on a paper background, with the top line and the
   credit visible.
2. **[proven]** Walk with **A D W S**. Press **1** or **2** to swap sword and bow, **J** to attack. Beat red beans, collect the 5 coins.
3. **[proven]** Walk to the door. With fewer than 5 coins the label says "Need N more coins"; press **E** and a red hint says the door is locked.
   With 5 of 5, **E** shows "Level won!".

![In Play: the bean in the first room, the words on screen](lessons-media/lesson2-b48-play.jpg)
*In Play: the bean in the first room, the words on screen*

![E at the door without the coins](lessons-media/lesson2-b48-locked.jpg)
*E at the door without the coins*

![All five coins, E at the door](lessons-media/lesson2-b48-won.jpg)
*All five coins, E at the door*

## What it looks like (headless, frame-locked)

**[proven]** for the finished script only: it ran without the editor on a made dungeon on 2026-11-25 (build of the lessons branch), with no script error, and this picture was looked at.

![The finished top-down game: the bean with the bow (after pressing 2), red beans, the coin counter and the credit](lessons-media/lesson2-headless.jpg)
*The finished top-down game: the bean with the bow (after pressing 2), red beans, the coin counter and the credit*

## Make a mistake on purpose, and fix it

Programmers make small mistakes all the time. Reading the message is a skill, so let us make one on purpose.

1. **[proven]** In the **Code** view find the line that starts `if input.held("move.left") then`. Change `held` into `helld` (one letter too many).
   Press ++ctrl+s++ to save.
2. **[proven]** Press **Play**. The bean no longer answers to the keys. (The view stops following it too, so it may even be off the screen.)
3. **[proven]** Click the **Problems** tab at the bottom. A red entry appears: the **file** (`dungeon_game.lua`), a **line number** and the message
   `attempt to call a nil value (field 'helld')`. In plain words: "you asked the game to do `helld`, and there is no such thing." Above it, a
   yellow row from the editor's checker says the same, more kindly: `input.helld is not an engine function; did you mean input.held?`
4. **[proven]** **Click the yellow row.** The editor jumps to that line. Compare the word in the message with the word on the line: it is the word
   you typed, `helld`. Take the extra *l* away so it reads `held`, press ++ctrl+s++. No new red entry appears and the bean walks again (the old entry can stay in the list).

The same message shape (`attempt to call a nil value (field 'xxx')`) always means: *the name xxx is spelled wrong or does not exist.*

![The click on the yellow row put the cursor on line 99, before helld](lessons-media/lesson2-b48-jumped.jpg)
*The click on the yellow row put the cursor on line 99, at helld*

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

A top-down dungeon game of about 200 lines you typed yourself, with Kenney's art and credit on screen. Keep this project: you can go on from it in the next lesson. (The editor can not save a project as a starter kit yet.)

## What is not there yet (so you are not surprised)

- The editor does not yet let you paint solid walls by hand in this view the way the lesson on tile pictures describes; the dungeon panel makes the walls.
- Enemies are simple: they walk towards you and never hurt you. A game with health is a later lesson.

## The whole script

This is the finished file, the kit's script, loading the pictures from `assets/textures/`, where Import puts them. It is only here so you can compare yours with it.

```lua
-- dungeon_game.lua: the top-down Scribble Dungeon. Collect the coins, beat the red beans with the sword or the bow, press E at the exit.
-- Credit: all pictures are Kenney's Scribble Dungeons and Scribble Platformer (https://kenney.nl, CC0, public domain).

twod.pixelsPerUnit(64)                          -- one tile is 64 screen pixels: the 64 pixel pictures are drawn 1 to 1
twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on

-- The game's settings: tick boxes and sliders in the editor (click the game's row at the top of the scene tree; the
-- Inspector shows them). Each is read where it is used, so a change shows at once; tuning.json keeps them.
local function settings()
  return {
    sword = tune.flag("weapons.sword", true, "Sword", "The hero can carry and swing the sword (key 1)."),
    bow = tune.flag("weapons.bow", true, "Bow", "The hero can shoot arrows with the bow (key 2)."),
    speed = tune.number("speed", 4, 1, 12, "Walk speed", "How many tiles a second the hero walks."),
    chase = tune.number("enemies.speed", 1.4, 0, 5, "Red bean speed", "How many tiles a second a red bean walks towards the hero (0: they stand still)."),
  }
end
settings()                                      -- declared now, so the editor lists them before a dungeon is made

-- Until a dungeon exists (made in the 2D panel, Dungeon > Make dungeon) the screen says what to do; the game starts the moment there is one.
local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #2b2622; }
  div { display: block; }
  #todo { position: absolute; top: 35%; left: 10%; width: 80%; font-size: 24dp; text-align: center; }
</style></head><body>
  <div id="todo">No dungeon yet. In the 2D tab at the bottom of the editor (or View > Panels > 2D): pick assets/textures/tilesheet.png
  as the tile picture, press Add tile picture, then Make dungeon.</div>
</body></rml>]]) end

local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls

  -- Pictures: each one a 64 pixel picture. smooth = true blends its pixels, right for hand-drawn art.
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  picture("hero", "green_character.png")
  picture("hand", "green_hand.png")
  picture("enemy", "red_character.png")
  picture("sword", "weapon_sword.png")
  picture("bow", "weapon_bow.png")
  picture("arrow", "weapon_arrow.png")

  -- The hero: a body that cannot walk through walls (no gravity: we look from above) and the bean picture that follows it.
  local hero = twod.body { pos = d.start, size = Vec(0.7, 0.7), gravity = 0 }
  twod.sprite { atlas = "hero", body = hero, size = Vec(0, 1.0), z = 3 }
  local hand = twod.sprite { atlas = "hand", pos = d.start, size = Vec(0, 0.3), z = 5 }
  local weapons = { { name = "Sword", atlas = "sword", size = Vec(0, 0.8), setting = "sword", key = "1" },
                   { name = "Bow", atlas = "bow", size = Vec(0, 1.1), setting = "bow", key = "2" } }
  for i, w in ipairs(weapons) do
    w.sprite = twod.sprite { atlas = w.atlas, pos = d.start, size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == 1 })      -- only the weapon in hand shows
  end
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)

  -- The red beans: two in every room, from the dungeon. Each is a body with a picture that follows it.
  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local body = twod.body { pos = p, size = Vec(0.7, 0.7), gravity = 0 }
    enemies[i] = { body = body, sprite = twod.sprite { atlas = "enemy", body = body, size = Vec(0, 1.0), z = 2 }, alive = true }
  end

  -- The coins: five, from the dungeon. The yellow coin is cell 116 of Kenney's tile sheet (the project's tile picture "tiles").
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = twod.sprite { atlas = "tiles", frame = 116, pos = p, size = Vec(0.7, 0.7), z = 1 } } end
  local totalCoins, got = #coins, 0

  -- The exit: Kenney's door.
  picture("door", "tile_door.png")
  twod.sprite { atlas = "door", pos = d.exit, size = Vec(0, 1.5), z = 1 }

  -- The controls: rebindable in the game's settings.
  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.up", "Walk up", "W", "dpad_up")
  input.define("move.down", "Walk down", "S", "dpad_down")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the exit", "E", "y")

  -- The words on screen: the weapon, the coins, the beans left, and Kenney's credit.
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
  end

  local function near(a, b, r) return (a - b):length() < r end

  hook.Add("Tick", "dungeon_game", function(dt)
    local s = settings()                        -- the editor's tick boxes and sliders, as they are now
    local speed = s.speed
    local want = Vec(0, 0)
    if input.held("move.left") then want.x = want.x - 1 end
    if input.held("move.right") then want.x = want.x + 1 end
    if input.held("move.down") then want.y = want.y - 1 end
    if input.held("move.up") then want.y = want.y + 1 end
    if want:length() > 0 then want = want:normalized(); facing = want end
    if not won then twod.velocity(hero, want.x * speed, want.y * speed) else twod.velocity(hero, 0, 0) end
    if input.pressed("weapon.sword") and s.sword then current = 1 elseif input.pressed("weapon.bow") and s.bow then current = 2 end
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, x in ipairs(weapons) do if s[x.setting] then current = i; break end end end
    for i, x in ipairs(weapons) do twod.set(x.sprite, { visible = i == current }) end

    local hx, hy = twod.position(hero)
    local hp = Vec(hx, hy)
    -- Attack: the sword swings in front of the hero, the bow lets an arrow fly the way he looks.
    if current and input.pressed("weapon.attack") and swing <= 0 and not won then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = twod.sprite { atlas = "arrow", pos = hp, size = Vec(0, 0.8), z = 4 }, pos = hp + facing * 0.6, dir = facing, life = 1.0 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    -- The hand and the weapon in front of the bean, turned the way he looks.
    local angle = math.atan(facing.x, facing.y)    -- 0 looks up, the pictures point up
    local handPos = hp + facing * 0.6
    twod.set(hand, { pos = handPos })
    local w = current and weapons[current]
    local swingAngle = (current == 1 and swing > 0) and (1.2 - 2.4 * t) or 0
    if w then twod.set(w.sprite, { pos = handPos + facing * 0.35, rotation = -angle + swingAngle }) end

    -- A sword hits what is within reach in front of the hero; an arrow hits what it flies into or dies at a wall.
    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        local ep = Vec(ex, ey)
        if swing > 0 and current == 1 and near(hp + facing * 0.9, ep, 0.9) then beat(e) end
        for _, a in ipairs(arrows) do if near(a.pos, ep, 0.55) then beat(e); a.life = 0 end end
        -- A red bean that sees the hero walks towards him.
        if e.alive and near(hp, ep, 5) and not near(hp, ep, 0.8) then
          local to = (hp - ep):normalized()
          twod.velocity(e.body, to.x * s.chase, to.y * s.chase)
        else
          twod.velocity(e.body, 0, 0)
        end
      end
    end
    for i = #arrows, 1, -1 do
      local a = arrows[i]
      a.pos = a.pos + a.dir * 12 * dt
      a.life = a.life - dt
      local cell = twod.tile(d.map, math.floor(a.pos.x), math.floor(a.pos.y))
      if cell == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = a.pos, rotation = -math.atan(a.dir.x, a.dir.y) })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end

    -- Coins: walk into one.
    for i = #coins, 1, -1 do
      if near(hp, coins[i].pos, 0.7) then twod.remove(coins[i].sprite); table.remove(coins, i); got = got + 1 end
    end
    local atExit = near(hp, d.exit, 1.2)

    local left = 0
    for _, e in ipairs(enemies) do if e.alive then left = left + 1 end end
    local keys = {}
    for _, x in ipairs(weapons) do if s[x.setting] then keys[#keys + 1] = x.key .. " " .. x.name:lower() end end
    if w then keys[#keys + 1] = "J attack" end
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
    -- The "Exit (E)" label rides above the door: 1 world unit is 64 pixels here (twod.pixelsPerUnit).
    local ex = d.exit
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (ex.x - hx) * 64 - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(ex.y + 1.0 - hy) * 64 - 10))
    twod.camera(hx, hy, 10)
  end)
end

local started = false
hook.Add("Tick", "dungeon_wait", function()
  if started then return end
  local d = twod.dungeon("dungeon")
  if d then
    started = true
    if waiting then ui.close(waiting) end
    start(d)
  elseif not waiting then
    waiting = waitingNote()                     -- no dungeon yet: say what to do
  end
end)
```
