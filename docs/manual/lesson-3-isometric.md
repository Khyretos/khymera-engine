# Lesson 3: the same dungeon drawn on the diagonal (2D isometric)

The same game as lesson 2, but drawn *isometric*: the floor is a diamond, like a board game seen from a corner. The trick:
the game still thinks on a flat, top-down grid (that is where the walls stop you), and only the **pictures** are drawn on the diamond.
`twod.isoScreen` is the function that turns "a place on the flat grid" into "where to draw it on the diamond".

You start from a **Blank** project, import Kenney's pictures and type the whole script yourself (if you did lesson 2, you have the
pictures already). The finished game is the same as the **2D isometric dungeon** kit in **New project**.

**Needs build b48 or newer** (older builds have no **New script** button and do not find imported pictures).

> [!NOTE]
> Clicked with the real mouse and keyboard on build 50 on 2026-11-25: every typed line matched the page with no errors and no warnings, the hero was walked through all five coins (a program held the keys, steering by where the hero stood), the locked door and "Level won!" were seen, and a click on the Problems row jumped to the mistake. The first mistake below was rewritten after that run (the old one changed nothing you could see); it was checked without the editor. Steps marked **[proven]** were done by that run and its pictures were looked at; the rest is **[theory]**
> (see [proof tags](../lessons/feel/proof-tags.md)). The game was also run and looked at without the editor:
> the finished script ran headless on an isometric dungeon: diamond rooms, the bean, red beans, coins, sword and bow with a readable arrow, the door with "Exit (E)", and the 5-coin rule (pictures in the proof folder, 2026-11-25). Those runs were of the script before the settings were added; the script with the settings ran again headless for 150 frames at their starting values with no error. Moving the sliders and boxes has not been tried.

> [!NOTE]
> The script exactly as typed on this page, in a Blank project with the table's pictures in `assets/textures/`, also ran headless on builds 48 and 49
> with no script error and no missing picture, and its pictures were looked at (`tools/lessons/check_series1_import.py`, 2026-11-25).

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
   name (for example `my dungeon on the diagonal`). Under **Start with**, **Blank** (the first tile, top left, with a sheet-of-paper picture) is already picked.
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
7. **[proven]** Scroll down in the 2D tab to **Dungeon**. Click the round button **Isometric** beside **View**. **Floor tile** `1` and **Wall tile** `7` are
   already the pale cream floor and the brown plank wall: leave them (they differ on purpose, in colour and in brightness). Click **Make dungeon**.
   The rooms appear as a diamond in the game view. The walls still block on a hidden flat grid.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon is kept in the project.

![Step 7: Make dungeon with Isometric picked](lessons-media/lesson3-b50-made.jpg)
*Step 7: Make dungeon with Isometric picked*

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
-- dungeon_game.lua: the isometric Scribble Dungeon. Collect the coins, beat the red beans with the sword or the bow, press E at the stairs.
-- Everything moves on the dungeon's flat top-down grid (where the walls stop you); each picture is drawn at twod.isoScreen of its place on it.
-- Credit: all pictures are Kenney's Scribble Dungeons and Scribble Platformer (https://kenney.nl, CC0, public domain).
```

### Piece 2: the settings

`pixelsPerUnit(32)`: on a diamond, a tile is 64 dots wide but only 32 high per step, so one *unit* is 32 dots. `background` is the paper.

```lua
twod.pixelsPerUnit(32)                          -- a tile's diamond is 64 screen pixels wide: Kenney's 64 pixel tiles are drawn 1 to 1 across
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

Same as before (a little function the last piece calls), but it asks for the **Isometric** view.

```lua
local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">
  No dungeon yet. Open the 2D panel (Ctrl+Shift+P, type 2D), add the tile picture, choose Isometric and press Make dungeon.</div></body></rml>]]) end
```

### Piece 5: the pictures and `screen`

`screen(p)` is the key helper of this lesson: give it a point on the flat grid and it returns where that point is drawn on the diamond. Every sprite below is put at `screen(...)` of its flat place.

