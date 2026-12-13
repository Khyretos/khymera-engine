-- screw_driver.lua: the screws and the impact driver test (other fastenings). Copy the game's scripts/ with this file
-- into a scratch folder (levels/, models/, interactions.json, assets/), run tools/check_game kreative_destruction
-- --headless --frames 280 --scripts <folder>/scripts with KHY_OPTION_SAVE=off. TEST lines: the driver backs a screw
-- out, does nothing on a nail, and the claw gets half a screw in its sweet spot (0.15 off it).
-- Runs on the plank hut: run with KHY_OPTION_HUT_MODEL=none (the level's Synty shed has other nails).
local f = 0
local holding = false
shared.tools.fakeInput = { held = function(a) return a == "aim" and holding end, pressed = function() return false end }
local N = shared.nails
local B = shared.balance
local function tool(id) for _, t in ipairs(B.tools) do if t.id == id then return t end end end
local function pick(kind, skip, near) -- the first of a kind (near: the nearest to that point, so it is in reach)
  local best
  for _, n in ipairs(N.list) do
    if n.kind == kind and not n.gone and n.pulled == 0 and n ~= skip then
      if not near then return n end
      if not best or (n.pos - near):length() < (best.pos - near):length() then best = n end
    end
  end
  return best
end
local a, b, c, t0
hook.Add("Think", "zz_screw", function(dt)
  f = f + 1
  if f == 30 then
    local kinds = {}
    for _, n in ipairs(N.list) do kinds[n.kind] = (kinds[n.kind] or 0) + 1 end
    print(("TEST kinds: nail %d screw %d"):format(kinds.nail or 0, kinds.screw or 0))
    -- the lowest screw (G635: the shed's screws hold its roof sheets, the lowest at the eaves), stood under it
    -- outside the wall, facing it
    for _, n in ipairs(N.list) do
      if n.kind == "screw" and not n.gone and (not a or n.pos.y < a.pos.y) then a = n end
    end
    local out = Vec(a.out.x, 0, a.out.z)
    out = out:length() > 0.1 and out:normalized() or Vec(0, 0, 1)
    player.teleport(Vec(a.pos.x, 0, a.pos.z) + out * 0.45, out * -1)
    print(("TEST the screw at %.2f m up"):format(a.pos.y))
  end
  if f == 40 then holding = true; print("TEST driver start: " .. tostring(N.start(tool("driver"), { pos = a.pos }))) end
  if f == 40 + 45 then print(("TEST driver after 45 frames: screw pulled %.2f gone %s"):format(a.pulled, tostring(a.gone))) end
  if f == 40 + 120 then holding = false
    print(("TEST driver after 120 frames: screw pulled %.2f gone %s"):format(a.pulled, tostring(a.gone))) end
  if f == 170 then
    b = pick("screw", nil, a.pos)
    print("TEST driver on a nail: " .. tostring(N.start(tool("driver"), { pos = pick("nail").pos })))
    holding = true; print("TEST claw on a screw: " .. tostring(N.start(tool("claw"), { pos = b.pos })))
  end
  if holding and f > 170 and f < 260 and N.pulling() and N.pulling().t >= 0.65 then holding = false end
  if f == 260 then print(("TEST claw in the sweet spot on a screw: pulled %.2f (a nail: 1.00)"):format(b.pulled))
    c = pick("screw", b, a.pos); N.pullNow(c, 1.0)
    print(("TEST claw full force off the sweet spot on a screw: pulled %.2f (a nail: 0.50)"):format(c.pulled)) end
  if f == 270 then
    for _, m in ipairs(profile.modules(64)) do
      if m.name:find("nails") then print(("TEST cost: %s avg %.3f ms max %.3f"):format(m.name, m.avg, m.max)) end
    end
  end
end)
hook.Add("NailPulled", "zz_screw", function(n, free) print(("TEST pulled %s %d free %s"):format(n.kind, n.id, tostring(free))) end)
