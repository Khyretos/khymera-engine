-- carry_place.lua (test): Aim, place (Kees 2026-12-01: "a green transparent example of where the piece will be
-- placed"). A 1.0 m board is picked up and set down 1.9 m ahead where the camera looks. TEST lines: the spot, where
-- the board's middle lies 10, 40 and 80 frames later (m from the spot, flat), and how it was put there.
local f, body, spot = 0, nil, nil
local function nearest()
  local p, best = nil, 9
  for _, q in ipairs(carry.inside(spot - Vec(2, 1, 2), spot + Vec(2, 1, 2)) or {}) do
    local d = (Vec(q.pos.x, 0, q.pos.z) - Vec(spot.x, 0, spot.z)):length()
    if d < best and q.mass > 1 then p, best = q, d end
  end
  return p, best
end
hook.Add("Think", "zz_place", function()
  f = f + 1
  if f == 20 then
    player.teleport(Vec(0, 0, 10), Vec(0, 0, -1))
    local s = breakable.structure { pos = Vec(0.6, 0, 10), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.0, 0.04, 0.3), material = "wood", chunk = 1.0, grain = "x" } } }
    body = (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
  end
  if f == 40 and body then player.stow(true); carry.pickUp(body) end
  if f > 90 and f < 260 then
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + Vec(0, 2.1, 0) + right * 1.6 - fw * 0.6, me + fw * 1.9, { blend = 0 })
  end
  if f == 140 then
    spot = shared.carryPlaceSpot()
    print(("TEST spot %s, held %s"):format(tostring(spot), tostring(carry.held() ~= nil)))
    print(("TEST placed %s"):format(tostring(shared.carryPlace())))
  end
  for _, k in ipairs({ 150, 180, 220 }) do
    if f == k and spot then
      local p, d = nearest()
      print(("TEST %d frames on: %.2f m from the spot, its middle %.2f m up"):format(k - 140, p and d or -1, p and p.pos.y or -1))
    end
  end
end)
