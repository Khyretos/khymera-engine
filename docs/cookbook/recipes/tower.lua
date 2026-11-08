-- tower.lua: a 2D game, drawn over everything else. A tower of crates
-- stands on a hill and a cannon waits on the left: press B and it fires
-- a stone. Crates tumble, roll and settle; every hard knock is
-- counted. Only flat colours: a game with art gives each body a sprite
-- (docs/TWO_D.md). (docs/cookbook/twod.md)

twod.background(0.62, 0.8, 0.95)   -- a sky, over the 3D view
twod.camera(4, 5, 13)              -- look at (4, 5), 13 units top to bottom
twod.gravity(0, -9.8)

-- Ground, and a hill for the tower.
twod.rigid { kind = "static", pos = Vec(4, -0.5), size = Vec(40, 1), color = { 0.35, 0.55, 0.25 } }
twod.rigid { kind = "static", shape = "polygon", pos = Vec(9, 0),
  points = { Vec(-3, 0), Vec(3, 0), Vec(2, 1.2), Vec(-2, 1.2) }, color = { 0.4, 0.6, 0.3 } }

-- The tower: five rows of crates, each row a little narrower.
local crates = {}
for row = 0, 4 do
  for i = 0, 3 - math.floor(row / 2) do
    local x = 9 - (3 - math.floor(row / 2)) * 0.55 + i * 1.1
    crates[#crates + 1] = twod.rigid { pos = Vec(x, 1.7 + row * 1.0), size = Vec(1, 1), density = 0.6,
      friction = 0.7, color = { 0.65 + row * 0.04, 0.45, 0.25 } }
  end
end
print(#crates .. " crates")

-- The cannon: a barrel on a block. B fires a stone from its mouth.
twod.rigid { kind = "static", pos = Vec(-4, 0.5), size = Vec(1.2, 1), color = { 0.3, 0.25, 0.2 } }
twod.rigid { kind = "static", pos = Vec(-3.6, 1.3), angle = 0.35, size = Vec(1.6, 0.4), color = { 0.2, 0.2, 0.22 } }

local stone
input.define("tower.fire", "Fire", "B")
hook.Add("Tick", "tower.fire", function()
  if not input.pressed("tower.fire") then return end
  if stone then twod.remove(stone) end
  stone = twod.rigid { shape = "circle", radius = 0.3, pos = Vec(-2.6, 1.75), density = 8, bounce = 0.2,
    bullet = true, velocity = Vec(14, 5), color = { 0.45, 0.45, 0.5 } }   -- bullet: fast, so it can't skip through a crate
end)

-- Contacts tell how hard things met: a sound, damage, a score.
local knocks = 0
hook.Add("Tick", "tower.knocks", function()
  for _, c in ipairs(twod.contacts()) do
    if c.speed > 3 then knocks = knocks + 1 end
  end
end)
timer.Create("tower.report", 2, 0, function()
  local fallen = 0
  for _, id in ipairs(crates) do
    local p = twod.where(id)
    if p.y < 1.5 then fallen = fallen + 1 end
  end
  print(string.format("%d hard knocks, %d of %d crates down", knocks, fallen, #crates))
end)
