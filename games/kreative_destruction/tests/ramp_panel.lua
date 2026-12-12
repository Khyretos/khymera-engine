-- ramp_panel.lua (test, G282, Kees 2026-12-06: "check the ramp against the skip panel, front and side"): the barrow's
-- plank walkway (wheelbarrow.lua, B.cart.ramp) against the skip and its pay-out panel (skip.lua). --frames 1200.
-- TEST lines:
--   skip / ramp: the skip's box and rim, the deck's height over the rim (B.cart.ramp.over), where the deck and foot are;
--   edge: rays down across the skip's end along the deck's middle line, every 5 cm from 0.5 m inside the skip to 0.5 m
--     out: where the lip lies on the rim and whether there is a gap a wheel drops into;
--   panel: where it stands, its distance to the deck's box and to the walkway's path, rays down in a ring round it (what
--     stands over the ground within reach: ramp boards over the panel's spot show as "over"), and ground to stand on
--     within its reach;
--   clip: rays down on the walkway's path, each hit's height against the line between the path's points (a board or a
--     post sticking up, or a hole, shows as off);
--   shot front / shot side: the camera holds on the deck from the end, then from the side, 120 frames each (for pictures);
--   walk: the player walks the walkway's path up onto the deck; height every 15 frames, "stuck" where it stops gaining.
local f = 0
local R, lo, hi, rim, panel, mid, out
local function flat(v) return Vec(v.x, 0, v.z) end
local function down(at, from)
  return physics.raycast(Vec(at.x, from, at.z), Vec(0, -1, 0), from + 1)
end
local function fmt(v) return v and ("(%.2f, %.2f, %.2f)"):format(v.x, v.y, v.z) or "nil" end
local function segDist(p, a, b) -- distance on the ground from p to the segment a-b
  p, a, b = flat(p), flat(a), flat(b)
  local ab = b - a
  local t = ab:dot(ab) > 1e-9 and math.max(0, math.min(1, (p - a):dot(ab) / ab:dot(ab))) or 0
  return (p - (a + ab * t)):length()
end

