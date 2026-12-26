# Lesson 4: a dungeon from the side (2D side-scroller)

A game seen from the side, like Mario: the bean **falls**, **walks left and right** and **jumps**. You collect **5 coins**, beat red
beans with the **sword**, the **bow** or the **spear**, or by **jumping on their heads**, and press ++e++ at the door once you have all 5 coins.
The art is Kenney's *Scribble Platformer* (CC0); the credit is on the screen.

You start from a **Blank** project, import Kenney's pictures (all from his *Scribble Platformer*) and type the whole script yourself. The
finished game is the same as the **2D side-scroller dungeon** kit in **New project**; only the bricks come from Kenney's own sheet instead of the
kit's two-brick picture.

**Needs build b48 or newer** (older builds have no **New script** button and do not find imported pictures).

> [!NOTE]
> Clicked and typed by a test inside the editor (not with a physical mouse) on build 51 on 2026-11-25: Wall tile 61 typed and saved, every typed line matched the page with no errors and no warnings, the bean walked, jumped and attacked, both mistakes behaved as written and a click on the Problems row jumped to the mistake. The way through to the door (all five coins) was not walked in this run. Steps marked **[proven]** were done by that run and its pictures were looked at; the rest is **[theory]**
> (see [proof tags](../lessons/feel/proof-tags.md)). The game was also run and looked at without the editor:
> the finished script ran headless on a side-view dungeon: the bean stands on brick, the spear reaches far, jumping on a red bean beats it (18 beans left became 17), and the 5-coin rule works at the door (pictures in the proof folder, 2026-11-25). Those runs were of the script before the settings were added; the script with the settings ran again headless for 150 frames at their starting values with no error (the bean walks right and picks up a coin, 1 of 5). Moving the sliders and boxes has not been tried.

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
   name (for example `my dungeon from the side`). Under **Start with**, **Blank** (the first tile, top left, with a sheet-of-paper picture) is already picked.
2. **[proven]** Click **Make and open**. The editor opens on your new project, with nothing in it. That is right.
3. **Get Kenney's pictures** (once; keep the folders for later lessons). In your web browser open
   [Scribble Dungeons](https://kenney.nl/assets/scribble-dungeons), click **Download** and unpack the zip file. Do the same with
   [Scribble Platformer](https://kenney.nl/assets/scribble-platformer). Both are free for anyone (CC0, public domain).
   The files this lesson needs:

   | In the pack | Folder | Files |
   |---|---|---|
   | Scribble Platformer | `Spritesheet` | `spritesheet_default.png` |
   | Scribble Platformer | `PNG/Default` | `character_roundGreen.png`, `character_handGreen.png`, `character_roundRed.png`, `item_sword.png`, `item_bow.png`, `item_spear.png`, `item_arrow.png`, `tile_coin.png`, `tile_door.png` |

4. **[proven]** by dragging the files onto the window; the **Import** button's file window is **[theory]**. **Import them.** Click the **Assets** view (the box icon on the left edge), then **Import**. In the window that opens, go to the first
   folder, select its files (hold ++ctrl++ and click each) and click **Open**. A small **Import** window lists them; click its **Import**
   button. Do this once for each folder of the table. (Or drag the files from your file manager onto the editor window: they are copied
   at once.) The line at the bottom of the editor says **Imported ... as assets/textures/...**. Keep the names as they are: the script
   asks for them by name.
5. **[proven]** Only now press ++ctrl+shift+p++, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the 2D tab reads the
   list of pictures once, gap G78. If a picture is missing from the list, close the project and open it again.)
6. **[proven]** In the 2D tab find **Tile picture**. Click the **Picture** box, click `assets/textures/spritesheet_default.png` in the list, leave **Tile size** at 64
   and click **Add tile picture**. The editor says how many tiles it cut the sheet into.
7. **[proven]** Scroll down in the 2D tab to **Dungeon**. Click the round button **Side-scroller** beside **View**. Click in the **Wall tile** box, press
   ++ctrl+a++ and type `61`: that is the brick in Kenney's sheet (sixth row, sixth picture). Leave **Floor tile** at `1` (from the side, the open
   places are left empty, so it is not drawn). Click **Make dungeon**. A row of brick chambers appears, joined by tunnels, with gravity on.
8. **[proven]** Scroll the 2D tab back to the top and click **Save** (beside **Fit**). The dungeon is kept in your project (`twod_project.json`); the script below reads it.

