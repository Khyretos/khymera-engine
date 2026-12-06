-- A night in the cave: the 2D toolkit's whole kit in one small scene
-- (ENG-F19, docs/TWO_D.md). A Tiled level with ramps and a plank, a hero
-- who walks it by himself (or by you: A/D or the left stick, Space or A to
-- jump), crates and a ball on Box2D, a seesaw, and lamps that light every
-- pixel through normal maps. Climb the crates, cross the pit and press E at
-- the lit door on the far right to get out.

local level = assert(twod.tiled("cave.tmj", { tile = 1 }))
twod.background(table.unpack(level.background))
twod.atlas("art", "tiles.png", 4, 2, { normal = "tiles_n.png" })
twod.ambient(0.12, 0.12, 0.16)

-- Far wall: a parallax layer of the backdrop, dim, behind everything.
twod.atlas("backdrop", "backdrop.png", 1, 1, { smooth = true })
local rows = {}
for y = 1, 4 do rows[y] = string.rep("b", 16) end
twod.tilemap { atlas = "backdrop", legend = "b", rows = rows, tile = 4, origin = Vec(-16, -2), z = -1, parallax = 0.5, color = { 0.6, 0.6, 0.7 } }

local function hexColor(text)
  local a, r, g, b = text:match("#(%x%x)(%x%x)(%x%x)(%x%x)")
  if not a then r, g, b = text:match("#(%x%x)(%x%x)(%x%x)") end
  return Vec(tonumber(r, 16) / 255, tonumber(g, 16) / 255, tonumber(b, 16) / 255)
end

local hero, heroSprite, torch, spawnAt, exitAt
local crates = {}
for _, o in ipairs(level.objects) do
  if o.type == "spawn" then
    spawnAt = o.pos
    hero = twod.body { pos = o.pos, size = Vec(0.6, 0.9) }
    heroSprite = twod.sprite { atlas = "art", frame = 6, body = hero, size = Vec(1, 1), anchor = Vec(0.5, 0.45), z = 2 }
    torch = twod.light { pos = o.pos, color = Vec(1, 0.8, 0.5), intensity = 0.9, radius = 4, height = 0.6, shadows = true }
  elseif o.type == "lamp" then
    twod.light { pos = o.pos, color = hexColor(o.props.color), intensity = 1.4, radius = 9, height = 1.2, shadows = true }
  elseif o.type == "crates" then
    -- A little stack of crates and a ball on top.
    for i = 0, 2 do
      for j = 0, 2 - i do
        local c = twod.rigid { pos = o.pos + Vec(j - 1 + i * 0.5, i - 1), size = Vec(0.95, 0.95), density = 0.6 }
        twod.sprite { atlas = "art", frame = 4, rigid = c, size = Vec(0.95, 0.95) }
        crates[#crates + 1] = c
      end
    end
    local ball = twod.rigid { shape = "circle", radius = 0.4, pos = o.pos + Vec(0, 2.5), bounce = 0.5, density = 0.3 }
    twod.sprite { atlas = "art", frame = 5, rigid = ball, size = Vec(0.8, 0.8) }
  elseif o.type == "exit" then
    -- The way out: a doorway in the wall with daylight in it, and its glow.
    exitAt = o.pos
    twod.sprite { pos = o.pos + Vec(0, 0.8), size = Vec(1.3, 1.7), color = { 0.24, 0.16, 0.1 }, z = 0 }
    twod.sprite { pos = o.pos + Vec(0, 0.75), size = Vec(1, 1.5), color = { 1, 0.93, 0.7 }, z = 0.5, unlit = true }
    twod.light { pos = o.pos + Vec(-0.6, 1.2), color = Vec(1, 0.9, 0.65), intensity = 1.3, radius = 5, height = 0.8, shadows = true }
  end
end
-- The view stays inside the cave, whatever the window's shape.
twod.bounds(0, 0, level.width, level.height)

-- A seesaw on the right-hand hill top, and a lamp on a rope swinging above the pit.
local plank = twod.rigid { pos = Vec(26.5, 5.6), size = Vec(4, 0.25), color = { 0.55, 0.38, 0.22 } }
twod.joint { type = "hinge", a = 0, b = plank, anchor = Vec(26.5, 5.5), limit = { -0.4, 0.4 } }
local swing = twod.rigid { shape = "circle", radius = 0.25, pos = Vec(21.5, 6), color = { 1, 0.9, 0.6 }, density = 2 }
twod.joint { type = "rope", a = 0, b = swing, anchor = Vec(23, 10) }
twod.push(swing, Vec(3, 0))
local swingLight = twod.light { pos = Vec(21.5, 6), color = Vec(1, 0.85, 0.6), intensity = 1.2, radius = 6, height = 0.8, shadows = true }

input.define("cave.left", "Walk left", "A", "dpad_left")
input.define("cave.right", "Walk right", "D", "dpad_right")
input.define("cave.jump", "Jump", "Space", "a")
input.define("cave.use", "Go through the door", "E", "x")

-- A line at the door, and the win screen.
local screen = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f2f4f8; }
  div { display: block; }
  #prompt { position: absolute; left: 0; right: 0; bottom: 12%; text-align: center; font-size: 24dp; }
  #prompt span { padding: 8dp 16dp; background-color: #10141ecc; border-radius: 8dp; }
  #win { position: absolute; left: 25%; top: 28%; width: 50%; padding: 28dp; text-align: center; background-color: #10141ee6; border-radius: 14dp; }
  #title { font-size: 44dp; color: #ffd36b; }
  #line { font-size: 22dp; margin-top: 12dp; }
  #again { font-size: 18dp; color: #9aa3b8; margin-top: 18dp; }
  .hidden { display: none; }
