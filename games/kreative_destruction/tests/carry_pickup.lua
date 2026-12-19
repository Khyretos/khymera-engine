-- carry_pickup.lua: picking a plank up off the ground (BUILD 2026-11-29: "bend down to pick up, no jump into the
-- hands"; Kees 16 Dec 00:22: the pick-up near-instant, KHY_OPTION_QUICK_PICK=0 the slow one). --frames 330.
-- A 1.0 m board is made on open ground 1.5 m ahead of you (no hut or nails needed: BUILD 8041047ae, the old version
-- found no hut plank after the start moved to the yard and stopped with a nil index), then E's pick-up
-- (shared.carryPickUp) walks up to it, bends down and brings it up.
-- TEST lines: where it lay, the frames from E to held, the most the piece moved in one frame on its way up (a jump
-- into the hands is a big step), and that it is carried.
local f, body, last, worst, rose, heldAt = 0, nil, nil, 0, false, nil
hook.Add("Think", "zz_pickup", function()
  f = f + 1
  if f == 20 then
    local me = Vec(0, 0, 10)
    player.teleport(me, Vec(0, 0, -1))
    local s = breakable.structure { pos = Vec(me.x, 0, me.z - 1.5), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.0, 0.04, 0.3), material = "wood", chunk = 1.0, grain = "x" } } }
    body = s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
    if not body then print("TEST FAIL: no board made") end
  end
  if f == 60 and body then
    player.stow(true)
    local p = carry.piece(body)
    print(("TEST lying at y %.2f, %.2f m off"):format(p.pos.y, (p.pos - player.position()):length()))
    shared.carryPickUp(p)
  end
  local h = f > 60 and carry.held()
  if h then
    heldAt = heldAt or f
    if last then worst = math.max(worst, (h.pos - last):length()) end
    last = h.pos
    if h.pos.y > 0.9 then rose = true end
  end
  if f == 320 then
    print(("TEST carried %s, up %s, E to held %s frames, the most it moved in a frame %.3f m (quick pick %s)"):format(
      tostring(carry.held() ~= nil), tostring(rose), heldAt and tostring(heldAt - 60) or "never", worst,
      khy.option("quick_pick") == "0" and "off" or "on"))
  end
end)