![Step 7: 61 typed into Wall tile](lessons-media/lesson4-b51-wall.jpg)
*Step 7: 61 typed into Wall tile*

![Step 7: Make dungeon, brick chambers in the game view](lessons-media/lesson4-b51-made.jpg)
*Step 7: Make dungeon, brick chambers in the game view*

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
-- dungeon_game.lua: the side-scroller Scribble Dungeon. Walk and jump through the chambers, collect the coins, beat the red beans with the
-- sword, the bow or the spear, or by jumping on them, and press E at the door.
-- Credit: all pictures are Kenney's Scribble Platformer (https://kenney.nl, CC0, public domain).
```

### Piece 2: the settings

`pixelsPerUnit(64)` makes one tile 64 dots; `background` is the paper.

```lua
twod.pixelsPerUnit(64)                          -- one tile is 64 screen pixels: the 64 pixel pictures are drawn 1 to 1
twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on
```

### Piece 3: the game's settings: tick boxes and sliders

These lines let you change the game **without touching the code**. `tune.flag` makes a **tick box**: its words in order are the setting's short name, whether it starts ticked (`true`), the label you see, and a sentence of help. `tune.number` makes a **slider**: the short name, the starting number, the smallest, the biggest, the label and the help. So `jump = tune.number("jump", 11, 4, 20, ...)` is a slider called **Jump strength** that starts at 11 and goes from 4 to 20. We keep all of them in one little function, `settings()`, which hands back their values *as they are right now*. The last line calls it once, so the editor already lists the settings before you press Play. To use them, click the game's row at the top of the scene tree and look in the Inspector **[theory]**; what you choose is kept in `tuning.json`.

```lua
-- The game's settings: tick boxes and sliders in the editor (click the game's row at the top of the scene tree; the
-- Inspector shows them). Each is read where it is used, so a change shows at once; tuning.json keeps them.
local function settings()
  return {
    sword = tune.flag("weapons.sword", true, "Sword", "The hero can carry and swing the sword (key 1)."),
    bow = tune.flag("weapons.bow", true, "Bow", "The hero can shoot arrows with the bow (key 2)."),
    spear = tune.flag("weapons.spear", true, "Spear", "The hero can thrust the spear (key 3): the longest reach."),
    stomp = tune.flag("stomp", true, "Jump on enemies", "Landing on a red bean's head beats it, and the hero bounces up."),
    jump = tune.number("jump", 11, 4, 20, "Jump strength", "How fast the hero leaves the ground: higher numbers jump higher."),
    speed = tune.number("speed", 5, 1, 12, "Walk speed", "How many tiles a second the hero walks."),
  }
end
settings()                                      -- declared now, so the editor lists them before a dungeon is made
```

### Piece 4: a message while there is no dungeon

A little function the last piece calls when there is no dungeon yet; it asks for the **Side-scroller** view.

```lua
-- Until a dungeon exists (made in the 2D panel, Dungeon > Side-scroller > Make dungeon) the screen says what to do.
local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">
  No dungeon yet. Open the 2D panel (Ctrl+Shift+P, type 2D), add the tile picture, choose Side-scroller and press Make dungeon.</div></body></rml>]]) end
```

### Piece 5: the pictures

Nine pictures are loaded in one go from a list: each name in the list is also the name of a picture file you imported.

```lua
local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls, gravity
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  for _, name in ipairs { "character_roundGreen", "character_handGreen", "character_roundRed", "item_sword", "item_bow", "item_spear",
                          "item_arrow", "tile_coin", "tile_door" } do
    picture(name, name .. ".png")
  end
```

### Piece 6: the bean, the hand and the three weapons

This time the body has **no** `gravity = 0`, so gravity pulls it down and the floor tiles hold it up. The three weapons are a list; each one has a `reach` (how far it hits). The bow has no reach: it shoots arrows instead. The line ending in `---@type integer?` carries a note for the editor's checker: `current` holds a whole number, or nothing (`nil`).

```lua
  -- The hero: a body that falls and walks on the tiles (gravity is on in a side view) and the bean picture that follows it.
  local hero = twod.body { pos = d.start, size = Vec(0.7, 1.0) }
  twod.sprite { atlas = "character_roundGreen", body = hero, size = Vec(0, 1.1), z = 3 }
  local hand = twod.sprite { atlas = "character_handGreen", pos = d.start, size = Vec(0, 0.3), z = 5 }
  local weapons = {
    { name = "Sword", atlas = "item_sword", size = Vec(0, 0.7), reach = 1.2, setting = "sword", key = "1" },
    { name = "Bow", atlas = "item_bow", size = Vec(0, 1.2), reach = 0, setting = "bow", key = "2" },
    { name = "Spear", atlas = "item_spear", size = Vec(0, 1.8), reach = 2.0, setting = "spear", key = "3" },
  }
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)
  for i, w in ipairs(weapons) do
    w.sprite = twod.sprite { atlas = w.atlas, pos = d.start, size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == current })
  end
