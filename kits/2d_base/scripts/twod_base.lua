-- Credit: all pictures are Kenney's Scribble Platformer, https://kenney.nl (CC0, public domain); Kenney asks for no credit, we give it (original: CC0).
-- twod_base.lua: the 2D base kit. A tile level, a bean who walks and jumps, three weapons and a camera that follows.
-- All the art is Kenney's Scribble Platformer (kenney.nl, CC0): see kenney/License.txt and the line at the bottom of the screen.
-- Change the level by editing `rows` (or paint it in the editor's 2D panel). The whole 2D toolkit is in the manual:
-- Help > Manual, "2D" (docs/TWO_D.md).

twod.background(0.94, 0.93, 0.9)                            -- the paper the scribbles are drawn on
-- Sounds are Kenney's (CC0), in assets/sounds/kenney/.   -- sound
local function sfx(name, volume) audio.play("assets/sounds/kenney/" .. name .. ".ogg", { volume = volume or 0.8, category = "effects" }) end   -- sound
-- Hand-drawn art: smooth = true blends its pixels (pixel art would leave it off); one tile is 64 screen pixels, so every 64 pixel picture is drawn 1 to 1.
twod.pixelsPerUnit(64)
twod.atlas("tiles", "kenney/kenney_tiles.png", 2, 1, { smooth = true })        -- cell 0 brick, cell 1 stone
-- Every other picture is one 64 pixel picture: an atlas of one cell. A sprite size with a 0 keeps the picture's proportions.
for _, name in ipairs { "character_roundGreen", "character_handGreen", "character_roundRed", "item_sword", "item_bow", "item_spear",
                        "item_arrow", "tile_coin", "tile_door" } do
  twod.atlas(name, "kenney/" .. name .. ".png", 1, 1, { smooth = true })
end

-- The level, top row first: # brick, = a stone ledge you jump up through, . empty.
twod.tilemap { atlas = "tiles", legend = "#=", oneway = "=",
  rows = {
    "#..............................#",
    "#..............................#",
    "#.............====.............#",
    "#..............................#",
    "#.......===..........===.......#",
    "#..............................#",
    "#..............................#",
    "#..............................#",
    "################################",
  } }

-- The hero: a body that walks on the tiles and the bean picture that follows it. Bodies are boxes, so the bean is a box too.
local hero = twod.body { pos = Vec(3, 2), size = Vec(0.7, 1.0) }
twod.sprite { atlas = "character_roundGreen", body = hero, size = Vec(0, 1.1), anchor = Vec(0.5, 0.5), z = 2 }
local hand = twod.sprite { atlas = "character_handGreen", pos = Vec(3, 2), size = Vec(0, 0.3), z = 4 }

-- Three weapons, each a different shape you can tell apart: the sword (a blade), the bow (an arc) and the spear (a long shaft).
-- reach: how far it hits in front of the bean. size: the picture's width and height in tiles.
local weapons = {
  { name = "Sword", atlas = "item_sword", size = Vec(0, 0.7), reach = 1.2 },
  { name = "Bow",   atlas = "item_bow",   size = Vec(0, 1.2), reach = 0 },
  { name = "Spear", atlas = "item_spear", size = Vec(0, 1.8), reach = 2.0 },
}
local current = 1
for i, w in ipairs(weapons) do
  w.sprite = twod.sprite { atlas = w.atlas, pos = Vec(3, 2), size = w.size, z = 3 }
  twod.set(w.sprite, { visible = i == current })   -- only the weapon in hand shows
end

-- Something to fight and something to collect.
local enemyBody = twod.body { pos = Vec(14, 2), size = Vec(0.7, 1.0), static = false }
local enemy = twod.sprite { atlas = "character_roundRed", body = enemyBody, size = Vec(0, 1.1), z = 2 }
local coins = {}
for i, x in ipairs { 9, 13, 18, 26 } do coins[i] = { x = x, y = (i % 2 == 0) and 4 or 2.2, sprite = twod.sprite { atlas = "tile_coin", pos = Vec(x, (i % 2 == 0) and 4 or 2.2), size = Vec(0, 0.6), z = 1 } } end
twod.sprite { atlas = "tile_door", pos = Vec(29, 1.5), size = Vec(0, 1.5), z = 0 }

-- The controls: rebindable in the game's settings.
input.define("move.left", "Walk left", "A", "dpad_left")
input.define("move.right", "Walk right", "D", "dpad_right")
input.define("move.jump", "Jump", "Space", "a")
input.define("weapon.sword", "Sword", "1")
input.define("weapon.bow", "Bow", "2")
input.define("weapon.spear", "Spear", "3")
input.define("weapon.attack", "Attack", "J", "x")

-- The words on screen: the weapon in hand, the coins, and the credit line Kenney's licence is thanked by.
local hud = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #2b2622; }
  div { display: block; }
  #top { position: absolute; top: 12dp; left: 16dp; font-size: 20dp; }
  #credit { position: absolute; bottom: 8dp; left: 16dp; font-size: 16dp; color: #4a443e; padding: 3dp 10dp; background-color: #f8f6f2ee; border-radius: 6dp; }
</style></head><body>
  <div id="top"></div>
  <div id="credit">Art and sounds: Kenney (kenney.nl), CC0</div>
</body></rml>]])

