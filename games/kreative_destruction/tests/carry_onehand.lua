-- carry_onehand.lua: one hand or two (Kees 2026-11-30: "one slot if it is under about 20 kg and hand-sized, or long but
-- light; two for bigger or heavier pieces"). Two loose pieces are made (a brick and a lath, each its own small
-- structure part, freed whole) and a heavy beam; carry.lua's rule picks the hands for each. The lath is picked up and
-- carried at the side by its top edge while he walks, then dropped. TEST lines: the hands chosen for each piece, the
-- lath in one hand (carry.hands() 1), the right palm on its top edge (mm), how still the piece is beside the body while
-- walking, and still held. Runs on the plank hut (KHY_OPTION_HUT_MODEL=none); KHY_OPTION_SIDECAM=1 films it.
local f = 0
local made, lath = nil, nil
local worstStep, last, lostAt = 0, nil, nil
local lastFacing, settled = nil, 0
local function inBody(p)
  local me, fw = player.position(), player.facing()
  fw = Vec(fw.x, 0, fw.z):normalized()
  local right = Vec(-fw.z, 0, fw.x)
  local d = p - me
  return Vec(d:dot(right), d.y, d:dot(fw))
end
local function piece(body)
  local p
  for _, q in ipairs(carry.inside(Vec(-50, -1, -50), Vec(50, 5, 50)) or {}) do
    if q.body == body then p = q end
  end
  return p
end
hook.Add("Think", "zz_onehand", function()
  f = f + 1
  local me = player.position()
  if f == 20 then
    -- three parts, apart, none touching: a brick, a 1.2 m lath and a heavy beam
    made = breakable.structure { pos = Vec(me.x + 2, 0, me.z), ground = false, parts = {
      { pos = Vec(0, 0.06, -1.0), size = Vec(0.21, 0.065, 0.10), material = "brick", chunk = 0 },
      { pos = Vec(0, 0.03, 0), size = Vec(1.2, 0.05, 0.04), material = "wood", chunk = 0, grain = "x" },
      { pos = Vec(0, 0.10, -2.2), size = Vec(2.4, 0.2, 0.15), material = "wood", chunk = 0, grain = "x" }, -- behind him: not in his way
    } }
  end
  if f == 40 and made then
    local bodies = {}
    for i = 1, 3 do bodies[i] = (breakable.release(made, i, Vec(0, 0, 0)) or {})[1] end
    lath = bodies[2]
    local names = { "brick", "lath", "beam" }
    for i = 1, 3 do
      local p = bodies[i] and piece(bodies[i])
      if p then
        print(("TEST hands for the %s (%.2f x %.2f x %.2f m, %.1f kg): %d"):format(names[i], p.size.x, p.size.y, p.size.z, p.mass,
          shared.carryHandsFor(p)))
      end
    end
  end
  if f == 80 and lath then
    local p = piece(lath)
    player.teleport(Vec(p.pos.x - 0.45, 0, p.pos.z), Vec(1, 0, 0))
  end
  if f == 90 and lath then
    player.stow(true)
    local before = piece(lath) -- as carry.lua decides: from the piece as it lies (carry.inside leaves out a held one)
    local ok = carry.pickUp(lath)
    if ok and before then carry.hands(shared.carryHandsFor(before)) end
    print(("TEST pick up the lath: %s, in %d hand(s)"):format(tostring(ok), carry.hands()))
  end
  if f > 95 and f < 330 and not carry.held() and not lostAt then
    lostAt = f
    print(("TEST lost: the lath left the hand at frame %d"):format(f))
  end
  if f == 170 then player.steer(Vec(0, 0, 1), { slow = true }) end
  if f == 260 then player.steer(Vec(0, 0, 1)) end
  if f == 330 then player.steer(nil) end
  local p = carry.held and carry.held()
  -- straight stretches only (30 frames after a turn: the piece swings round with him at B.carry.hold.turnRate)
  local fwNow = player.facing()
  if lastFacing and (fwNow - lastFacing):length() > 0.01 then settled = 0 end
  lastFacing = fwNow
  settled = settled + 1
  if p and f > 200 and f < 330 and settled > 30 then
    local b = inBody(p.pos)
    if last and settled > 31 then
      local d = (b - last):length()
      if d > 0.05 then print(("TEST jump of the piece at frame %d: %.0f mm (%.2f %.2f %.2f -> %.2f %.2f %.2f)"):format(f, d * 1000, last.x, last.y, last.z, b.x, b.y, b.z)) end
      worstStep = math.max(worstStep, d)
    end
    last = b
  end
  if f == 250 and p then
    local hand = player.bone("hand_r")
    local top = p.pos.y + p.size.y * 0.5
    print(("TEST piece at the side: %.2f m right, %.2f m up, %.2f m ahead; the right hand %.0f mm over its top edge"):format(
      inBody(p.pos).x, inBody(p.pos).y, inBody(p.pos).z, hand and (hand.y - top) * 1000 or -1))
    if player.handsInPiece then
      local h = player.handsInPiece()
      print(("TEST hand in the piece: worst %.1f mm (%s)"):format(h.worst or 0, tostring(h.part)))
    end
  end
  if khy.option("sidecam") and f > 85 then
    local fw = player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 2.4 + fw * 0.4 + Vec(0, 1.1, 0), me + Vec(0, 0.8, 0), { blend = 0 })
  end
  if f == 335 then
    print(("TEST walking with it in one hand: worst move in a frame %.1f mm, still held %s"):format(worstStep * 1000,
      tostring(carry.held() ~= nil)))
    carry.drop()
  end
end)
