-- dungeon_game.lua: the side-scroller Scribble Dungeon. Walk and jump through the chambers, collect the coins, beat the red beans with the
-- sword, the bow or the spear, or by jumping on them, and press E at the door.
-- Credit: all pictures are Kenney's Scribble Platformer (https://kenney.nl, CC0, public domain); the licence file is in scripts/kenney/.

twod.pixelsPerUnit(64)                          -- one tile is 64 screen pixels: the 64 pixel pictures are drawn 1 to 1
twod.background(0.94, 0.93, 0.9)                -- the paper the scribbles are drawn on
-- Sounds are Kenney's (CC0), in assets/sounds/kenney/.   -- sound
local function sfx(name, volume) audio.play("assets/sounds/kenney/" .. name .. ".ogg", { volume = volume or 0.8, category = "effects" }) end   -- sound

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
-- A friend who got the exported game never sees the editor's instructions.   -- kit only
if khy.exported() then waitingNote = function() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">This game has no level yet. Ask the person who sent it to you to make one and send the game again.</div></body></rml>]]) end end   -- kit only

local function start(d)                         -- d: the dungeon: start, exit, enemies, coins, walls, gravity
  local function picture(name, file) twod.atlas(name, file, 1, 1, { smooth = true }) end
  for _, name in ipairs { "character_roundGreen", "character_handGreen", "character_roundRed", "item_sword", "item_bow", "item_spear",
                          "item_arrow", "tile_coin", "tile_door" } do
    picture(name, "kenney/" .. name .. ".png")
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
  <div id="credit">Art and sounds: Kenney (kenney.nl), CC0</div>
</body></rml>]])

  local facing, swing, won, hint = 1, 0, false, 0
  local arrows = {}

  local stepT, steps, heard = 0, 0, 0   -- sound
  local function beat(e)                        -- a red bean is beaten: its picture goes and its body is parked far away
    e.alive = false
    sfx("impactPunch_medium_000")   -- sound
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
    if twod.state(hero).ground and input.pressed("move.jump") and not won then sfx("phaseJump1", 0.5) end   -- sound
    stepT = stepT - dt   -- sound
    if want ~= 0 and not won and stepT <= 0 and twod.state(hero).ground then stepT, steps = 0.32, steps % 3 + 1; sfx("footstep_concrete_00" .. (steps - 1), 0.35) end   -- sound
    if input.pressed("weapon.sword") and s.sword then current = 1 elseif input.pressed("weapon.bow") and s.bow then current = 2
    elseif input.pressed("weapon.spear") and s.spear then current = 3 end
    if input.pressed("weapon.sword") or input.pressed("weapon.bow") or input.pressed("weapon.spear") then sfx("click_001", 0.6) end   -- sound
    -- A weapon switched off in the settings can't be in hand: the next one that is on, or none.
    if current and not s[weapons[current].setting] then current = nil end
    if not current then for i, w in ipairs(weapons) do if s[w.setting] then current = i; break end end end
    for i, w in ipairs(weapons) do twod.set(w.sprite, { visible = i == current }) end

    local hx, hy = twod.position(hero)
    if input.pressed("weapon.attack") and swing <= 0 and not won and current then
      swing = 0.3
      sfx(current == 2 and "pluck_001" or "knifeSlice", 0.7)   -- sound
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
    if got > heard then heard = got; sfx("handleCoins") end   -- sound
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
      if missing <= 0 then sfx("doorOpen_1"); sfx("threeTone1", 0.6) else sfx("click_001", 0.6) end   -- sound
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
-- In this kit the note also comes while the game waits (in the editor, behind a title menu): Think runs every frame, so it is there whenever the dungeon is not.   -- kit only
hook.Add("Think", "dungeon_note", function() if started then return end local d = twod.dungeon("dungeon") if d and waiting then ui.close(waiting); waiting = nil elseif not d and not waiting then waiting = waitingNote() end end)   -- kit only