local function survey()
  R = shared.cartRamp and shared.cartRamp()
  local eco = shared.economy
  if not (R and R.deck and eco and eco.bounds) then print("TEST setup: no ramp or no skip") return false end
  lo, hi = eco.bounds()
  rim = hi.y - (eco.over or 0)
  mid = (lo + hi) * 0.5
  local d = flat(R.deck - mid)
  out = math.abs(d.x) >= math.abs(d.z) and Vec(d.x >= 0 and 1 or -1, 0, 0) or Vec(0, 0, d.z >= 0 and 1 or -1)
  panel = shared.skipPanel and shared.skipPanel()
  print(("TEST skip: lo %s hi %s rim %.2f m; ramp: deck %s (%.3f m over the rim), foot %s, out %s, %d path points"):format(
    fmt(lo), fmt(hi), rim, fmt(R.deck), R.top - rim, fmt(R.foot), fmt(out), #(R.path or {})))
  -- edge: across the skip's end, on the deck's middle line
  local half = math.abs(out.x) > 0 and (hi.x - lo.x) / 2 or (hi.z - lo.z) / 2
  local face = Vec(mid.x, 0, mid.z) + out * half
  local deckLine = flat(R.deck) - out * flat(R.deck - face):dot(out) -- the deck's middle, moved onto the end's plane
  local row = {}
  for k = -10, 10 do
    local at = deckLine + out * (k * 0.05)
    local hit = down(at, rim + 1.5)
    row[#row + 1] = ("%+.2f:%s"):format(k * 0.05, hit and ("%.2f"):format(hit.pos.y) or "-")
  end
  print("TEST edge (m out from the skip's end : height hit): " .. table.concat(row, " "))
  -- panel
  if panel then
    local dLo, dHi = R.deck - Vec(1.1, 0, 1.1), R.deck + Vec(1.1, 0, 1.1)
    local dx = math.max(dLo.x - panel.x, 0, panel.x - dHi.x)
    local dz = math.max(dLo.z - panel.z, 0, panel.z - dHi.z)
    local nearPath = math.huge
    for i = 2, #(R.path or {}) do nearPath = math.min(nearPath, segDist(panel, R.path[i - 1], R.path[i])) end
    local over, ground = {}, 0
    for k = 0, 7 do
      local a = k * math.pi / 4
      for _, r in ipairs({ 0.5, 1.0, 1.5 }) do
        local at = panel + Vec(math.cos(a) * r, 0, math.sin(a) * r)
        local hit = down(at, 3)
        if hit and hit.pos.y > 0.1 then over[#over + 1] = ("%.1f m @%d deg: %.2f"):format(r, k * 45, hit.pos.y)
        elseif r <= 1.5 then ground = ground + 1 end
      end
    end
    print(("TEST panel: at %s, %.2f m from the deck's box (2.2 m square round its middle), %.2f m from the walkway's path; ground to stand on at %d of 24 ring points; over the ground: %s"):format(
      fmt(panel), math.sqrt(dx * dx + dz * dz), nearPath, ground, #over > 0 and table.concat(over, ", ") or "nothing"))
  else
    print("TEST panel: none (skip.lua has no shared.skipPanel)")
  end
  -- clip: along the walkway's path
  local worst, rows = 0, 0
  for i = 2, #(R.path or {}) do
    local a, b = R.path[i - 1], R.path[i]
    local n = math.max(1, math.floor((flat(b) - flat(a)):length() / 0.25))
    for k = 0, n do
      local t = k / n
      local at = a + (b - a) * t
      local hit = down(at, math.max(a.y, b.y) + 1.5)
      local off = hit and (hit.pos.y - at.y) or -at.y
      if math.abs(off) > 0.06 then
        rows = rows + 1
        if rows <= 12 then print(("TEST clip: leg %d at %s: hit %.2f, line %.2f (off %+.2f m)"):format(i - 1, fmt(at), hit and hit.pos.y or -1, at.y, off)) end
      end
      worst = math.max(worst, math.abs(off))
    end
  end
  print(("TEST clip: %d points more than 6 cm off the path's line, worst %.2f m"):format(rows, worst))
  return true
end

local leg, best, bestAt = 2, -1, 0
hook.Add("Think", "zz_ramp_panel", function()
  f = f + 1
  if f == 30 and not survey() then R = nil end
  if not R then return end
  local across = Vec(-out.z, 0, out.x)
  if f == 60 then
    camera.hold(R.deck + out * 6 + Vec(0, 1.8, 0), R.deck)
    print("TEST shot front: frames 80-180, from the skip's end side")
  elseif f == 180 then
    camera.hold(R.deck + across * 7 + out * -1 + Vec(0, 1.8, 0), R.deck - out * 1)
    print("TEST shot side: frames 200-300, along the skip's side")
  elseif f == 300 then
    camera.release()
    player.teleport(Vec(R.path[1].x, 0, R.path[1].z), flat(R.path[2] - R.path[1]):normalized())
    print("TEST walk: from " .. fmt(R.path[1]))
  elseif f > 310 then
    local pos = player.position()
    local to = R.path[leg]
    if not to then
      player.steer(nil)
      if f % 30 == 0 then print(("TEST walk: on the deck at %s (deck %.2f)"):format(fmt(pos), R.top)) end
      return
    end
    local d = flat(to - pos)
    if d:length() < 0.4 then leg = leg + 1 return end
    player.steer(d:normalized())
    if pos.y > best + 0.02 then best, bestAt = pos.y, f end
    if f % 15 == 0 then print(("TEST walk f=%d leg %d y %.2f to %s"):format(f, leg, pos.y, fmt(to))) end
    if f - bestAt == 90 then print(("TEST walk: no climb for 1.5 s at %s, leg %d (stuck, or on a landing)"):format(fmt(pos), leg)) end
  end
end)
