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
local function hitOn(nail) -- a real ray onto the plank just beside the nail, as the crosshair gives it
  local from = nail.pos + nail.out * 1.0 + Vec(0.1, 0, 0)
  return physics.raycast(from, (nail.pos + Vec(0.1, 0, 0) - from):normalized(), 2)
end
-- (G175, 15ad44dee: the nail nearest x -1 was at x -3.01, and the ray onto it met nothing, so no pry ever started.)
-- Only a nail whose ray lands on its own plank counts: of those, the one nearest the wall's middle. The counts are
-- logged, so a hut whose nails sit off its planks is seen at once.
local function pick(skipPlank)
  local best, seen, onPlank = nil, 0, 0
  local hut = shared.hut
  local mid = shared.structures and shared.structures.hut and shared.structures.hut.origin or Vec(-1, 0, 0)
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and n.pos.y > 1.0 and n.pos.y < 1.6 and not n.gone and n.plank ~= skipPlank then
      seen = seen + 1
      local hit = hitOn(n)
      local part = hit and hit.body and hut and hut.id and breakable.partOf(hut.id, hit.body, hit.pos)
      if part == n.plank then
        onPlank = onPlank + 1
        if not best or math.abs(n.pos.x - mid.x) < math.abs(best.pos.x - mid.x) then best = n end
      end
    end
  end
  print(("TEST nails on the +z wall at 1.0-1.6 m: %d, whose ray lands on their own plank: %d (hut middle x %.2f)"):format(seen, onPlank, mid.x))
  return best
end
-- (G175, BUILD 1bad4bd02: 'loose 0.00, held still false' and 'aim on nothing': the pry never started, where e9955afe5
-- took plank 13 off. pry.start says only false: why, check by check, as it checks.)
local function why(nail, hit)
  if not hit then return ("no hit: ray from %s to the nail at %s met nothing"):format(tostring(nail.pos + nail.out * 1.0), tostring(nail.pos)) end
  if not hit.body then return ("hit at %s has no body"):format(tostring(hit.pos)) end
  local hut = shared.hut
  local part = hut and hut.id and breakable.partOf(hut.id, hit.body, hit.pos)
  if not part then return ("hit body %s at %s is no part of the hut (hut %s)"):format(tostring(hit.body), tostring(hit.pos), tostring(hut and hut.id)) end
  local joint = P.jointOf and P.jointOf(part, hit.pos)
  if not joint then return ("part %d (nail's plank %d): no joint"):format(part, nail.plank) end
  return ("part %d (nail's plank %d), joint %.2f m from the hit, loose %.2f"):format(part, nail.plank, (hit.pos - joint.pos):length(), P.loose[part] or 0)
end
local pinnedSeen = false
local started2 = false -- the second (off-spot) pry has begun
hook.Add("Think", "zz_clip", function()
  f = f + 1
  if f == 20 then shared.look.setHour(13) end
  if f == 30 then
    a = pick()
    if not a then print("TEST FAIL no nail whose ray lands on its plank"); f = 10000; return end
    print(("TEST hut model %s, %d nails, picked nail %s at %s on plank %s"):format(tostring(khy.option("hut_model")), #N.list,
      tostring(a and a.id), tostring(a and a.pos), tostring(a and a.plank)))
    player.teleport(Vec(a.pos.x + 0.4, 0, a.pos.z + 1.3), Vec(-0.3, 0, -1))
    if khy.option("sidecam") then camera.hold(a.pos + Vec(1.9, 0.0, 1.0), a.pos + Vec(0, -0.3, 0.4), { blend = 0 }) end
  end
  if f == 60 then
    local hit = hitOn(a)
    holding = P.start(crowbar, hit)
    print("TEST start: " .. tostring(holding) .. (holding and "" or (" (" .. why(a, hit) .. ")")))
  end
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
      print(("TEST start full: %s at f%d (aim on %s)%s"):format(tostring(ok), f, hit and tostring(hit.pos) or "nothing",
        ok and "" or (" (" .. why(b, hit) .. ")")))
    end
  end
  if holding and f > 230 and p and not p.approach and p.t >= shared.balance.pry.max_s * 1.1 then holding = false end
  if f == 440 and b then print(("TEST full off the sweet spot: plank %d loose %.2f"):format(b.plank, P.loose[b.plank] or 0)) end
end)