```lua
local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls (all on the flat grid)
  local function screen(p) return twod.isoScreen("dungeon", p) or p end   -- where a point of the grid is drawn
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  picture("hero", "green_character.png")
  picture("hand", "green_hand.png")
  picture("enemy", "red_character.png")
  picture("sword", "weapon_sword.png")
  picture("bow", "weapon_bow.png")
  picture("arrow", "weapon_arrow.png")
```

### Piece 6: the bean, the hand and the weapons

The body lives on the flat grid (`pos = d.start`); the picture lives on the diamond (`pos = screen(d.start)`). Each frame we will move the picture to where the body is.

```lua
  -- The hero: a body on the flat grid (no gravity); its picture is drawn where the grid point shows.
  local hero = twod.body { pos = d.start, size = Vec(0.7, 0.7), gravity = 0 }
  local heroSprite = twod.sprite { atlas = "hero", pos = screen(d.start), size = Vec(0, 1.5), z = 3 }
  local hand = twod.sprite { atlas = "hand", pos = screen(d.start), size = Vec(0, 0.45), z = 5 }
  local weapons = { { name = "Sword", atlas = "sword", size = Vec(0, 1.1), setting = "sword", key = "1" },
                   { name = "Bow", atlas = "bow", size = Vec(0, 1.5), setting = "bow", key = "2" } }
  for i, w in ipairs(weapons) do
    w.sprite = twod.sprite { atlas = w.atlas, pos = screen(d.start), size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == 1 })
  end
```

### Piece 7: the red beans, coins and door

Same idea: the bodies of the red beans are flat, their pictures are placed with `screen`. The coins use cell 116 of the tile sheet. The door sits at `screen(d.exit)`. The line ending in `---@type integer?` carries a note for the editor's checker: `current` holds a whole number, or nothing (`nil`).

```lua
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)

  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local body = twod.body { pos = p, size = Vec(0.7, 0.7), gravity = 0 }
    enemies[i] = { body = body, sprite = twod.sprite { atlas = "enemy", pos = screen(p), size = Vec(0, 1.5), z = 2 }, alive = true }
  end
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = twod.sprite { atlas = "tiles", frame = 116, pos = screen(p), size = Vec(0, 1.0), z = 1 } } end
  local totalCoins, got = #coins, 0
  picture("door", "tile_door.png")
  twod.sprite { atlas = "door", pos = screen(d.exit) + Vec(0, 0.5), size = Vec(0, 1.6), z = 1 }
```

### Piece 8: the keys

The same keys as lesson 2: A D W S walk, 1 and 2 swap the sword and the bow, J attacks, E uses the door.

```lua
  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.up", "Walk up", "W", "dpad_up")
  input.define("move.down", "Walk down", "S", "dpad_down")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the exit", "E", "y")
```

### Piece 9: the words on the screen

The same screen page as lesson 2.

```lua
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

### Piece 10: the things we remember, and turning a direction

Besides `facing`, `swing`, `won` and `arrows` (the walking speed comes from its slider), there is `drawnAngle(at, dir)`: a direction on the flat grid points a *different* way on the diamond, so to turn the sword and the arrows the right way we ask where two points land with `screen` and measure that.

```lua
  local facing = Vec(1, 0)                      -- which way the hero looks, on the flat grid
  local swing, won, hint = 0.0, false, 0.0   -- 0.0, not 0: they count seconds, so they hold fractions
  local arrows = {}

  local function beat(e)
    e.alive = false
    twod.remove(e.sprite)
    twod.position(e.body, -100, -100)
  end
  local function near(a, b, r) return (a - b):length() < r end
  -- The angle a picture turns to point along a grid direction as drawn.
  local function drawnAngle(at, dir)
    local s = screen(at + dir) - screen(at)
    return -math.atan(s.x, s.y)
  end