local speed, jump = 5, 11
local facing = 1       -- 1 right, -1 left
local swing = 0        -- seconds left of an attack, 0 when not attacking
local arrows = {}      -- arrows in flight: { sprite, x, y, dir, life }
local score, enemyAlive = 0, true

-- Beating the red bean: its picture goes and its body is parked far away (twod.remove takes sprites by id; a body's number is a different
-- kind of number, so never hand a body to it: it could take a sprite that has the same number).
local stepT, steps = 0, 0   -- sound
local function defeat()
  enemyAlive = false
  sfx("impactPunch_medium_000")   -- sound
  twod.remove(enemy)
  twod.position(enemyBody, -50, -50)
  twod.velocity(enemyBody, 0, 0)
end

local function pick(i)
  twod.set(weapons[current].sprite, { visible = false })
  current = i
  twod.set(weapons[current].sprite, { visible = true })
end

hook.Add("Tick", "twod_base.hero", function(dt)
  local want = 0
  if input.held("move.left") then want = -1 end
  if input.held("move.right") then want = want + 1 end
  if want ~= 0 then facing = want end
  local _, vy = twod.velocity(hero)
  twod.velocity(hero, want * speed, vy)
  if twod.state(hero).ground and input.pressed("move.jump") then twod.velocity(hero, want * speed, jump) end
  if twod.state(hero).ground and input.pressed("move.jump") then sfx("phaseJump1", 0.5) end   -- sound
  stepT = stepT - dt   -- sound
  if want ~= 0 and stepT <= 0 and twod.state(hero).ground then stepT, steps = 0.32, steps % 3 + 1; sfx("footstep_concrete_00" .. (steps - 1), 0.35) end   -- sound
  if input.pressed("weapon.sword") then pick(1) elseif input.pressed("weapon.bow") then pick(2) elseif input.pressed("weapon.spear") then pick(3) end
  if input.pressed("weapon.sword") or input.pressed("weapon.bow") or input.pressed("weapon.spear") then sfx("click_001", 0.6) end   -- sound

  local hx, hy = twod.position(hero)
  local w = weapons[current]
  -- Attack: the sword swings, the spear thrusts, the bow lets an arrow fly.
  if input.pressed("weapon.attack") and swing <= 0 then
    swing = 0.3
    sfx(current == 2 and "pluck_001" or "knifeSlice", 0.7)   -- sound
    if current == 2 then arrows[#arrows + 1] = { sprite = twod.sprite { atlas = "item_arrow", pos = Vec(hx, hy), size = Vec(0, 0.8), z = 3 }, x = hx + facing * 0.6, y = hy, dir = facing, life = 1.2 } end
  end
  local t = swing > 0 and (0.3 - swing) / 0.3 or 0                      -- 0 to 1 through the attack
  if swing > 0 then swing = swing - dt end
  -- The hand and the weapon in front of the bean.
  local reachOut = (current == 3 and swing > 0) and (0.3 + 0.9 * math.sin(t * math.pi)) or 0
  local handPos = Vec(hx + facing * (0.5 + reachOut), hy - 0.1)
  twod.set(hand, { pos = handPos })
  local rot
  if current == 1 then rot = -facing * (swing > 0 and (1.2 - 2.4 * t) or 0.6)       -- sword: upright, swings down through the attack
  elseif current == 2 then rot = 0                                                    -- bow: upright arc
  else rot = -facing * math.pi / 2 end                                                -- spear: pointing forward
  twod.set(w.sprite, { pos = Vec(handPos.x + (current == 3 and facing * 0.8 or 0), handPos.y + (current == 1 and 0.28 or 0)), rotation = rot, flip = facing < 0 and current ~= 3 })

  -- Hits: a sword or spear hits what is within its reach in front of the bean; an arrow hits what it flies into.
  local ex, ey = twod.position(enemyBody)
  if enemyAlive and swing > 0 and w.reach > 0 and (ex - hx) * facing > 0 and math.abs(ex - hx) < w.reach + 0.5 and math.abs(ey - hy) < 1 then
    defeat()
  end
  for i = #arrows, 1, -1 do
    local a = arrows[i]
    a.x = a.x + a.dir * 14 * dt
    a.life = a.life - dt
    twod.set(a.sprite, { pos = Vec(a.x, a.y), flip = a.dir < 0 })
    if enemyAlive and math.abs(ex - a.x) < 0.6 and math.abs(ey - a.y) < 0.8 then defeat(); a.life = 0 end
    if a.life <= 0 then twod.remove(a.sprite); table.remove(arrows, i) end
  end
  local before = score   -- sound
  -- Coins: walk into one.
  for i = #coins, 1, -1 do
    local c = coins[i]
    if math.abs(c.x - hx) < 0.6 and math.abs(c.y - hy) < 0.9 then twod.remove(c.sprite); table.remove(coins, i); score = score + 1 end
  end
  if score > before then sfx("handleCoins") end   -- sound
  ui.text(hud, "top", w.name .. " in hand (1 sword, 2 bow, 3 spear, J attack)   coins " .. score)
  -- The camera follows the hero (the zoom is whole pixels: twod.pixelsPerUnit above).
  twod.camera(math.max(8, math.min(24, hx)), 5, 10)
end)
