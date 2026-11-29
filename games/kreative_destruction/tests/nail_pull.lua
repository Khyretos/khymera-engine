-- nail_pull.lua: the nail pull test (Kees 2026-11-29). Copy the game's scripts/ with this file into a scratch folder
-- (with levels/, models/, interactions.json, assets/) and run tools/check_game kreative_destruction --headless --frames 440
-- --scripts <folder>/scripts. It prints TEST lines: a sweet-spot pull (whole nail), a full-force pull off it (half), a
-- second pull (out), a plank's last nail (plank free) and what nails.lua costs a frame.
local f = 0
local holding = false
shared.tools.fakeInput = { held = function(a) return a == "aim" and holding end, pressed = function() return false end }

local N = shared.nails
-- the front wall's nails at chest height, nearest the door's left
local function pick(y0, y1, skip)
  local best
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and n.pos.y > y0 and n.pos.y < y1 and not n.gone and n.pulled == 0 and n ~= skip then
      if not best or math.abs(n.pos.x + 1.0) < math.abs(best.pos.x + 1.0) then best = n end
    end
  end
  return best
end
local a, b, plankNails
hook.Add("Think", "zz_nail", function(dt)
  f = f + 1
  if f == 20 then shared.look.setHour(13) end
  if f == 30 then
    a = pick(1.0, 1.5)
    player.teleport(Vec(a.pos.x + 0.35, 0, a.pos.z + 0.75), Vec(-0.35, 0, -1))
    print(("TEST nail picked %d at (%.2f %.2f %.2f)"):format(a.id, a.pos.x, a.pos.y, a.pos.z))
  end
  if f == 60 then holding = true; print("TEST start sweet: " .. tostring(N.start(shared.balance.tools[1], { pos = a.pos }))) end
  if holding and f > 60 and f < 140 and N.pulling() and N.pulling().t >= 0.65 then holding = false end -- in the sweet band
  if f == 140 then print(("TEST after the sweet pull: nail %d pulled %.2f gone %s"):format(a.id, a.pulled, tostring(a.gone)))
    b = pick(1.0, 1.5, a)
    print("TEST start full: " .. tostring(N.start(shared.balance.tools[1], { pos = b.pos }))); holding = true end
  if f == 140 + 80 then holding = false end
  if f == 240 then print(("TEST after a full-force pull off the sweet spot: nail %d pulled %.2f"):format(b.id, b.pulled))
    N.start(shared.balance.tools[1], { pos = b.pos }); holding = true end
  if f == 240 + 80 then holding = false end
  if f == 340 then print(("TEST after the second pull: nail %d pulled %.2f gone %s"):format(b.id, b.pulled, tostring(b.gone)))
    -- the rest of b's plank, at once
    plankNails = 0
    for _, n in ipairs(N.list) do if n.plank == b.plank and not n.gone then N.pullNow(n, 0.8); plankNails = plankNails + 1 end end
    print("TEST pulled the plank's other nails: " .. plankNails)
  end
  if f >= 341 and f <= 352 then
    local fl = breakable.flying(0.2)
    local kg = 0
    for _, p in ipairs(fl) do kg = kg + p.mass end
    print(("TEST frame %d: %d pieces moving, %.1f kg"):format(f, #fl, kg))
  end
  if f == 420 then
    local left = 0
    for _, n in ipairs(N.list) do if not n.gone then left = left + 1 end end
    print(("TEST nails left %d of %d"):format(left, #N.list))
  end
end)
hook.Add("NailPulled", "zz_nail", function(n, free) print(("TEST NailPulled %d free %s"):format(n.id, tostring(free))) end)
hook.Add("Think", "zz_nail_cost", function()
  if f == 300 or f == 435 then
    for _, m in ipairs(profile.modules(64)) do
      if m.name:find("nails") or m.name:find("Scripts") then print(("TEST cost frame %d: %s avg %.3f ms max %.3f"):format(f, m.name, m.avg, m.max)) end
    end
  end
end)