```

### Piece 11: every frame: walking and attacking

The flat part is just like lesson 2: read the settings and the keys, set the body's speed, pick a weapon that is ticked on. Then the **picture** is moved to `screen(hp)`, where `hp` is the body's flat place. The sword, the hand and the arrows are placed in front of the bean the same way.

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

    local hx, hy = twod.position(hero)
    local hp = Vec(hx, hy)
    twod.set(heroSprite, { pos = screen(hp) })
    if current and input.pressed("weapon.attack") and swing <= 0 and not won then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = twod.sprite { atlas = "arrow", pos = screen(hp), size = Vec(0, 2.2), z = 4 }, pos = hp + facing * 0.6, dir = facing, life = 1.0 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    local handAt = hp + facing * 0.6
    twod.set(hand, { pos = screen(handAt) })
    local w = current and weapons[current]
    local swingAngle = (current == 1 and swing > 0) and (1.2 - 2.4 * t) or 0
    if w then twod.set(w.sprite, { pos = screen(hp + facing * 0.95), rotation = drawnAngle(hp, facing) + swingAngle }) end
```

### Piece 12: hitting the red beans, and the arrows

All the distance tests (`near`) use the flat grid, where things really are. Only the pictures use `screen`. The arrows fly in the flat direction and are drawn at `screen(a.pos)`, turned with `drawnAngle`.

```lua
    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        local ep = Vec(ex, ey)
        twod.set(e.sprite, { pos = screen(ep) })
        if swing > 0 and current == 1 and near(hp + facing * 0.9, ep, 0.9) then beat(e) end
        for _, a in ipairs(arrows) do if near(a.pos, ep, 0.55) then beat(e); a.life = 0 end end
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
      if twod.tile(d.map, math.floor(a.pos.x), math.floor(a.pos.y)) == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = screen(a.pos), rotation = drawnAngle(a.pos, a.dir) })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end
```

### Piece 13: coins, the door and the 5-coin rule

As in lesson 2: walk into a coin, count `got`; the door opens only when `missing` is zero; E with coins missing shows a hint. The camera follows the bean's *drawn* place (`screen(hp)`), and the "Exit (E)" label is placed over the door's drawn place.

```lua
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
    local cam = screen(hp)
    -- The "Exit (E)" label rides above the door: 1 world unit is 32 pixels here (twod.pixelsPerUnit).
    local ex = screen(d.exit)
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (ex.x - cam.x) * 32 - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(ex.y + 1.9 - cam.y) * 32 - 10))
    twod.camera(cam.x, cam.y, 10)
  end)
end
```

### Piece 14: starting the game

The waiting hook, now checking that the dungeon is an isometric one (`d.view == "isometric"`). Until it is, the waiting message is on screen.

```lua
local started = false
hook.Add("Tick", "dungeon_wait", function()
  if started then return end
  local d = twod.dungeon("dungeon")
  if d and d.view == "isometric" then
    started = true
    if waiting then ui.close(waiting) end
    start(d)
  elseif not waiting then
    waiting = waitingNote()                     -- no dungeon yet: say what to do
  end
end)
```

![All fourteen pieces typed and saved](lessons-media/lesson3-b50-typed.jpg)
*All fourteen pieces typed and saved*

## Play it

1. **[proven]** Press **Play**. Diamond rooms with cream floors and brown walls appear; the bean stands in the first one, holding a sword.
2. **[proven]** Walk with **A D W S** (on the flat grid, so "up" goes up-right on the screen). Press **2** for the bow and **J**: an arrow flies along the grid.
3. **[proven]** Collect the 5 coins, go to the door, press **E**. With coins missing: a hint. With all five: "Level won!".

![In Play: the bean on the diamond](lessons-media/lesson3-b50-play.jpg)
*In Play: the bean on the diamond*

![E at the door without the coins](lessons-media/lesson3-b50-locked.jpg)
*E at the door without the coins*

![All five coins, E at the door](lessons-media/lesson3-b50-won.jpg)
*All five coins, E at the door*

## What it looks like (headless, frame-locked)

**[proven]** for the finished script only: it ran without the editor on a made dungeon on 2026-11-25 (build of the lessons branch), with no script error, and this picture was looked at.

![The finished isometric game on the diamond](lessons-media/lesson3-headless.jpg)
*The finished isometric game on the diamond*

## Make a mistake on purpose, and fix it

The special mistake of this lesson is putting a picture at the **flat** place instead of the **drawn** place.

1. In the **Code** view find the line `twod.set(heroSprite, { pos = screen(hp) })` (in the piece that runs every frame). Change `screen(hp)`
   into `hp`. Press ++ctrl+s++.
