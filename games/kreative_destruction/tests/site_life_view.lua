-- site_life_view.lua: the land round the site and its birds (Kees 2026-11-30, level life). TEST lines: what scenery.lua
-- put down; the birds told to come down at frame 30 (their flying time cut short), how many sit on the fence by frame 400;
-- a hit on the fence at frame 420 and how many are up again by frame 480. KHY_OPTION_LIFECAM = "site" (from the
-- street), "fence" (close on the fence) or "back" (from behind the plot) holds the camera for a clip.
local f = 0
local function modes()
  local n = { fly = 0, land = 0, perch = 0, flee = 0 }
  for _, b in ipairs(shared.birds or {}) do n[b.mode] = (n[b.mode] or 0) + 1 end
  return n
end
local fenceAt
hook.Add("Think", "zz_life", function()
  f = f + 1
  if f == 10 then
    local s = shared.scenery or {}
    print(("TEST scenery: %d trees, %d bushes, %d grass clumps, missing %d"):format(s.trees or 0, s.bushes or 0, s.grass or 0,
      #(s.missing or {})))
    print(("TEST birds: %d"):format(#(shared.birds or {})))
  end
  if f == 30 then for _, b in ipairs(shared.birds or {}) do b.timer = 0 end end
  if f == 400 then
    local n = modes()
    print(("TEST birds at frame 400: %d on the fence, %d landing, %d flying"):format(n.perch, n.land, n.fly))
    for _, b in ipairs(shared.birds or {}) do if b.mode == "perch" then fenceAt = b.pos break end end
  end
  if f == 420 and fenceAt and shared.scareBirds then shared.scareBirds(fenceAt, 12) end
  if f == 480 then
    local n = modes()
    print(("TEST birds after the hit: %d fleeing or flying, %d still on the fence"):format(n.flee + n.fly, n.perch))
  end
  local view = khy.option("lifecam")
  if view == "site" then
    camera.hold(Vec(-6, 2.2, 19), Vec(0, 2.5, -6), { blend = 0 })
  elseif view == "fence" then
    local at = fenceAt or Vec(-15, 2, -4)
    camera.hold(at + Vec(2.2, 0.5, 1.8), at, { blend = 0 })
  elseif view == "back" then
    camera.hold(Vec(10, 6, -34), Vec(0, 1, -2), { blend = 0 })
  end
end)
