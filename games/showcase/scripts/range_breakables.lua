-- The firing range's middle lane when the build has no FEMFX (Kees
-- 2026-11-15: "we had the whole destruction demo built out and none of it
-- is reflected here"). Range.cpp puts FEMFX glass, a plank and two stone
-- walls there; without FEMFX that lane stood empty. These are the same
-- things as Jolt breakables (breakable.box on rigid pieces, docs/BREAKABLES.md
-- "Without FEMFX"): bullets wear and break them the way they break the
-- destruction demo's walls (khy/BulletDamage.h), grenades and barrels
-- crack them.
--
-- A button at the bench puts them back: walk up to it and press interact
-- (E, Y on a controller), the same as break-the-targets' stand.

-- Only without FEMFX: with it, Range.cpp's own are there (breakable.femfx() says which; G384 put blast on FEMFX too).
if not breakable or (breakable.femfx and breakable.femfx()) then return end

local LANE_B = -151.0   -- the middle lane's z (Range.cpp kLaneB)
local made = {}         -- breakable ids
local posts = {}        -- the plank's two blocks (static)

local function clear()
  for _, id in ipairs(made) do breakable.remove(id) end
  for _, id in ipairs(posts) do physics.remove(id) end
  made, posts = {}, {}
end

local function build()
  clear()
  local function add(desc)
    local id, why = breakable.box(desc)
    if id then made[#made + 1] = id else print("range: couldn't place a breakable: " .. tostring(why)) end
  end
  -- A glass pane standing up on its own.
  add { pos = Vec(152.0, 0.501, LANE_B - 3.0), size = Vec(0.12, 1.0, 1.4), material = "glass", pattern = "radial" }
  -- A plank across two blocks at waist height.
  posts[1] = physics.box { pos = Vec(152.0, 0.5, LANE_B - 0.2), size = Vec(0.3, 1.0, 0.4), static = true, color = Vec(0.5, 0.5, 0.52) }
  posts[2] = physics.box { pos = Vec(152.0, 0.5, LANE_B + 2.2), size = Vec(0.3, 1.0, 0.4), static = true, color = Vec(0.5, 0.5, 0.52) }
  add { pos = Vec(152.0, 1.061, LANE_B + 1.0), size = Vec(0.3, 0.12, 2.8), material = "wood", pattern = "splinters" }
  -- Two stone walls, the second bigger and further.
  add { pos = Vec(154.0, 0.501, LANE_B + 4.0), size = Vec(0.25, 1.0, 1.4), material = "stone", chunk = 0.25 }
  add { pos = Vec(163.0, 0.801, LANE_B), size = Vec(0.3, 1.6, 2.2), material = "stone", chunk = 0.3 }
  print("range: " .. #made .. " Jolt breakables in the middle lane")
end

build()
if button then
  button.add { pos = Vec(138.6, 0, -158.0), reach = 2.2, label = "Put the range's glass and walls back", press = build }
  -- The button's post, so you can see where it is.
  physics.box { pos = Vec(138.6, 0.5, -158.0), size = Vec(0.22, 1.0, 0.22), static = true, color = Vec(0.25, 0.27, 0.3) }
  physics.box { pos = Vec(138.6, 1.06, -158.0), size = Vec(0.5, 0.12, 0.5), static = true, color = Vec(0.95, 0.65, 0.15) }
end