2. Press **Play**. The bean is gone from its room; only its sword is left, and the sword moves when you walk. The picture is now put where the
   *flat* grid says, which is somewhere else on the screen. **No message** appears in the Problems tab: the script is correct Lua, only wrong in
   meaning. (Checked without the editor.)
3. That is the lesson: when a picture is not where it should be, look for the line that places it and ask: did I use `screen(...)`?
   Put `screen(hp)` back, save, and the bean returns to the room.

![The mistake, run without the editor: the sword alone in the room](lessons-media/lesson3-mistake-flat.jpg)
*The mistake, run without the editor: only the sword is in the room*

For a mistake that *does* show a message, use the one from lesson 2: change `held` into `helld` on the line `if input.held("move.left") then`,
read the rows in **Problems** and click the yellow one: the editor jumps to that line. Fix it and save. **[proven]**

![The click on the yellow row put the cursor on the mistake](lessons-media/lesson3-b50-jumped.jpg)
*The click on the yellow row put the cursor on the mistake*

## Add a sound

**Needs the build after batch 52** (older builds can not play a project's own sound file, gap G89). **[theory]** by mouse; checked without
the editor (`tools/lessons/check_series1_import.py --sound`).

1. Download Kenney's [RPG Audio](https://kenney.nl/assets/rpg-audio) pack (free, CC0) and unpack it.
2. Drag `handleCoins.ogg` (in the pack's `Audio` folder) onto the editor window, or use **Assets > Import**. The bottom line says it landed in
   `assets/sounds/handleCoins.ogg`.
3. In the **Code** view find the line that ends in `got = got + 1 end` (the coins) and add one line of code inside it, so it ends in
   `got = got + 1; audio.play("assets/sounds/handleCoins.ogg") end`. Press ++ctrl+s++.
4. Press **Play** and walk into a coin: it clinks.
5. Say whose sound it is: change `Art: Kenney (kenney.nl), CC0` in the screen's words to `Art and sounds: Kenney (kenney.nl), CC0`.

The 2D kits in **New project** come with more of Kenney's sounds wired in (steps, sword, bow, hits, the door): open one and look for `sfx(`.

## What you have

An isometric dungeon game made from the same rules as lesson 2, with one new idea: think flat, draw on the diamond.

## What is not there yet (so you are not surprised)

- The diamond's walls are made of a hidden flat grid; you cannot yet paint solid walls on the diamond itself (gap in [the gaps list](../lessons/EDITOR-GAPS.md)).
- Pictures are drawn in order of their `z` number, not of how far down the diamond they are, so a bean standing behind a tall thing may be drawn in front.

## The whole script

This is the finished file, the kit's script, loading the pictures from `assets/textures/`, where Import puts them. It is only here so you can compare yours with it.

```lua
-- dungeon_game.lua: the isometric Scribble Dungeon. Collect the coins, beat the red beans with the sword or the bow, press E at the stairs.
-- Everything moves on the dungeon's flat top-down grid (where the walls stop you); each picture is drawn at twod.isoScreen of its place on it.
-- Credit: all pictures are Kenney's Scribble Dungeons and Scribble Platformer (https://kenney.nl, CC0, public domain).

twod.pixelsPerUnit(32)                          -- a tile's diamond is 64 screen pixels wide: Kenney's 64 pixel tiles are drawn 1 to 1 across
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

local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">
  No dungeon yet. Open the 2D panel (Ctrl+Shift+P, type 2D), add the tile picture, choose Isometric and press Make dungeon.</div></body></rml>]]) end

local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls (all on the flat grid)
  local function screen(p) return twod.isoScreen("dungeon", p) or p end   -- where a point of the grid is drawn
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  picture("hero", "green_character.png")
  picture("hand", "green_hand.png")
  picture("enemy", "red_character.png")
  picture("sword", "weapon_sword.png")
  picture("bow", "weapon_bow.png")
  picture("arrow", "weapon_arrow.png")

  -- The hero: a body on the flat grid (no gravity); its picture is drawn where the grid point shows.
  local hero = twod.body { pos = d.start, size = Vec(0.7, 0.7), gravity = 0 }
  local heroSprite = twod.sprite { atlas = "hero", pos = screen(d.start), size = Vec(0, 1.5), z = 3 }
  local hand = twod.sprite { atlas = "hand", pos = screen(d.start), size = Vec(0, 0.45), z = 5 }
  local weapons = { { name = "Sword", atlas = "sword", size = Vec(0, 1.1), setting = "sword", key = "1" },
                   { name = "Bow", atlas = "bow", size = Vec(0, 1.5), setting = "bow", key = "2" } }
  for i, w in ipairs(weapons) do
    w.sprite = twod.sprite { atlas = w.atlas, pos = screen(d.start), size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == 1 })
  end
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)

  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local body = twod.body { pos = p, size = Vec(0.7, 0.7), gravity = 0 }
    enemies[i] = { body = body, sprite = twod.sprite { atlas = "enemy", pos = screen(p), size = Vec(0, 1.5), z = 2 }, alive = true }
  end
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = twod.sprite { atlas = "tiles", frame = 116, pos = screen(p), size = Vec(0, 1.0), z = 1 } } end
  local totalCoins, got = #coins, 0
  picture("door", "tile_door.png")
  twod.sprite { atlas = "door", pos = screen(d.exit) + Vec(0, 0.5), size = Vec(0, 1.6), z = 1 }

  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.up", "Walk up", "W", "dpad_up")
  input.define("move.down", "Walk down", "S", "dpad_down")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the exit", "E", "y")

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

  local facing = Vec(1, 0)                      -- which way the hero looks, on the flat grid
  local swing, won, hint = 0.0, false, 0.0   -- 0.0, not 0: they count seconds, so they hold fractions
  local arrows = {}

  local function beat(e)
    e.alive = false
    twod.remove(e.sprite)
    twod.position(e.body, -100, -100)
  end
  local function near(a, b, r) return (a - b):length() < r end
  -- The angle a picture turns to point along a grid direction as drawn.
  local function drawnAngle(at, dir)
    local s = screen(at + dir) - screen(at)
    return -math.atan(s.x, s.y)
  end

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
    twod.set(heroSprite, { pos = screen(hp) })
    if current and input.pressed("weapon.attack") and swing <= 0 and not won then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = twod.sprite { atlas = "arrow", pos = screen(hp), size = Vec(0, 2.2), z = 4 }, pos = hp + facing * 0.6, dir = facing, life = 1.0 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    local handAt = hp + facing * 0.6
    twod.set(hand, { pos = screen(handAt) })
    local w = current and weapons[current]
    local swingAngle = (current == 1 and swing > 0) and (1.2 - 2.4 * t) or 0
    if w then twod.set(w.sprite, { pos = screen(hp + facing * 0.95), rotation = drawnAngle(hp, facing) + swingAngle }) end

    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        local ep = Vec(ex, ey)
        twod.set(e.sprite, { pos = screen(ep) })
        if swing > 0 and current == 1 and near(hp + facing * 0.9, ep, 0.9) then beat(e) end
        for _, a in ipairs(arrows) do if near(a.pos, ep, 0.55) then beat(e); a.life = 0 end end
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
      if twod.tile(d.map, math.floor(a.pos.x), math.floor(a.pos.y)) == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = screen(a.pos), rotation = drawnAngle(a.pos, a.dir) })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end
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
    local cam = screen(hp)
    -- The "Exit (E)" label rides above the door: 1 world unit is 32 pixels here (twod.pixelsPerUnit).
    local ex = screen(d.exit)
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (ex.x - cam.x) * 32 - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(ex.y + 1.9 - cam.y) * 32 - 10))
    twod.camera(cam.x, cam.y, 10)
  end)
end

local started = false
hook.Add("Tick", "dungeon_wait", function()
  if started then return end
  local d = twod.dungeon("dungeon")
  if d and d.view == "isometric" then
    started = true
    if waiting then ui.close(waiting) end
    start(d)
  elseif not waiting then
    waiting = waitingNote()                     -- no dungeon yet: say what to do
  end
end)
```