</style></head>
<body>
  <div id="prompt" class="hidden"><span>Press E to leave the cave</span></div>
  <div id="win" class="hidden"><div id="title">You made it out!</div><div id="line"></div><div id="again">Press E to go back in</div></div>
</body>
</rml>]])

local dir, idle, t, won, startedAt = 1, 0, 0, false, 0
hook.Add("Tick", "cave.walk", function(dt)
  t = t + dt
  if won then
    if input.pressed("cave.use") then
      -- Back to the start.
      won = false
      twod.position(hero, spawnAt.x, spawnAt.y)
      twod.velocity(hero, 0, 0)
      startedAt = t
      ui.class(screen, "win", "hidden", true)
    end
    return
  end
  local want = 0
  if input.held("cave.left") then want = -1 end
  if input.held("cave.right") then want = want + 1 end
  if want ~= 0 then idle = 0 else idle = idle + dt end
  -- Nobody playing: he walks back and forth by himself.
  if idle > 1 then
    if twod.state(hero).wall then dir = -dir end
    want = dir
  end
  local _, vy = twod.velocity(hero)
  twod.velocity(hero, want * 4, vy)
  if twod.state(hero).ground and input.pressed("cave.jump") then twod.velocity(hero, want * 4, 11) end
  if want ~= 0 then
    twod.set(heroSprite, { flip = want < 0 })
    twod.animate(heroSprite, { frames = { 6, 7 }, fps = 6 })
  else
    twod.animate(heroSprite)
    twod.set(heroSprite, { frame = 6 })
  end
  local x, y = twod.position(hero)
  local p = Vec(x, y)
  twod.lightAt(torch, p + Vec(0.3 * (want < 0 and -1 or 1), 0.2))
  twod.lightAt(swingLight, twod.where(swing))
  twod.camera(p.x, 6, 12)
  -- At the door: E (or X on a pad) takes him out.
  local atDoor = exitAt and math.abs(p.x - exitAt.x) < 0.9 and math.abs(p.y - exitAt.y - 0.45) < 0.6
  ui.class(screen, "prompt", "hidden", not atDoor)
  if atDoor and input.pressed("cave.use") then
    won = true
    ui.class(screen, "prompt", "hidden", true)
    ui.text(screen, "line", string.format("Out in %.0f seconds.", t - startedAt))
    ui.class(screen, "win", "hidden", false)
  end
end)
