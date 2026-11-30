-- carry_bump.lua: a held piece survives bumps (BUILD 2026-11-30: a carried plank of 2 bonded chunks bumped the fixed hut
-- at 0.5 m/s, 12 N·s over the hut's 1 N·s, split, and the hands lost it). A 1.2 m plank cut in two chunks is picked up
-- and walked into a standing wooden wall. TEST lines: still held after the bump, the plank's chunks still together, the
-- wall's bonds broken by the bump. KHY_OPTION_GUARD=0 turns the guard off (carry.tune guard 0): the old way, where a
-- split then keeps the biggest part in the hands. KHY_OPTION_SIDECAM=1 films it.
local f = 0
local plankS, wallS, plank = nil, nil, nil
local lostAt, wallBefore, wallZ = nil, nil, nil
local function piece(body)
  for _, q in ipairs(carry.inside(Vec(-60, -1, -60), Vec(60, 5, 60)) or {}) do
    if q.body == body then return q end
  end
end
hook.Add("Think", "zz_bump", function()
  f = f + 1
  local me = player.position()
  if f == 5 and khy.option("guard") then carry.tune { guard = tonumber(khy.option("guard")) } end
  if f == 20 then
    -- the plank lying at his feet, the wall 3 m ahead of him (he faces -z)
    plankS = breakable.structure { pos = Vec(me.x, 0, me.z - 0.6), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.2, 0.05, 0.15), material = "wood", chunk = 0.6, grain = "x" } } }
    wallZ = me.z - 3.2
    wallS = breakable.structure { pos = Vec(me.x, 0, me.z - 3.2), parts = {
      { pos = Vec(0, 1.0, 0), size = Vec(3.0, 2.0, 0.1), material = "wood", chunk = 0.3, grain = "y" } } }
  end
  if f == 40 and plankS then
    plank = (breakable.release(plankS, 1, Vec(0, 0, 0)) or {})[1]
    local p = plank and piece(plank)
    print(("TEST plank: %s, %.1f kg"):format(tostring(p ~= nil), p and p.mass or 0))
  end
  if f == 70 and plank then
    player.stow(true)
    local ok = carry.pickUp(plank)
    print(("TEST pick up: %s"):format(tostring(ok)))
    wallBefore = breakable.pieces(wallS) or -1
  end
  if f == 130 then player.steer(Vec(0, 0, -1)) end      -- walk into the wall
  if f == 230 then player.steer(nil) end
  if f > 75 and f < 260 and not carry.held() and not lostAt then
    lostAt = f
    print(("TEST lost: the plank left the hands at frame %d"):format(f))
  end
  if khy.option("sidecam") and f > 60 then
    local fw = player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 2.6 + fw * 0.2 + Vec(0, 1.2, 0), me + fw * 0.6 + Vec(0, 0.9, 0), { blend = 0 })
  end
  if f == 260 then
    local h = carry.held()
    local wallAfter = breakable.pieces(wallS) or -1
    print(("TEST after the bump: still held %s (%.1f kg), stopped %.2f m from the wall, the wall in %d pieces (was %d)"):format(
      tostring(h ~= nil), h and h.mass or 0, me.z - (wallZ or 0), wallAfter, wallBefore or -1))
    carry.drop()
  end
end)
