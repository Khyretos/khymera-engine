-- crowbar_pry.lua: the crowbar's pry test and clip (Kees 2026-11-29: "it's wedged between joined pieces and pries a
-- complete piece off with force ... socketed grips"). Run as nail_pull.lua (a scratch copy of the game with this file in
-- scripts/), KHY_OPTION_GIVE=crowbar KHY_OPTION_SAVE=off, --frames 460 (KHY_OPTION_SIDECAM=1: a side camera). TEST
-- lines: a sweet-spot pry takes the plank off whole (its nails still in it), then a full-force pry off the sweet spot on
-- another plank leaves it half loose; where the bar's tip ends up against the joint, and that it was held still.
-- Runs on the plank hut: run with KHY_OPTION_HUT_MODEL=none (the level's Synty shed has other nails).
local f, holding, a, b = 0, false, nil, nil
shared.tools.fakeInput = { held = function(x) return x == "aim" and holding end, pressed = function() return false end }
local N, P = shared.nails, shared.pry
local crowbar
for _, t in ipairs(shared.balance.tools) do if t.id == "crowbar" then crowbar = t end end
local function pick(skipPlank)
  local best
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and n.pos.y > 1.0 and n.pos.y < 1.6 and not n.gone and n.plank ~= skipPlank
       and (not best or math.abs(n.pos.x + 1) < math.abs(best.pos.x + 1)) then best = n end
  end
  return best
end
local function hitOn(nail) -- a real ray onto the plank just beside the nail, as the crosshair gives it
  local from = nail.pos + nail.out * 1.0 + Vec(0.1, 0, 0)
  return physics.raycast(from, (nail.pos + Vec(0.1, 0, 0) - from):normalized(), 2)
end
local pinnedSeen = false
local started2 = false -- the second (off-spot) pry has begun
hook.Add("Think", "zz_clip", function()
  f = f + 1
  if f == 20 then shared.look.setHour(13) end
  if f == 30 then
    a = pick()
    player.teleport(Vec(a.pos.x + 0.4, 0, a.pos.z + 1.3), Vec(-0.3, 0, -1))
    if khy.option("sidecam") then camera.hold(a.pos + Vec(1.9, 0.0, 1.0), a.pos + Vec(0, -0.3, 0.4), { blend = 0 }) end
  end
  if f == 60 then holding = true; print("TEST start: " .. tostring(P.start(crowbar, hitOn(a)))) end
  local p = P.now()
  if p and player.pinned and player.pinned() then pinnedSeen = true end
  if holding and f < 220 and p and not p.approach and p.t >= shared.balance.pry.max_s * 0.8 then holding = false end
  if f == 230 then
    print(("TEST sweet pry: plank %d loose %.2f, held still %s, nails of it still in %d"):format(a.plank, P.loose[a.plank] or 0,
      tostring(pinnedSeen), (function() local c = 0 for _, n in ipairs(N.byPlank[a.plank]) do if not n.gone then c = c + 1 end end return c end)()))
    b = pick(a.plank)
  end
  -- (G175, BUILD on e9955afe5: "start full: false": at f230 the first pry was still on (pry.lua starts nothing while one
  -- is), so the second never began. It starts once the first is over, by f300 at the latest.)
  if b and not started2 and f >= 230 and f <= 300 and not P.now() then
    local hit = hitOn(b)
    local ok = P.start(crowbar, hit)
    if ok or f == 300 then
      started2 = true
      holding, pinnedSeen = ok, false
      print(("TEST start full: %s at f%d (aim on %s)"):format(tostring(ok), f, hit and tostring(hit.pos) or "nothing"))
    end
  end
  if holding and f > 230 and p and not p.approach and p.t >= shared.balance.pry.max_s * 1.1 then holding = false end
  if f == 440 then print(("TEST full off the sweet spot: plank %d loose %.2f"):format(b.plank, P.loose[b.plank] or 0)) end
end)
