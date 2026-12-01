-- carry_grips.lua (test): the carry controls (Kees 2026-12-01: "4 grip types, front, top, underhand, back ... LB and RB
-- to switch sides ... hold LT (aim) and you can switch between throw or place ... a green transparent example").
-- A 1.0 m board is freed and picked up (its starting grip from its size), then held in each grip for a second: front,
-- under, under the right arm, under the left arm, top, back. Then it is placed 1.6 m ahead where the camera looks
-- (the green box), picked up again, and thrown from 2.6 m off the skip's far side into it on the charge whose arc lands in it (a dunk).
-- TEST lines: each grip with where the board's middle sits from the feet (right, up, ahead, m) and the hands' worst
-- depth in it (the worst over the whole second, and "settled": from 30 frames in, once the grip change is over); the place spot and where the board came to rest; the throw's charge and the dunk.
-- KHY_OPTION_GRIPCAM=1 keeps a side camera on him for the grips.
local f, body = 0, nil
local grips = { { "front", 0 }, { "under", 0 }, { "under", 1 }, { "under", -1 }, { "top", 0 }, { "back", 0 } }
local gi = 0
local spot, lo, hi, startGrip
local early = -1 -- the hands' worst depth in the board over the grip change (the first 30 frames of each grip)
local function rel(p)
  local me, fw = player.position(), player.facing()
  local right = Vec(-fw.z, 0, fw.x)
  local d = p.pos - me
  return d:dot(right), d.y, d:dot(Vec(fw.x, 0, fw.z))
end
hook.Add("Think", "zz_grips", function()
  f = f + 1
  if f == 10 then shared.look.setHour(13) end
  if f == 20 then
    local me = Vec(0, 0, 10)
    player.teleport(me, Vec(0, 0, -1))
    local s = breakable.structure { pos = Vec(me.x, 0, me.z - 0.6), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.0, 0.04, 0.3), material = "wood", chunk = 1.0, grain = "x" } } }
    body = (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
  end
  if f == 50 and body then
    player.stow(true)
    local p = carry.piece(body)
    shared.carryPickUp(p)
  end
  if f == 110 then
    startGrip = { carry.grip() }
    print(("TEST held %s, starting grip: %s %d, hands %d"):format(tostring(carry.held() ~= nil), startGrip[1], startGrip[2], carry.hands()))
    carry.hands(2) -- the grips are for both arms (a grip key does this too)
  end
  if khy.option("gripcam") and f > 20 and f < 520 then
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 2.6 + fw * 1.4 + Vec(0, 1.5, 0), me + Vec(0, 1.3, 0), { blend = 0 })
  end
  -- every 60 frames from 120: the next grip; its numbers 50 frames in
  if f >= 120 and f < 120 + 60 * #grips and (f - 120) % 60 == 0 then
    gi = gi + 1
    carry.grip(grips[gi][1], grips[gi][2])
    player.handsInPiece(true)
  end
  -- 30 frames in the grip has settled: what follows is measured on its own (the "settled" number)
  if f >= 120 and f < 120 + 60 * #grips and (f - 120) % 60 == 30 then
    early = (player.handsInPiece() or {}).worst or -1
    player.handsInPiece(true)
  end
  if f >= 120 and f < 120 + 60 * #grips and (f - 120) % 60 == 50 then
    local p = carry.held()
    if p then
      local r, u, a = rel(p)
      local g, sd = carry.grip()
      local settled = (player.handsInPiece() or {}).worst or -1
      print(("TEST grip %s %d: middle right %.2f up %.2f ahead %.2f m, hands in it %.1f mm (%s), settled %.1f mm"):format(g, sd, r, u, a, math.max(early, settled), tostring((player.handsInPiece() or {}).part), settled))
    else
      print("TEST grip: nothing held")
    end
  end
  local t0 = 120 + 60 * #grips -- 480
  if f == t0 then carry.grip("front", 0) end
  if f > t0 and f < t0 + 60 then -- look at the ground 1.6 m ahead: the place spot
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + Vec(0, 2.1, 0) + right * 1.6 - fw * 0.6, me + fw * 1.9, { blend = 0 })
    if f < t0 + 40 then shared.carryShowGhost(true) end
  end
  if f == t0 + 40 then
    local pos, ok = shared.carryPlaceSpot()
    spot = pos
    print(("TEST place spot %s, ok %s"):format(tostring(pos), tostring(ok)))
    print(("TEST placed: %s"):format(tostring(shared.carryPlace())))
    shared.carryShowGhost(false)
  end
  if f == t0 + 90 and spot then -- the walk up to it takes about 80 frames: picked by t0 + 195
    local p, best = nil, 9
    for _, q in ipairs(carry.inside(spot - Vec(1.5, 1, 1.5), spot + Vec(1.5, 1, 1.5)) or {}) do
      local d = (Vec(q.pos.x, 0, q.pos.z) - Vec(spot.x, 0, spot.z)):length()
      if d < best and q.mass > 1 then p, best = q, d end
    end
    print(("TEST at rest %.2f m from the spot"):format(p and best or -1))
    if p then shared.carryPickUp(p) end
  end
  if f == t0 + 195 then print(("TEST picked up again: %s"):format(tostring(carry.held() ~= nil))); carry.drop() end
  if f == t0 + 200 then -- a teleport leaves a held piece behind: a fresh board by the skip, picked up there
    lo, hi = shared.economy.bounds()
    local mid = (lo + hi) * 0.5
    -- off the skip's far long side: its +z side has the wheelbarrow's ramp now (Round 7), which caught the arcs
    -- (BUILD 2026-12-01: 0 dunks, landing at z 1.1-1.8 on the ramp); from the short end the arcs hit its end wall
    local from = Vec(mid.x, 0, lo.z - 2.6)
    if player.stand then player.stand(nil) end -- a walk still going would carry on after the teleport
    player.teleport(from, Vec(0, 0, 1))
    local s2 = breakable.structure { pos = Vec(from.x, 0, from.z + 0.6), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.0, 0.04, 0.3), material = "wood", chunk = 1.0, grain = "x" } } }
    body = (breakable.release(s2, 1, Vec(0, 0, 0)) or {})[1]
  end
  if f == t0 + 215 and body then player.stow(true); carry.pickUp(body) end
  if f == t0 + 255 then print(("TEST holding the fresh board: %s"):format(tostring(carry.held() ~= nil))) end
  if f > t0 + 200 and f < t0 + 400 and lo then
    local mid = (lo + hi) * 0.5
    local me = player.position()
    camera.hold(me + Vec(0.6, 1.8, -2.2), Vec(mid.x, hi.y, mid.z), { blend = 0 })
  end
  -- the charge ring from another script (carry.lua's case): filled by t0 + 285, hidden at t0 + 289, no ui error
  if f > t0 + 255 and f <= t0 + 285 and shared.chargeRing then shared.chargeRing((f - t0 - 255) / 30) end
  if f == t0 + 289 and shared.chargeRing then shared.chargeRing(nil) end
  if f == t0 + 290 and lo then
    -- the charge whose arc comes down in the skip (as a player would hold it)
    local best
    for _, k in ipairs({ 0, 0.5, 1 }) do
      local speed = shared.carryThrowSpeed(0.05 + k * 1.2 + 1e-3)
      local _, _, landAt, dots = shared.carryThrowPlan(speed, k)
      local w = landAt or (dots and dots[#dots])
      print(("TEST arc at charge %.1f: %.1f m/s, lands %s (skip x %.1f..%.1f z %.1f..%.1f)"):format(k, speed or -1, tostring(w), lo.x, hi.x, lo.z, hi.z))
    end
    for i = 0, 40 do
      local k = i / 40
      local speed = shared.carryThrowSpeed(0.05 + k * 1.2 + 1e-3)
      local _, _, landAt = shared.carryThrowPlan(speed, k)
      if landAt and landAt.x > lo.x + 0.2 and landAt.x < hi.x - 0.2 and landAt.z > lo.z + 0.2 and landAt.z < hi.z - 0.2 then best = { k = k, speed = speed }; break end
    end
    if best then
      print(("TEST throw: charge %.2f, %.1f m/s"):format(best.k, best.speed))
      shared.carryThrow(best.speed, best.k)
    else
      print("TEST throw: no charge lands it in the skip from here")
    end
  end
  if f == t0 + 410 then
    print(("TEST dunks %d, best %.1f m"):format(shared.state.dunks or 0, shared.state.bestDunk or 0))
  end
end)
