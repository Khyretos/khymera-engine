-- A night in the cave: the 2D toolkit's whole kit in one small scene
-- (ENG-F19, docs/TWO_D.md). A Tiled level with ramps and a plank, a hero
-- who walks it by himself (or by you: A/D or the left stick, Space or A to
-- jump), crates and a ball on Box2D, a seesaw, and lamps that light every
-- pixel through normal maps.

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

local hero, heroSprite, torch
local crates = {}
for _, o in ipairs(level.objects) do
  if o.type == "spawn" then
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
  end
end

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

local dir, idle, t = 1, 0, 0
hook.Add("Tick", "cave.walk", function(dt)
  t = t + dt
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
  twod.camera(math.max(8, math.min(level.width - 8, p.x)), 6, 12)
end)
