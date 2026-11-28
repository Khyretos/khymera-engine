-- bullets.lua: bullets that go through what they hit by what it is made of (bullet.fire, docs/MATERIALS.md
-- "bullet_limit"). A shipping container of 2 mm steel (the roof left off so you can see in), a cardboard box behind
-- it and a concrete block. The front wall is drawn as glass so you can see in; to a bullet it is steel. Shots cross it from the front: each dot is where the bullet was, brighter = faster;
-- a dark square is a hole going in, an orange one coming out, a red ball where it stopped.
-- A pistol gets through both walls and slows, a slanted shot loses more, a rifle hardly notices, an airsoft BB stops
-- in the first wall, nothing gets through the concrete. Press F to shoot where you look. (docs/cookbook/physics.md)

local STEEL = Vec(0.18, 0.36, 0.55)
local function plate(pos, size, made, color, glass)
  local b = physics.box { pos = pos, size = size, color = color, static = true, glass = glass }
  bullet.made(b, made)
  return b
end

-- The container: floor, two long sides, two ends (6 x 2.4 x 2.4 m) of 2 mm steel (bullets go by the steel's 2 mm;
-- the physics plates are 2 cm, the thinnest box, which also collides steadily).
local C = Vec(0, 1.2, -4)
plate(C + Vec(0, -1.2, 0), Vec(6, 0.002, 2.4), "steel", STEEL)
plate(C + Vec(0, 0, 1.2), Vec(6, 2.4, 0.002), "steel", Vec(0.55, 0.75, 0.95), true) -- see-through, to look in
plate(C + Vec(0, 0, -1.2), Vec(6, 2.4, 0.002), "steel", STEEL)
plate(C + Vec(-3, 0, 0), Vec(0.002, 2.4, 2.4), "steel", STEEL)
plate(C + Vec(3, 0, 0), Vec(0.002, 2.4, 2.4), "steel", STEEL)
-- Behind it: a cardboard box (5 mm board, hollow) and a concrete block.
local B = Vec(-1.2, 0.3, -6.6)
local CARD = Vec(0.62, 0.47, 0.3)
plate(B + Vec(0, 0, 0.3), Vec(0.6, 0.6, 0.005), "cardboard", CARD)
plate(B + Vec(0, 0, -0.3), Vec(0.6, 0.6, 0.005), "cardboard", CARD)
plate(B + Vec(0, 0.3, 0), Vec(0.6, 0.005, 0.6), "cardboard", CARD)
local block = physics.box { pos = Vec(1.4, 0.5, -6.8), size = Vec(1, 1, 0.5), color = Vec(0.6, 0.6, 0.58), static = true }
bullet.made(block, "concrete")

local PISTOL = { mass = 0.008, diameter = 0.009 }
local RIFLE = { mass = 0.004, diameter = 0.0056 }
local BB = { mass = 0.0002, diameter = 0.006, min_speed = 5 }

-- Where it flew, as dots (made after all the shots, so no shot hits another's dots).
local marks = {}
local function trail(from, hits, speed)
  local at, v = from, speed
  local list = {}
  for _, h in ipairs(hits) do
    list[#list + 1] = { from = at, to = h.pos, speed = v }
    at, v = h.pos, h.out
    local kind = h.exit and "out" or h.stopped and "stop" or (h.through and "in") or "stop"
    marks[#marks + 1] = { pos = h.pos, kind = kind }
  end
  if v > 0 then list[#list + 1] = { from = at, to = at + (at - from):normalized() * 3, speed = v } end
  return list
end

local legs = {}
local function shoot(from, velocity, kind, label)
  local hits = bullet.fire(from, velocity, kind)
  local line = label .. ":"
  for _, h in ipairs(hits) do
    line = line .. string.format(" %s %s %.0f->%.0f m/s;", h.material, h.exit and "out" or "in", h.speed, h.out)
  end
  print(line)
  for _, l in ipairs(trail(from, hits, velocity:length())) do legs[#legs + 1] = l end
end

shoot(Vec(-2, 1.4, 1), Vec(0, 0, -360), PISTOL, "pistol 360 m/s")
shoot(Vec(0.6, 1.0, 1), Vec(-360 * 0.5, 0, -360 * 0.87), PISTOL, "pistol 30 degrees")
shoot(Vec(1, 1.8, 1), Vec(0, 0, -940), RIFLE, "rifle 940 m/s")
shoot(Vec(2.2, 0.8, 1), Vec(0, 0, -100), BB, "airsoft BB 100 m/s")
shoot(Vec(-1.2, 0.35, 1), Vec(0, 0, -360), PISTOL, "pistol, low, into the cardboard")
shoot(Vec(1.4, 0.5, 1), Vec(0, 0, -940), RIFLE, "rifle, low, into the concrete")

local function dot(pos, radius, color)
  physics.sphere { pos = pos, radius = radius, color = color, static = true }
end
for _, l in ipairs(legs) do
  local d = l.to - l.from
  local n = math.max(1, math.floor(d:length() / 0.2))
  local b = math.min(1, l.speed / 400)
  for i = 0, n - 1 do dot(l.from + d * (i / n), 0.04, Vec(0.25 + 0.75 * b, 0.9 * b + 0.1, 0.15)) end
end
for _, m in ipairs(marks) do
  if m.kind == "stop" then dot(m.pos, 0.1, Vec(0.95, 0.1, 0.1))
  else physics.box { pos = m.pos, size = Vec(0.14, 0.14, 0.14), color = m.kind == "out" and Vec(1, 0.5, 0.1) or Vec(0.05, 0.05, 0.05), static = true } end
end

input.define("bullets.fire", "Fire a pistol round", "F")
hook.Add("Think", "bullets.keys", function()
  if input.pressed("bullets.fire") then
    shoot(camera.position() + camera.forward() * 0.5, camera.forward() * 360, PISTOL, "you")
  end
end)
