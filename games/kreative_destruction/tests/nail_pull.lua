-- nail_pull.lua: the nail pull test and clip (Kees 2026-11-29). Copy the game's scripts/ with this file into a scratch
-- folder (with levels/, models/, interactions.json, assets/, ui/) and run tools/check_game kreative_destruction --headless
-- --frames 340 --scripts <folder>/scripts with KHY_OPTION_SAVE=off (KHY_OPTION_SIDECAM=1: a side camera; --shots every
-- 2 frames make the clip). He steps up to the nail and turns to it (player.stand), the claw goes on it; TEST lines: a
-- sweet-spot pull (whole nail out), then a full-force pull off the sweet spot on the next nail (half out).
-- Runs on the plank hut: run with KHY_OPTION_HUT_MODEL=none (the level's Synty shed has other nails).
local f, holding, a, b = 0, false, nil, nil
shared.tools.fakeInput = { held = function(x) return x == "aim" and holding end, pressed = function() return false end }
local N = shared.nails
local function pick(skip)
  local best
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and n.pos.y > 1.0 and n.pos.y < 1.5 and not n.gone and n ~= skip and (not best or math.abs(n.pos.x + 1) < math.abs(best.pos.x + 1)) then best = n end
  end
  return best
end
hook.Add("Think", "zz_clip", function()
  f = f + 1
  if f == 20 then shared.look.setHour(13) end
  if f == 30 then
    a = pick()
    player.teleport(Vec(a.pos.x + 0.35, 0, a.pos.z + 0.9), Vec(-0.35, 0, -1))
    if khy.option("sidecam") then camera.hold(a.pos + Vec(1.7, 0.1, 0.6), a.pos + Vec(0, -0.1, 0.3), { blend = 0 }) end
  end
  if f == 60 then holding = true; N.start(shared.balance.tools[1], { pos = a.pos }) end
  if holding and f < 200 and N.pulling() and N.pulling().t >= 0.65 then holding = false end
  if f == 200 then print(("TEST sweet pull: nail pulled %.2f gone %s"):format(a.pulled, tostring(a.gone)))
    b = pick(a); holding = true; print("TEST start full: " .. tostring(N.start(shared.balance.tools[1], { pos = b.pos }))) end
  if f == 320 then holding = false end
  if f == 330 then print(("TEST full off the sweet spot: pulled %.2f"):format(b.pulled)) end
end)