```

### Piece 7: the red beans, the coins and the door

The red beans have gravity too, so they stand on the floor. Coins and the door are pictures; the door is lifted a little (`+ Vec(0, 0.4)`) so it stands on the floor.

```lua
  -- The red beans: two in every chamber but the first, from the dungeon. They stand on the floor and walk towards you when you are near.
  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local body = twod.body { pos = p, size = Vec(0.7, 1.0) }
    enemies[i] = { body = body, sprite = twod.sprite { atlas = "character_roundRed", body = body, size = Vec(0, 1.1), z = 2 }, alive = true }
  end

  -- The coins: five, from the dungeon. The door: where the dungeon says the exit is.
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = twod.sprite { atlas = "tile_coin", pos = p, size = Vec(0, 0.6), z = 1 } } end
  local totalCoins, got = #coins, 0
  twod.sprite { atlas = "tile_door", pos = d.exit + Vec(0, 0.4), size = Vec(0, 1.5), z = 0 }
```

### Piece 8: the keys

**A D** walk, **Space** jumps, **1 2 3** pick sword, bow or spear, **J** attacks, **E** uses the door.

```lua
  -- The controls: rebindable in the game's settings.
  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.jump", "Jump", "Space", "a")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.spear", "Spear", "3")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the door", "E", "y")
```

### Piece 9: the words on the screen

The same screen page as in the other lessons.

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

### Piece 10: the things we remember

`facing` is 1 (right) or -1 (left), `swing` is a little timer for the weapon, `won` becomes true at the end. `beat(e)` removes a beaten red bean's picture and parks its body far away. (The walking speed and the jump are not here any more: they come from the settings, every frame.)

```lua
  local facing, swing, won, hint = 1, 0, false, 0
  local arrows = {}

  local function beat(e)                        -- a red bean is beaten: its picture goes and its body is parked far away
    e.alive = false
    twod.remove(e.sprite)
    twod.position(e.body, -100, -100)
    twod.velocity(e.body, 0, 0)
  end
