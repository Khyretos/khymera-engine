-- carry_throw.lua: throwing a carried plank into the skip (Kees 2026-11-30: "hold E to throw into the container with an arc",
-- "it's too hard to get pieces in, too high"). Runs on the plank hut (KHY_OPTION_HUT_MODEL=none), --frames 400. A wall
-- plank is freed and picked up, it is held across and he is put 2.0 m from the skip's back long side facing it and holds the throw as long as
-- it takes to land mid-skip. TEST lines: a tap is a drop (no speed), a 60 ms hold a lob, the full charge the plank's
-- fastest (its weight, his strength, never past 5 m); no assist (B.carry.throw.assist 0); the plank came to rest in the skip.
local f, body = 0, nil
local arcHeld = nil
local function plank()
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.9 and n.pos.y < 1.4 and not n.gone then return n end
  end
end
local lo, hi, thrownKg, before = nil, nil, 0, {}
-- (G281, 9f0c6592f: from 1.2 m out no hold landed down inside: the planned throw ended 2.16 m off the middle. The hold
-- search now tries the next stand back or in when it finds no run of holds landing inside: 1.2, 1.6, 0.9, 2.0 m out.)
local OUTS, tryN = { 1.2, 1.6, 0.9, 2.0 }, 1
local lastYaw
local lostAt, waited, plankAt, thrownAt
-- what the thrown piece touches in its first second (hook "Contact": a, b, speed, pos)
hook.Add("Contact", "zz_throw", function(c)
  if not (body and thrownAt and f - thrownAt <= 60) then return end
  if c.a == body or c.b == body then
    local other = c.a == body and c.b or c.a
    local q = carry.piece(other)
    print(("TEST contact f+%d with body %s (%s) at %s, %.1f m/s"):format(f - thrownAt, tostring(other),
      q and ("piece %.1f kg %s of object %s, size %s"):format(q.mass or 0, tostring(q.material), tostring(q.object), tostring(q.size)) or "not a loose piece", tostring(c.pos), c.speed or 0))
  end
end)
local named = false
hook.Add("Think", "zz_throw", function()
  if f == 10 and not named then
    named = true
    for k, st in pairs(shared.structures or {}) do print(("TEST structure %s = object %s"):format(k, tostring(st.id))) end
  end
  -- a piece that leaves the hands before it should (BUILD 2026-11-30: another script removed the plank's body)
  if f > 150 and f < 230 and carry.held and not carry.held() and not lostAt then
    lostAt = f
    print(("TEST lost: the piece left the hands at frame %d (the log's 'carry: the held piece' line says why)"):format(f))
  end
  -- the pick-up walks up to the plank first, and how long that takes depends on the machine: wait (up to 600
  -- updates) until it is in his hands before the rest of the test's frames go on
  if f == 72 and not carry.held() and (waited or 0) < 600 then waited = (waited or 0) + 1; return end
  f = f + 1
  if f == 30 then
    local n = plank()
    local bodies = breakable.release(shared.hut.id, n.plank, Vec(0, 0, 0.6))
    body = bodies and bodies[1]
    plankAt = Vec(n.pos.x, n.pos.y, n.pos.z)
    player.teleport(Vec(n.pos.x + 0.2, 0, n.pos.z + 1.6), Vec(0, 0, -1))
  end
  if f == 70 then
    local pc = body and carry.piece(body)
    if not pc and plankAt then -- the freed plank may land as another body (it splits or merges as it falls):
      -- the biggest loose piece within 1.5 m of where it came out
      for _, q in ipairs(carry.inside(plankAt - Vec(1.5, 1.5, 1.5), plankAt + Vec(1.5, 1.5, 1.5)) or {}) do
        if not pc or q.mass > pc.mass then pc = q end
      end
      body = pc and pc.body or body
    end
    local ok = pc and shared.carryPickUp(pc)
    print(("TEST pieces near the plank: %d"):format(#(plankAt and carry.inside(plankAt - Vec(1.5, 1.5, 1.5), plankAt + Vec(1.5, 1.5, 1.5)) or {})))
    print(("TEST pick-up asked: body %s, piece %s, answer %s"):format(tostring(body), tostring(pc ~= nil), tostring(ok)))
  end -- the whole pick-up, as E does it (walks up first)
  if f == 145 then print(("TEST pick up: %s (after waiting %d updates for the walk-up)"):format(tostring(carry.held() ~= nil), waited or 0)) end
  if f == 165 then
    -- (G281, 18d740028: end first from the back side, the 2 m plank had to come down inside the skip's 2.4 m width:
    -- it came to rest on the near rim, and the arc seen from behind was a short hook. Thrown from the back long side it
    -- goes in held across, lying along the skip's 4.7 m length: the specific way for this side.)
    print("TEST held across (lies along the skip's length when it lands)")
  end
  if f == 150 then
    lo, hi = shared.economy.bounds()
    local mid = (lo + hi) * 0.5
    -- end first the plank reaches 2.3 m ahead: further back than across. Along the skip's long side (PC check
    -- 2026-11-30: a 2 m plank across the real 1.8 m-wide Synty skip lay on its rims)
    -- (from the back: the yard kit's plank ramp now leans on the skip's front, +z, and a throw from there lands on it)
    -- (G281, 18d740028: from 2.8 m every arc met the near wall or its rim; from 2.0 m a 5-6 m/s throw clears the
    -- 1.8 m rim and comes down mid-skip)
    -- (G281, b302d76a4: from 2.0 m the arc's top came 1.5 m out, before the rim: the plank met the rim at 1.72 m on
    -- its way down and fell back outside, and every hold the plan tried ended on the near wall. From 1.2 m the rim
    -- comes while it still rises: a 4.7-5.4 m/s throw clears it by 0.3-0.6 m and lands mid-skip [hand maths].)
    local out = OUTS[tryN]
    local from, facing = Vec(mid.x, 0, lo.z - out), Vec(0, 0, 1)
    -- (G281: from the west end it landed on the barrow walkway's deck (e9955afe5), from the east end on what stands past
    -- that end, 0.7-1 m out at 1.4 m high (1bad4bd02). The back, -z, long side has nothing in the way; the plank, end
    -- first, goes in across the skip's 2.4 m width.)
    print(("TEST throw from the back (-z) long side, %.1f m out"):format(out))
    print(("TEST skip %.2f x %.2f x %.2f m, thrown along its %s"):format(hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, facing.x ~= 0 and "x" or "z"))
    -- (G281, b302d76a4: he stood there with empty hands and the skip stayed empty: [theory] the 2 m plank held across
    -- met what stands beside that spot. The spot is moved along the side, 0.5 m at a time, to the first where 1.2 m
    -- either way at 0.9 and 1.4 m high is clear and there is floor under it.)
    local function clear(p)
      if not physics.raycast(p + Vec(0, 1.0, 0), Vec(0, -1, 0), 1.3) then return false end
      for _, h in ipairs({ 0.9, 1.4 }) do
        for _, d in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0) }) do
          if physics.raycast(p + Vec(0, h, 0), d, 1.2) then return false end
        end
      end
      return true
    end
    for _, dx in ipairs({ 0, -0.5, 0.5, -1.0, 1.0, -1.5, 1.5 }) do
      local p = Vec(mid.x + dx, 0, lo.z - out)
      if clear(p) then from = p; print(("TEST stand %.1f m along the side from its middle: clear"):format(dx)); break end
    end
    player.teleport(from, facing)
  end
  if f == 151 or f == 200 or f == 229 then print(("TEST f%d holding %s, facing %s"):format(f, tostring(carry.held() ~= nil), tostring(player.facing()))) end
  -- (G281, 9f0c6592f: every hold landed along +x at the stand's own z, 'lands at (9.68 .. 11.54, ..., -3.054)': at the plan
  -- he faced along the skip, not into it. Something turned him after the f150 stand (since G240 r4 the hands turn with
  -- the piece on the way up [theory]); the plan throws the way he faces (carry.lua throwDir). He is turned to face the
  -- skip again just before the plan.)
  -- (coordinator 14 Dec: what turned him? Run it once more with KHY_CARRY_PICK_TURN=0, G240 r4's pick-up turn off, as
  -- the control.) His facing every 10 frames from the pick-up to the plan, and whenever it turns more than 2 deg in a frame.
  do
    local fc = player.facing()
    if fc then
      local yaw = math.deg(math.atan(fc.x, fc.z))
      if f >= 60 and f <= 230 and (f % 10 == 0 or (lastYaw and math.abs((yaw - lastYaw + 180) % 360 - 180) > 2)) then
        print(("TEST f%d facing yaw %.1f deg %s"):format(f, yaw, lastYaw and ("%+.1f"):format((yaw - lastYaw + 180) % 360 - 180) or ""))
      end
      lastYaw = yaw
    end
  end
  if f == 228 and carry.held() then
    local fc = player.facing()
    if fc and fc.z < 0.99 then
      print(("TEST f%d he faced %s: turned to face the skip (0, 0, 1) again"):format(f, tostring(fc)))
      player.teleport(player.position(), Vec(0, 0, 1))
    end
  end
  if f == 230 and not carry.held() then print("TEST plan: nothing held, no throw"); f = 231 end
  if f == 230 then
    local tap = shared.carryThrowSpeed(0.03)
    local lob = shared.carryThrowSpeed(0.06)
    local full = shared.carryThrowSpeed(3.0)
    print(("TEST speeds (%.1f kg): tap %s, lob %.1f m/s, full charge %.1f m/s"):format((carry.held() or { mass = 0 }).mass, tostring(tap), lob, full))
    local me = player.position()
    local function reach(speed)
      local _, _, landAt = shared.carryThrowPlan(speed)
      return landAt and Vec(landAt.x - me.x, 0, landAt.z - me.z):length() or 0
    end
    print(("TEST reach: lob %.2f m, full %.2f m (never past %.1f m)"):format(reach(lob), reach(full), shared.balance.carry.throw.range))
    -- no assist (Kees 11:49: "a little puzzling and skill"): the player holds as long as it takes; here the hold
    -- whose arc ends nearest the skip's middle
    local mid = (lo + hi) * 0.5
    local bestHold, bestOff, bestInside = nil, 1e9, false
    local holds, ins = {}, {}
    for i = 0, 60 do
      local hold = 0.05 + i * 0.025
      -- (G281, 1b71ea8cb: every hold landed along +x at the stand's own z while he faced +z. carryThrowSpeed returns two
      -- values, the speed and the charge, and as the last argument both went on: plan(speed, charge) aims where the
      -- camera looks once there is a charge (carry.lua throwDir), and the camera looked along the skip. The throw itself,
      -- carryThrow(speed), goes the way he faces. The plan now takes the speed alone, as the throw does.)
      local _, _, landAt = shared.carryThrowPlan((shared.carryThrowSpeed(hold)))
      if i % 3 == 0 then print(("TEST hold %.2f s: %.1f m/s, lands at %s"):format(hold, shared.carryThrowSpeed(hold), tostring(landAt))) end
      -- (G281, 179adf965: the pick was the plan nearest the middle wherever it ended: 'lands at (9.000, 1.725, -1.994)',
      -- 0.2 m inside the near wall at rim height, and the held-across plank's near edge met the rim (contact y 1.83 at
      -- z -2.12) and fell outside. Only a landing down inside, 0.7 m in from the near wall and under 1.4 m over the
      -- skip's foot, counts.)
      local inside = landAt and landAt.z > lo.z + 0.7 and landAt.z < hi.z - 0.3 and landAt.x > lo.x + 0.3 and landAt.x < hi.x - 0.3
        and landAt.y < lo.y + 1.4
      holds[i], ins[i] = { hold = hold, landAt = landAt }, inside and true or false
      if landAt and not inside then
        local off = Vec(landAt.x - mid.x, 0, landAt.z - mid.z):length()
        if off < bestOff then bestHold, bestOff = hold, off end
      end
    end
    -- (G281, 5d4b9a34d: the hold picked, 0.55 s, was the first one inside: right on the edge between clearing the near
    -- rim and meeting it. Planned again at the throw it ended on the rim (1.82 m up, 0.2 m in), the plank met the rim at
    -- f+26 and dropped back at his feet. The hold now is the middle of the longest run of holds that all land down
    -- inside, so the holds either side of it land inside too: a margin over the rim both ways.)
    local runA, runB, a = nil, nil, nil
    for i = 0, 61 do
      if ins[i] then a = a or i
      elseif a then
        if not runA or (i - 1 - a) > (runB - runA) then runA, runB = a, i - 1 end
        a = nil
      end
    end
    if runA then
      local m = (runA + runB) // 2
      bestHold, bestInside = holds[m].hold, true
      local l = holds[m].landAt
      bestOff = Vec(l.x - mid.x, 0, l.z - mid.z):length()
      print(("TEST plan: holds %.3f..%.3f s land down inside (%d of them), the middle one is used"):format(holds[runA].hold, holds[runB].hold, runB - runA + 1))
      if runB - runA < 2 then print("TEST plan: the run is under 3 holds long, no margin either side") end
    end
    if not runA and tryN < #OUTS then
      tryN = tryN + 1
      print(("TEST plan: no hold lands down inside from %.1f m out; the next stand, %.1f m out"):format(OUTS[tryN - 1], OUTS[tryN]))
      f = 149 -- the stand again (f150), still holding the plank, and the plan again at f230
      return
    end
    local speed = shared.carryThrowSpeed(bestHold)
    local _, _, landAt, _, assisted = shared.carryThrowPlan(speed)
    print(("TEST plan: held %.2f s, assisted %s, lands at %s, %.2f m off the middle"):format(bestHold, tostring(assisted), tostring(landAt), bestOff))
    thrownKg = carry.held().mass
    body = carry.held().body or body
    -- KHY_OPTION_ARCSHOT=1: the arc line drawn as the player sees it while holding, 60 frames before the throw
    if khy.option("arcshot") then shared.carryShowArc(bestHold); arcHeld = { speed = speed, at = f + 60 }; return end
    for _, q in ipairs(carry.inside(lo, Vec(hi.x, hi.y + 1, hi.z)) or {}) do before[q.body] = true end
    local _, pv = shared.carryThrowPlan(speed)
    print(("TEST planned velocity %s (%.1f m/s)"):format(tostring(pv), pv and pv:length() or 0))
    print(("TEST at the throw: held at %s, he at %s facing %s"):format(tostring(carry.held().pos), tostring(player.position()), tostring(player.facing())))
    do -- what is in the way: straight up from the piece, and along its first 0.6 s
      local hp = carry.held().pos
      for _, d in ipairs({ { "up", Vec(0, 1, 0) }, { "along", (pv or Vec(0, 1, 0)):normalized() } }) do
        local hit = physics.raycast(hp + d[2] * 1.1, d[2], 3)
        print(("TEST in the way %s: %s"):format(d[1], hit and ("%s at %s, body %s"):format(tostring(hit.distance or hit.dist), tostring(hit.pos or hit.point), tostring(hit.body)) or "nothing"))
      end
    end
    shared.carryThrow(speed)
    print(("TEST velocity right after carry.throw %s"):format(tostring(physics.velocity(body))))
    thrownAt = f
    if khy.option("away") then player.teleport(player.position() + Vec(6, 0, 0), player.facing()) end -- a probe: he is not in its way
  end
  if arcHeld and f == arcHeld.at then
    shared.carryShowArc(nil)
    for _, q in ipairs(carry.inside(lo, Vec(hi.x, hi.y + 1, hi.z)) or {}) do before[q.body] = true end
    shared.carryThrow(arcHeld.speed)
    thrownAt = f
  end
  if khy.option("sidecam") and f > 150 and lo then -- KHY_OPTION_SIDECAM=1: a camera beside him and the skip for the clip
    local me = player.position()
    local mid = (lo + hi) * 0.5
    local fw = player.facing()
    local side = Vec(-fw.z, 0, fw.x)
    -- (179adf965: "side camera is not a side view": it stood 3 m behind him. Now 4.5 m out to his side, level with the
    -- gap between him and the skip, so the arc over the near rim is seen from the side)
    local between = Vec((me.x + mid.x) * 0.5, 1.4, (me.z + mid.z) * 0.5)
    camera.hold(between + side * 4.5 + Vec(0, 0.6, 0), between, { blend = 0 })
  elseif lo and (thrownAt or 0) > 0 and f >= thrownAt then
    -- (G838, BUILD dfa439c21: after the throw the chase camera stood with a wall on its right, between it and the skip;
    -- the camera fade drew that wall half see-through and dark over half the picture, the sky too. From the throw on,
    -- the camera stands behind him and to his left, looking at the skip's middle, pulled in short of anything in the way.)
    local me = player.position()
    local mid = (lo + hi) * 0.5
    local fw = player.facing()
    local side = Vec(-fw.z, 0, fw.x) -- his right
    local eye = me + Vec(0, 1.6, 0)
    local want = me - fw * 3.0 - side * 1.2 + Vec(0, 2.4, 0)
    local d = want - eye
    local len = d:length()
    local hit = len > 1e-3 and physics.raycast(eye, d * (1 / len), len) or nil
    local at = (hit and hit.pos) and (hit.pos - d * (0.3 / len)) or want
    camera.hold(at, Vec(mid.x, 1.0, mid.z), { blend = 0 })
  end
  -- the thrown piece's path (every 4 frames from the throw until the check)
  if body and (thrownAt or 0) > 0 and f > thrownAt and f <= 380 and ((f - thrownAt) % 4 == 0 or f - thrownAt < 4) then
    local q = carry.piece(body)
    if q then print(("TEST path f+%d %s v %s"):format(f - thrownAt, tostring(q.pos), tostring(physics.velocity and physics.velocity(body)))) end
  end
  if f == 380 and body then
    local inside = carry.inside(lo, Vec(hi.x, hi.y + 1, hi.z))
    -- a plank may break on the skip's floor: what came in is the new pieces' weight (the thrown one, or its parts)
    local newKg = 0
    for _, q in ipairs(inside or {}) do
      if not before[q.body] then newKg = newKg + (q.mass or 0) end
    end
    local q = body and carry.piece(body)
    if q then print(("TEST the thrown plank lies at %s (skip %s .. %s)"):format(tostring(q.pos), tostring(lo), tostring(hi))) end
    -- (G281, 18d740028 said "in it true" with the plank lying on the near rim 1.86 m up: in it = down inside, its
    -- middle under 1.4 m over the skip's foot)
    local low = not q or q.pos.y < lo.y + 1.4
    print(("TEST thrown: %.1f kg thrown, %.1f kg of new pieces in the skip, in it %s%s"):format(thrownKg, newKg,
      tostring(newKg > thrownKg * 0.9 and low), low and "" or " (it lies on the rim)"))
  end
end)
