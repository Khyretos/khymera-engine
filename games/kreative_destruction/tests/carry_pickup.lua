-- carry_pickup.lua: picking a plank up off the ground (BUILD 2026-11-29: "bend down to pick up, no jump into the
-- hands"). Run as nail_pull.lua (--frames 330): a wall plank is freed and lands on the ground 1.5 m off; E's pick-up
-- (shared.carryPickUp) walks up to its side, bends down to it and brings it up. TEST lines: it was walked to, how fast
-- the piece moved at most in one frame on its way up (a jump into the hands is a big step), and that it is carried.
-- Runs on the plank hut: run with KHY_OPTION_HUT_MODEL=none (the level's Synty shed has other nails).
local f, body, last, worst, rose = 0, nil, nil, 0, false
local function plank()
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.9 and n.pos.y < 1.4 and not n.gone then return n end
  end
end
hook.Add("Think", "zz_pickup", function()
  f = f + 1
  if f == 30 then
    local n = plank()
    local bodies = breakable.release(shared.hut.id, n.plank, Vec(0, 0, 1.5))
    body = bodies and bodies[1]
    player.teleport(Vec(n.pos.x + 0.2, 0, n.pos.z + 2.6), Vec(0, 0, -1))
  end
  if f == 120 and body then
    local p = carry.piece(body)
    print(("TEST lying at y %.2f, %.2f m off"):format(p.pos.y, (p.pos - player.position()):length()))
    shared.carryPickUp(p)
  end
  local h = f > 120 and carry.held()
  if h then
    if last then worst = math.max(worst, (h.pos - last):length()) end
    last = h.pos
    if h.pos.y > 0.9 then rose = true end
  end
  if f == 320 then
    print(("TEST carried %s, up %s, the most it moved in a frame %.3f m"):format(tostring(carry.held() ~= nil), tostring(rose), worst))
  end
end)
