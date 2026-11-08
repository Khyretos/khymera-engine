-- market.lua: a busy market. Stalls stand in rows, thirty shoppers walk
-- from stall to stall on the navmesh and step round each other, and a
-- cart parks in the middle now and then: the shoppers' paths go round it
-- while it's there. (docs/cookbook/ai.md)

local wood, cloth = Vec(0.5, 0.36, 0.22), { Vec(0.8, 0.3, 0.25), Vec(0.25, 0.5, 0.75), Vec(0.85, 0.7, 0.3) }

-- Six stalls in two rows: a counter and an awning on two posts.
local stalls = {}
for i = 0, 5 do
  local x, z = -7.5 + (i % 3) * 7.5, (i < 3) and -9 or 5
  physics.box { pos = Vec(x, 0.5, z), size = Vec(3, 1, 1.2), color = wood, static = true }
  physics.box { pos = Vec(x, 2.6, z), size = Vec(3.4, 0.1, 2), color = cloth[i % 3 + 1], static = true }
  for _, dx in ipairs { -1.5, 1.5 } do
    physics.box { pos = Vec(x + dx, 1.3, z + 0.8), size = Vec(0.1, 2.6, 0.1), color = wood, static = true }
  end
  stalls[#stalls + 1] = Vec(x, 0, z + 1.6)   -- where a shopper stands to buy
end

-- The navmesh: the walkable ground round everything static, built once
-- the level and the stalls are there. dynamic: obstacles can come and go.
local ok, info = nav.build { radius = 0.35, dynamic = true }
if not ok then print("No navmesh: " .. tostring(info)) return end
print(string.format("Navmesh: %d polygons in %.0f ms", info.polygons, info.ms))

-- The shoppers: a model each, walking and standing with its own clips
-- (shared poses, so thirty cost little more than one).
local model = models.load("assets/animations/UAL1_Standard.fbx")
local clips = {}
for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
local shoppers = {}
for i = 1, 30 do
  local start = nav.random(Vec(0, 0, -2), 9) or Vec(0, 0, -2)
  local body = models.spawn(model, { pos = start })
  local id = crowd.add(start, { model = body, walk = clips.Walk_Loop, idle = clips.Idle_Loop, speed = 1 + (i % 5) * 0.15 })
  if id then
    shoppers[#shoppers + 1] = { id = id, wait = i * 0.2 }
  end
end
print(#shoppers .. " shoppers")

-- Each walks to a stall, waits there a little, then picks another.
local served = 0
hook.Add("Think", "market.shop", function(dt)
  for _, s in ipairs(shoppers) do
    if s.wait > 0 then
      s.wait = s.wait - dt
      if s.wait <= 0 then crowd.go(s.id, stalls[math.random(#stalls)] + Vec(math.random() - 0.5, 0, math.random() * 0.6)) end
    elseif crowd.arrived(s.id, 0.8) then
      served = served + 1
      s.wait = 2 + math.random() * 3
    end
  end
end)

-- A cart that parks across the middle of the square for ten seconds, goes,
-- and comes back. While it's there it's also a navmesh obstacle, so the
-- shoppers' paths go round it: the navmesh tiles under it are rebuilt in a
-- frame or two, and everyone heading through finds a new way.
local cart, block
timer.Create("market.cart", 10, 0, function()
  if cart then
    physics.remove(cart)
    nav.remove(block)
    cart, block = nil, nil
    print("The cart has gone")
  else
    cart = physics.box { pos = Vec(0, 0.6, -2), size = Vec(6, 1.2, 1.4), color = wood, static = true }
    block = nav.obstacle { pos = Vec(0, 0, -2), size = Vec(6.2, 1.2, 1.6) }
    print("A cart parks in the middle")
  end
end)

timer.Create("market.report", 5, 0, function() print(served .. " visits to a stall so far") end)
