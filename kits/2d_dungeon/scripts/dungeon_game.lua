-- dungeon_game.lua: Scribble Dungeon in three views. One game for a top-down, an isometric and a side-scroller dungeon: it reads the view the
-- dungeon was made in (2D panel > Dungeon > View). Collect the 5 coins, beat the red beans with the sword, the bow or the spear (in the side view also
-- by jumping on them), and press E at the door once you have all 5 coins.
-- Credit: all pictures are Kenney's Scribble Dungeons and Scribble Platformer (https://kenney.nl, CC0, public domain); the licence files are in scripts/kenney/.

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
-- A friend who got the exported game never sees the editor's instructions.   -- kit only
if khy.exported() then waitingNote = function() return ui.open([[<rml><head><style>body { width: 100%; height: 100%; font-family: Noto Sans; }</style></head><body><div style="position: absolute; display: block; top: 40%; left: 10%; width: 80%; font-size: 26dp; color: #2b2622; text-align: center;">This game has no level yet. Ask the person who sent it to you to make one and send the game again.</div></body></rml>]]) end end   -- kit only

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
  picture("hero", "kenney/green_character.png")
  picture("hand", "kenney/green_hand.png")
  picture("enemy", "kenney/red_character.png")
  picture("sword", "kenney/weapon_sword.png")
  picture("bow", "kenney/weapon_bow.png")
  picture("spear", "kenney/weapon_spear.png")
  picture("arrow", "kenney/weapon_arrow.png")
  picture("coin", "kenney/tile_coin.png")
  picture("door", "kenney/tile_door.png")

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
    <div id="credit">Art and sounds: Kenney (kenney.nl), CC0</div>
  </body></rml>]])

  local facing = Vec(1, 0)                        -- which way the hero looks
  local swing, won, hint = 0, false, 0
  local arrows = {}

  local stepT, steps, heard = 0, 0, 0   -- sound
  local function beat(e)                          -- a red bean is beaten: its picture goes and its body is parked far away
    e.alive = false
    sfx("impactPunch_medium_000")   -- sound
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
    if side and twod.state(hero).ground and input.pressed("move.jump") and not won then sfx("phaseJump1", 0.5) end   -- sound
    stepT = stepT - dt   -- sound
    if want:length() > 0 and not won and stepT <= 0 and (not side or twod.state(hero).ground) then stepT, steps = 0.32, steps % 3 + 1; sfx("footstep_concrete_00" .. (steps - 1), 0.35) end   -- sound
    for i, x in ipairs(weapons) do if input.pressed("weapon." .. x.setting) and s[x.setting] then current = i end end
    for _, x in ipairs(weapons) do if input.pressed("weapon." .. x.setting) then sfx("click_001", 0.6) end end   -- sound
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
      sfx(current == 2 and "pluck_001" or "knifeSlice", 0.7)   -- sound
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
    if got > heard then heard = got; sfx("handleCoins") end   -- sound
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
      if missing <= 0 then sfx("doorOpen_1"); sfx("threeTone1", 0.6) else sfx("click_001", 0.6) end   -- sound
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
-- In this kit the note also comes while the game waits (in the editor, behind a title menu): Think runs every frame, so it is there whenever the dungeon is not.   -- kit only
hook.Add("Think", "dungeon_note", function() if signature then return end local d = twod.dungeon("dungeon") if d and waiting then ui.close(waiting); waiting = nil elseif not d and not waiting then waiting = waitingNote() end end)   -- kit only