```

### Piece 11: every frame: walking and jumping

The first two lines read the settings: `s` is what `settings()` says now, and `speed` and `jump` come from the two sliders, so moving a slider changes the game while it runs. Walking changes only the **sideways** speed (`want * speed`) and keeps the **up and down** speed (`vy`), because gravity owns that one. A jump is allowed only when `twod.state(hero).ground` says the bean stands on something: then we give it an upward speed. Keys 1, 2 and 3 only work for weapons that are ticked on; if the weapon in your hand gets switched off, the next one that is on is picked, or none.

```lua
  hook.Add("Tick", "dungeon_game", function(dt)
    local s = settings()                        -- the editor's tick boxes and sliders, as they are now
    local speed, jump = s.speed, s.jump
    local want = 0
    if input.held("move.left") then want = -1 end
    if input.held("move.right") then want = want + 1 end
    if want ~= 0 then facing = want end
    local vx, vy = twod.velocity(hero)
    if won then want = 0 end
    twod.velocity(hero, want * speed, vy)
    if twod.state(hero).ground and input.pressed("move.jump") and not won then twod.velocity(hero, want * speed, jump) end
    if input.pressed("weapon.sword") and s.sword then current = 1 elseif input.pressed("weapon.bow") and s.bow then current = 2
    elseif input.pressed("weapon.spear") and s.spear then current = 3 end
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, w in ipairs(weapons) do if s[w.setting] then current = i; break end end end
    for i, w in ipairs(weapons) do twod.set(w.sprite, { visible = i == current }) end
```

### Piece 12: attacking: sword, bow and spear

J swings the sword, shoots an arrow, or pushes the spear out and back (`reachOut`), if you hold a weapon at all. Each weapon is drawn in a different way so you can tell them apart: the sword is short and swings, the bow stays upright, the spear is long and flat.

```lua
    local hx, hy = twod.position(hero)
    if input.pressed("weapon.attack") and swing <= 0 and not won and current then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = twod.sprite { atlas = "item_arrow", pos = Vec(hx, hy), size = Vec(0, 0.8), z = 4 }, x = hx + facing * 0.6, y = hy, dir = facing, life = 1.2 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    local w = weapons[current] or { name = "Nothing", reach = 0 }
    local reachOut = (current == 3 and swing > 0) and (0.3 + 0.9 * math.sin(t * math.pi)) or 0
    local handPos = Vec(hx + facing * (0.5 + reachOut), hy - 0.1)
    twod.set(hand, { pos = handPos })
    local rot
    if current == 1 then rot = -facing * (swing > 0 and (1.2 - 2.4 * t) or 0.6) elseif current == 2 then rot = 0 else rot = -facing * math.pi / 2 end
    if w.sprite then twod.set(w.sprite, { pos = Vec(handPos.x + (current == 3 and facing * 0.8 or 0), handPos.y + (current == 1 and 0.28 or 0)), rotation = rot, flip = facing < 0 and current ~= 3 }) end
```

### Piece 13: hitting the red beans: jump on them!

The new line is the one starting `elseif s.stomp and vy < -0.5`: if **Jump on enemies** is ticked and the bean is **falling** (`vy` below zero) and is right above a red bean's head, the red bean is beaten and the bean bounces up. Sword and spear hit what is in front within `reach`; arrows hit what they fly into.

```lua
    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        -- Hit it: with the sword or the spear in front of you, with an arrow, or by landing on its head.
        if swing > 0 and w.reach > 0 and (ex - hx) * facing > 0 and math.abs(ex - hx) < w.reach + 0.5 and math.abs(ey - hy) < 1 then beat(e)
        elseif s.stomp and vy < -0.5 and math.abs(ex - hx) < 0.7 and hy > ey + 0.6 and hy < ey + 1.4 then beat(e); twod.velocity(hero, want * speed, 8)    -- jump on it: it is beaten and you bounce
        else
          for _, a in ipairs(arrows) do if math.abs(ex - a.x) < 0.6 and math.abs(ey - a.y) < 0.8 then beat(e); a.life = 0 end end
        end
        if e.alive then
          local _, evy = twod.velocity(e.body)
          if math.abs(ex - hx) < 6 and math.abs(ex - hx) > 0.8 then twod.velocity(e.body, (hx > ex and 1.3 or -1.3), evy) else twod.velocity(e.body, 0, evy) end
        end
      end
    end
    for i = #arrows, 1, -1 do
      local a = arrows[i]
      a.x = a.x + a.dir * 14 * dt
      a.life = a.life - dt
      if twod.tile(d.map, math.floor(a.x), math.floor(a.y)) == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = Vec(a.x, a.y), flip = a.dir < 0 })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end
