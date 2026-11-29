-- dungeon_game.lua: the isometric Scribble Dungeon. Collect the coins, beat the red beans with the sword or the bow, press E at the stairs.
-- Everything moves on the dungeon's flat top-down grid (where the walls stop you); each picture is drawn at twod.isoScreen of its place on it.
-- Credit: all pictures are Kenney's Scribble Dungeons (https://kenney.nl, CC0, public domain); the licence file is in scripts/kenney/.

twod.pixelsPerUnit(32)                          -- a tile's diamond is 64 screen pixels wide: Kenney's 64 pixel tiles are drawn 1 to 1 across
twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on
-- Sounds are Kenney's (CC0), in assets/sounds/kenney/.   -- sound
local function sfx(name, volume) audio.play("assets/sounds/kenney/" .. name .. ".ogg", { volume = volume or 0.8, category = "effects" }) end   -- sound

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
-- A friend who got the exported game never sees the editor's instructions.   -- kit only
if khy.exported() then waitingNote = function() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">This game has no level yet. Ask the person who sent it to you to make one and send the game again.</div></body></rml>]]) end end   -- kit only

local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls (all on the flat grid)
  local function screen(p) return twod.isoScreen("dungeon", p) or p end   -- where a point of the grid is drawn
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  picture("hero", "kenney/green_character.png")
  picture("hand", "kenney/green_hand.png")
  picture("enemy", "kenney/red_character.png")
  picture("sword", "kenney/weapon_sword.png")
  picture("bow", "kenney/weapon_bow.png")
  picture("arrow", "kenney/weapon_arrow.png")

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
  picture("door", "kenney/tile_door.png")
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
  <div id="credit">Art and sounds: Kenney (kenney.nl), CC0</div>
</body></rml>]])

  local facing = Vec(1, 0)                      -- which way the hero looks, on the flat grid
  local swing, won, hint = 0, false, 0
  local arrows = {}

  local stepT, steps, heard = 0, 0, 0   -- sound
  local function beat(e)
    e.alive = false
    sfx("impactPunch_medium_000")   -- sound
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
    stepT = stepT - dt   -- sound
    if want:length() > 0 and not won and stepT <= 0 then stepT, steps = 0.32, steps % 3 + 1; sfx("footstep_concrete_00" .. (steps - 1), 0.35) end   -- sound
    if input.pressed("weapon.sword") and s.sword then current = 1 elseif input.pressed("weapon.bow") and s.bow then current = 2 end
    if input.pressed("weapon.sword") or input.pressed("weapon.bow") then sfx("click_001", 0.6) end   -- sound
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, x in ipairs(weapons) do if s[x.setting] then current = i; break end end end
    for i, x in ipairs(weapons) do twod.set(x.sprite, { visible = i == current }) end

    local hx, hy = twod.position(hero)
    local hp = Vec(hx, hy)
    twod.set(heroSprite, { pos = screen(hp) })
    if current and input.pressed("weapon.attack") and swing <= 0 and not won then
      swing = 0.3
      sfx(current == 2 and "pluck_001" or "knifeSlice", 0.7)   -- sound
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
    if got > heard then heard = got; sfx("handleCoins") end   -- sound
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
      if missing <= 0 then sfx("doorOpen_1"); sfx("threeTone1", 0.6) else sfx("click_001", 0.6) end   -- sound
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
-- In this kit the note also comes while the game waits (in the editor, behind a title menu): Think runs every frame, so it is there whenever the dungeon is not.   -- kit only
hook.Add("Think", "dungeon_note", function() if started then return end local d = twod.dungeon("dungeon") if d and d.view ~= "isometric" then d = nil end if d and waiting then ui.close(waiting); waiting = nil elseif not d and not waiting then waiting = waitingNote() end end)   -- kit only