```

### Piece 14: coins, the door and the 5-coin rule

Same rule as in the other lessons. The top line is built from the settings, so it names only the weapons that are on. The camera sits a little above the bean (`hy + 1`), so you see more of what is ahead.

```lua
    for i = #coins, 1, -1 do
      if math.abs(coins[i].pos.x - hx) < 0.6 and math.abs(coins[i].pos.y - hy) < 0.9 then twod.remove(coins[i].sprite); table.remove(coins, i); got = got + 1 end
    end
    local atDoor = math.abs(d.exit.x - hx) < 1.2 and math.abs(d.exit.y - hy) < 1.5

    local left = 0
    for _, e in ipairs(enemies) do if e.alive then left = left + 1 end end
    local keys = {}
    for _, x in ipairs(weapons) do if s[x.setting] then keys[#keys + 1] = x.key .. " " .. x.name:lower() end end
    if #keys > 0 then keys[#keys + 1] = "J attack" end
    if s.stomp then keys[#keys + 1] = "jump on a bean" end
    ui.text(hud, "top", w.name .. " in hand (" .. (#keys > 0 and table.concat(keys, ", ") or "no weapons: avoid the beans") .. ")   coins " .. got .. "/" .. totalCoins .. "   red beans left " .. left)
    -- The door only opens with every coin: with fewer, the note says how many are missing and E shows a short hint.
    local missing = totalCoins - got
    if atDoor and input.pressed("use.exit") then
      if missing <= 0 then won = true else hint = 2.5 end
    end
    if hint > 0 then hint = hint - dt end
    local note = ""
    if won then note = "Level won!  Coins " .. got .. " of " .. totalCoins
    elseif hint > 0 then note = "The door is locked: collect " .. missing .. " more coin" .. (missing == 1 and "" or "s") .. " first!"
    elseif atDoor then note = missing > 0 and ("Need " .. missing .. " more coin" .. (missing == 1 and "" or "s")) or "Press E to leave" end
    ui.text(hud, "note", note)
    ui.property(hud, "note", "display", note == "" and "none" or "block")
    -- The "Exit (E)" label rides above the door: 1 world unit is 64 pixels here (twod.pixelsPerUnit).
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (d.exit.x - hx) * 64 - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(d.exit.y + 1.6 - (hy + 1)) * 64 - 10))
    twod.camera(hx, hy + 1, 10)
  end)
end
```

### Piece 15: starting the game

The waiting hook, as before: the message while there is no dungeon, then the game.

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

![All fifteen pieces typed and saved](lessons-media/lesson4-b51-typed.jpg)
*All fifteen pieces typed and saved*

## Play it

1. **[proven]** Press **Play**. If the game's title menu shows, choose **Play** on it (or press **Enter**). The bean drops onto the brick floor with the sword in hand.
2. **[proven]** **A D** walk, **Space** jumps, **1 2 3** swap the weapon, **J** attacks. Land on a red bean's head: it is beaten and you bounce (**[theory]** for the head landing).
3. Collect the 5 coins and go to the door. With coins missing, **E** shows a hint; with all five, "Level won!".
4. **Try the settings** **[theory]**: press **F2**, click the game's row at the top of the scene tree, and in the Inspector move
   **Jump strength** to 18, then untick **Spear**. Press **Play**: you jump much higher and key **3** does nothing.

![In Play: the bean on the brick floor with the sword](lessons-media/lesson4-b51-play.jpg)
*In Play: the bean on the brick floor with the sword*

![3, then J: the spear thrust, 17 red beans left](lessons-media/lesson4-b51-spear.jpg)
*3, then J: the spear thrust, 17 red beans left*

## What it looks like (headless, frame-locked)

**[proven]** for the finished script only: it ran without the editor on build 48 on a made side-view dungeon with Kenney's sheet (2026-11-25), with no script error, and this picture was looked at.

![The finished side-scroller game, typed as on this page: the bean with the bow on Kenney's brick (tile 61)](lessons-media/lesson4-headless.jpg)
*The finished side-scroller game, typed as on this page: the bean with the bow on Kenney's brick (tile 61)*

## Make a mistake on purpose, and fix it

The special mistake of this lesson is forgetting gravity.

1. **[proven]** In the **Code** view find `local hero = twod.body { pos = d.start, size = Vec(0.7, 1.0) }`. Add `, gravity = 0` before the last `}`,
   so it reads `{ pos = d.start, size = Vec(0.7, 1.0), gravity = 0 }`. Press ++ctrl+s++.
2. **[proven]** Press **Play**. The bean still walks, but **Space** does nothing: without gravity it never rests on the ground, so the game
   thinks it is in the air (and walking off a ledge, it would stay up there). No message appears in **Problems**: the script is correct, it
   just says "no gravity".
3. **[proven]** Take `, gravity = 0` away again, save, and **Space** jumps again.

For a mistake that *does* show a message, use the one from lesson 2: change `held` into `helld` on the line `if input.held("move.left") then`,
read the rows in **Problems** (a red `attempt to call a nil value (field 'helld')` and a yellow one from the checker) and click the yellow
one: the editor jumps to that line. Fix it and save. **[proven]**

![The click on the yellow row put the cursor on the mistake](lessons-media/lesson4-b51-jumped.jpg)
*The click on the yellow row put the cursor on the mistake*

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

## A moving platform

**Needs build b48 or newer** (the same **New script** button as above). The steps marked **[proven]** were done on build 63 on 2026-11-26 by the in-editor test, on this lesson's finished game. No part does this without code (editor gap G106). A second, short script puts a platform in the first chamber that slides to and fro and carries the bean. It uses Kenney's brick from the sheet you already imported.

1. **[proven]** Open the **Code** view, click **New script**, type `platform` and click **Make**. Click in the text, press ++ctrl+a++ and then **Delete**.
2. **[proven]** Type this and press ++ctrl+s++:

```lua
-- platform.lua: a platform that slides to and fro in the first chamber and carries whoever stands on it.
local lift, middle                              -- the platform, and the middle of its path
local time = 0
hook.Add("Tick", "platform", function(dt)
  local d = twod.dungeon("dungeon")
  if not d then return end                      -- no dungeon made yet
  if not lift then
    middle = d.start + Vec(1.5, 1.0)            -- a little to the right of the start, above the bean
    lift = twod.rigid { kind = "kinematic", pos = middle, size = Vec(2, 0.4) }
    twod.atlas("platform", "spritesheet_default.png", 11, 11)
    twod.sprite { atlas = "platform", frame = 60, rigid = lift, size = Vec(2, 0.4), z = 4,
                  color = { 0.65, 0.55, 0.49 } }    -- brick brown, like the walls
  end
  time = time + dt
  twod.moveTo(lift, middle + Vec(math.sin(time) * 1.5, 0))
end)
```

3. **[proven]** Press **Play**. A brick platform slides above the floor. When it is at the right end of its path, run right with **D** and press **Space** to jump onto it. Let go of the keys: the platform carries you.

![The bean riding the sliding platform](lessons-media/lesson4-b63-platform.jpg)
*Build 63, in the editor's Play: after the jump the platform carries the bean*

| Line | In plain words |
|---|---|
| `twod.rigid { kind = "kinematic", ... }` | A body that moves only as you say; it carries what stands on it. |
| `twod.atlas("platform", "spritesheet_default.png", 11, 11)` | Cut Kenney's sheet into 11 by 11 small pictures. |
| `frame = 60` | The 61st picture, counting from 0: the same brick as the walls. |
| `math.sin(time) * 1.5` | Swings smoothly 1.5 tiles to each side, once every 6 seconds. |

## What you have

A side-scrolling dungeon game with jumping, three weapons, jump-on-enemy and the 5-coin door.

## What is not there yet (so you are not surprised)

- You cannot yet paint platforms by hand into the generated dungeon from the editor's picture (gap in [the gaps list](../lessons/EDITOR-GAPS.md)).
- A bean that falls into a tunnel too narrow for it simply stops; there is no way to climb out except by jumping.

## The whole script

This is the finished file, the kit's script, loading the pictures from `assets/textures/`, where Import puts them. It is only here so you can compare yours with it.

```lua
-- dungeon_game.lua: the side-scroller Scribble Dungeon. Walk and jump through the chambers, collect the coins, beat the red beans with the
-- sword, the bow or the spear, or by jumping on them, and press E at the door.
-- Credit: all pictures are Kenney's Scribble Platformer (https://kenney.nl, CC0, public domain).

twod.pixelsPerUnit(64)                          -- one tile is 64 screen pixels: the 64 pixel pictures are drawn 1 to 1
twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on

-- The game's settings: tick boxes and sliders in the editor (click the game's row at the top of the scene tree; the
-- Inspector shows them). Each is read where it is used, so a change shows at once; tuning.json keeps them.
local function settings()
  return {
    sword = tune.flag("weapons.sword", true, "Sword", "The hero can carry and swing the sword (key 1)."),
    bow = tune.flag("weapons.bow", true, "Bow", "The hero can shoot arrows with the bow (key 2)."),
    spear = tune.flag("weapons.spear", true, "Spear", "The hero can thrust the spear (key 3): the longest reach."),
    stomp = tune.flag("stomp", true, "Jump on enemies", "Landing on a red bean's head beats it, and the hero bounces up."),
    jump = tune.number("jump", 11, 4, 20, "Jump strength", "How fast the hero leaves the ground: higher numbers jump higher."),
    speed = tune.number("speed", 5, 1, 12, "Walk speed", "How many tiles a second the hero walks."),
  }
end
settings()                                      -- declared now, so the editor lists them before a dungeon is made

-- Until a dungeon exists (made in the 2D panel, Dungeon > Side-scroller > Make dungeon) the screen says what to do.
local waiting                                   -- the note, once it is on screen; a title menu never shows it (it is opened by a game frame)
local function waitingNote() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">
  No dungeon yet. Open the 2D panel (Ctrl+Shift+P, type 2D), add the tile picture, choose Side-scroller and press Make dungeon.</div></body></rml>]]) end

local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls, gravity
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  for _, name in ipairs { "character_roundGreen", "character_handGreen", "character_roundRed", "item_sword", "item_bow", "item_spear",
                          "item_arrow", "tile_coin", "tile_door" } do
    picture(name, name .. ".png")
  end

  -- The hero: a body that falls and walks on the tiles (gravity is on in a side view) and the bean picture that follows it.
  local hero = twod.body { pos = d.start, size = Vec(0.7, 1.0) }
  twod.sprite { atlas = "character_roundGreen", body = hero, size = Vec(0, 1.1), z = 3 }
  local hand = twod.sprite { atlas = "character_handGreen", pos = d.start, size = Vec(0, 0.3), z = 5 }
  local weapons = {
    { name = "Sword", atlas = "item_sword", size = Vec(0, 0.7), reach = 1.2, setting = "sword", key = "1" },
    { name = "Bow", atlas = "item_bow", size = Vec(0, 1.2), reach = 0, setting = "bow", key = "2" },
    { name = "Spear", atlas = "item_spear", size = Vec(0, 1.8), reach = 2.0, setting = "spear", key = "3" },
  }
  local current = 1 ---@type integer?   -- the weapon in hand (nil: none)
  for i, w in ipairs(weapons) do
    w.sprite = twod.sprite { atlas = w.atlas, pos = d.start, size = w.size, z = 4 }
    twod.set(w.sprite, { visible = i == current })
  end

  -- The red beans: two in every chamber but the first, from the dungeon. They stand on the floor and walk towards you when you are near.
  local enemies = {}
  for i, p in ipairs(d.enemies) do
    local body = twod.body { pos = p, size = Vec(0.7, 1.0) }
    enemies[i] = { body = body, sprite = twod.sprite { atlas = "character_roundRed", body = body, size = Vec(0, 1.1), z = 2 }, alive = true }
  end

  -- The coins: five, from the dungeon. The door: where the dungeon says the exit is.
  local coins = {}
  for i, p in ipairs(d.coins) do coins[i] = { pos = p, sprite = twod.sprite { atlas = "tile_coin", pos = p, size = Vec(0, 0.6), z = 1 } } end
  local totalCoins, got = #coins, 0
  twod.sprite { atlas = "tile_door", pos = d.exit + Vec(0, 0.4), size = Vec(0, 1.5), z = 0 }

  -- The controls: rebindable in the game's settings.
  input.define("move.left", "Walk left", "A", "dpad_left")
  input.define("move.right", "Walk right", "D", "dpad_right")
  input.define("move.jump", "Jump", "Space", "a")
  input.define("weapon.sword", "Sword", "1")
  input.define("weapon.bow", "Bow", "2")
  input.define("weapon.spear", "Spear", "3")
  input.define("weapon.attack", "Attack", "J", "x")
  input.define("use.exit", "Use the door", "E", "y")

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

  local facing, swing, won, hint = 1, 0, false, 0
  local arrows = {}

  local function beat(e)                        -- a red bean is beaten: its picture goes and its body is parked far away
    e.alive = false
    twod.remove(e.sprite)
    twod.position(e.body, -100, -100)
    twod.velocity(e.body, 0, 0)
  end

  hook.Add("Tick", "dungeon_game", function(dt)
    local s = settings()                        -- the editor's tick boxes and sliders, as they are now
    local speed, jump = s.speed, s.jump
    local want = 0
    if input.held("move.left") then want = -1 end
    if input.held("move.right") then want = want + 1 end
    if want ~= 0 then facing = want end
    local vx, vy = twod.velocity(hero)
    if won then want = 0 end
    twod.velocity(hero, want * speed, vy)
    if twod.state(hero).ground and input.pressed("move.jump") and not won then twod.velocity(hero, want * speed, jump) end
    if input.pressed("weapon.sword") and s.sword then current = 1 elseif input.pressed("weapon.bow") and s.bow then current = 2
    elseif input.pressed("weapon.spear") and s.spear then current = 3 end
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, w in ipairs(weapons) do if s[w.setting] then current = i; break end end end
    for i, w in ipairs(weapons) do twod.set(w.sprite, { visible = i == current }) end

    local hx, hy = twod.position(hero)
    if input.pressed("weapon.attack") and swing <= 0 and not won and current then
      swing = 0.3
      if current == 2 then arrows[#arrows + 1] = { sprite = twod.sprite { atlas = "item_arrow", pos = Vec(hx, hy), size = Vec(0, 0.8), z = 4 }, x = hx + facing * 0.6, y = hy, dir = facing, life = 1.2 } end
    end
    local t = swing > 0 and (0.3 - swing) / 0.3 or 0
    if swing > 0 then swing = swing - dt end
    local w = weapons[current] or { name = "Nothing", reach = 0 }
    local reachOut = (current == 3 and swing > 0) and (0.3 + 0.9 * math.sin(t * math.pi)) or 0
    local handPos = Vec(hx + facing * (0.5 + reachOut), hy - 0.1)
    twod.set(hand, { pos = handPos })
    local rot
    if current == 1 then rot = -facing * (swing > 0 and (1.2 - 2.4 * t) or 0.6) elseif current == 2 then rot = 0 else rot = -facing * math.pi / 2 end
    if w.sprite then twod.set(w.sprite, { pos = Vec(handPos.x + (current == 3 and facing * 0.8 or 0), handPos.y + (current == 1 and 0.28 or 0)), rotation = rot, flip = facing < 0 and current ~= 3 }) end

    for _, e in ipairs(enemies) do
      if e.alive then
        local ex, ey = twod.position(e.body)
        -- Hit it: with the sword or the spear in front of you, with an arrow, or by landing on its head.
        if swing > 0 and w.reach > 0 and (ex - hx) * facing > 0 and math.abs(ex - hx) < w.reach + 0.5 and math.abs(ey - hy) < 1 then beat(e)
        elseif s.stomp and vy < -0.5 and math.abs(ex - hx) < 0.7 and hy > ey + 0.6 and hy < ey + 1.4 then beat(e); twod.velocity(hero, want * speed, 8)    -- jump on it: it is beaten and you bounce
        else
          for _, a in ipairs(arrows) do if math.abs(ex - a.x) < 0.6 and math.abs(ey - a.y) < 0.8 then beat(e); a.life = 0 end end
        end
        if e.alive then
          local _, evy = twod.velocity(e.body)
          if math.abs(ex - hx) < 6 and math.abs(ex - hx) > 0.8 then twod.velocity(e.body, (hx > ex and 1.3 or -1.3), evy) else twod.velocity(e.body, 0, evy) end
        end
      end
    end
    for i = #arrows, 1, -1 do
      local a = arrows[i]
      a.x = a.x + a.dir * 14 * dt
      a.life = a.life - dt
      if twod.tile(d.map, math.floor(a.x), math.floor(a.y)) == d.wallTile then a.life = 0 end
      twod.set(a.sprite, { pos = Vec(a.x, a.y), flip = a.dir < 0 })
      if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
    end

    for i = #coins, 1, -1 do
      if math.abs(coins[i].pos.x - hx) < 0.6 and math.abs(coins[i].pos.y - hy) < 0.9 then twod.remove(coins[i].sprite); table.remove(coins, i); got = got + 1 end
    end
    local atDoor = math.abs(d.exit.x - hx) < 1.2 and math.abs(d.exit.y - hy) < 1.5

    local left = 0
    for _, e in ipairs(enemies) do if e.alive then left = left + 1 end end
    local keys = {}
    for _, x in ipairs(weapons) do if s[x.setting] then keys[#keys + 1] = x.key .. " " .. x.name:lower() end end
    if #keys > 0 then keys[#keys + 1] = "J attack" end
    if s.stomp then keys[#keys + 1] = "jump on a bean" end
    ui.text(hud, "top", w.name .. " in hand (" .. (#keys > 0 and table.concat(keys, ", ") or "no weapons: avoid the beans") .. ")   coins " .. got .. "/" .. totalCoins .. "   red beans left " .. left)
    -- The door only opens with every coin: with fewer, the note says how many are missing and E shows a short hint.
    local missing = totalCoins - got
    if atDoor and input.pressed("use.exit") then
      if missing <= 0 then won = true else hint = 2.5 end
    end
    if hint > 0 then hint = hint - dt end
    local note = ""
    if won then note = "Level won!  Coins " .. got .. " of " .. totalCoins
    elseif hint > 0 then note = "The door is locked: collect " .. missing .. " more coin" .. (missing == 1 and "" or "s") .. " first!"
    elseif atDoor then note = missing > 0 and ("Need " .. missing .. " more coin" .. (missing == 1 and "" or "s")) or "Press E to leave" end
    ui.text(hud, "note", note)
    ui.property(hud, "note", "display", note == "" and "none" or "block")
    -- The "Exit (E)" label rides above the door: 1 world unit is 64 pixels here (twod.pixelsPerUnit).
    ui.property(hud, "exit", "margin-left", string.format("%.1fpx", (d.exit.x - hx) * 64 - 36))
    ui.property(hud, "exit", "margin-top", string.format("%.1fpx", -(d.exit.y + 1.6 - (hy + 1)) * 64 - 10))
    twod.camera(hx, hy + 1, 10)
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
