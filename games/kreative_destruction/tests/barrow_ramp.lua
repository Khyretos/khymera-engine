-- barrow_ramp.lua (test, G334): push the barrow round to the walkway's foot and up its first flight, then pull it back
-- down (the stick straight back) for 2 s. A run on 2026-12-07 turned it round 180 degrees backing down the ramp.
-- TEST lines every 15 frames while backing: the barrow's forward, the body's facing, the stick, the cart's tip.
local f, c, leg, phase, at, from = 0, nil, 1, "take", 0, nil
local function flat(v) return Vec(v.x, 0, v.z):normalized() end
local function deg(a, b) return math.deg(math.acos(math.max(-1, math.min(1, a:dot(b))))) end
local function heading(st) return flat(st.pos - (st.grips.left + st.grips.right) * 0.5) end
local way
hook.Add("Think", "zz_barrow_ramp", function()
  f = f + 1
  if f == 20 then c = shared.carts and shared.carts[1] end
  if not c then return end
  local st = cart.state(c.id)
  if phase == "take" and f == 40 then
    local R = shared.cartRamp and shared.cartRamp()
    local foot = R.foot
    -- G344 walkway (flights with landings, R.path): the first flight runs from R.path[1] (its foot) to R.path[2]. Line up
    -- before the foot, out to the barrow's side (as tests/wheelbarrow.lua), then two thirds up the first flight. (The
    -- old way assumed one slope along +z from the foot and walked into the walkway's deck: BUILD e9955afe5, spawn guard
    -- "faces a wall" at (4.05, 0, 1.76).)
    local top1 = R.path and R.path[2] or (foot + (R.run or Vec(0, 0, 1)) * 3)
    local run = Vec(top1.x - foot.x, 0, top1.z - foot.z):normalized()
    local perp = Vec(run.z, 0, -run.x)
    if Vec(st.pos.x - foot.x, 0, st.pos.z - foot.z):dot(perp) < 0 then perp = perp * -1 end
    local upTo = foot + Vec(top1.x - foot.x, 0, top1.z - foot.z) * 0.66
    way = { foot - run * 3.5 + perp * 2.0, foot - run * 2.5, Vec(foot.x, 0, foot.z), Vec(upTo.x, 0, upTo.z) }
    print(("TEST way: foot %s, up the first flight to %s"):format(tostring(foot), tostring(upTo)))
    local mid = shared.cartGripMid(c)
    local fwd = flat(st.pos - mid)
    player.teleport(mid - fwd * 0.5, fwd)
    -- (G334, 179adf965: taken 10 frames after the teleport, the barrow rose to y 1.50 / 1.15 in front of him and stayed
    -- there f90-f330 with his hands 1.9 m up, while he stood still: 188 "faces a wall". tests/wheelbarrow.lua takes it
    -- in the teleport's own frame, and its barrow rolls at y 0.60 from the start (G336 PASS on the same head).)
    print("TEST took: " .. tostring(shared.cartUse()))
    phase = "go"
  elseif phase == "go" then
    local to = way[leg]
    local d = Vec(to.x - st.pos.x, 0, to.z - st.pos.z)
    if d:length() < 0.6 then leg = leg + 1 end
    if not way[leg] or f > 700 then -- (the recipe runs 900 frames: the 2 s back down fits after)
      player.steer(nil)
      phase, at, from = "back", f, heading(st)
      print(("TEST at the top of the push: barrow %s (y %.2f), leg %d"):format(tostring(st.pos), st.pos.y, leg))
      return
    end
    player.steer(d:normalized(), { upTo = math.min(d:length(), 1.2) }) -- the way ends there (spawn guard look ahead, BUILD 1bad4bd02; 1.2 m at most: b302d76a4's turn at the start swept the deck's edge)
  end
  -- (G334, b302d76a4: arms overhead in the shots, a hand 1.23 m off its grip, and no TEST line after 'took' in the
  -- lines.) Every 30 frames while pushing: where he and the barrow are, the hands to the grips and how high the grips
  -- stand over his feet, so the overhead pose is tied to a frame.
  if phase ~= "take" and f % 30 == 0 and shared.pushingCart and shared.pushingCart() then
    local hl, hr, me = player.bone("hand_l"), player.bone("hand_r"), player.position()
    if hl and hr then
      print(("TEST f%d %s: me %s barrow %s, hands to grips %.2f / %.2f m, grips %.2f m over the feet, hands %.2f m over, tip %s, leg %d")
        :format(f, phase, tostring(me), tostring(st.pos), (hl - st.grips.left):length(), (hr - st.grips.right):length(),
        st.grips.left.y - me.y, math.max(hl.y, hr.y) - me.y, tostring(st.tip), leg))
    end
  end
  if phase == "go" or phase == "take" or phase == "done" then
  elseif phase == "back" then
    -- (179adf965: backed 2.8 m into a body at x 15.77 and pressed on for 120 frames, 42 "faces a wall". He backs only
    -- while 0.6 m is clear behind him at knee and chest height, and stops there.)
    local me = player.position()
    local room = 2.5
    for _, hh in ipairs({ 0.4, 1.1 }) do
      local hit = physics.raycast(me + Vec(0, hh, 0), from * -1, 2.5)
      if hit then room = math.min(room, (Vec(hit.pos.x, 0, hit.pos.z) - Vec(me.x, 0, me.z)):length()) end
    end
    if room < 0.6 then
      print(("TEST back stopped f+%d: %.2f m clear behind"):format(f - at, room))
      player.steer(nil); phase = "done"
      return
    end
    player.steer(from * -1, { upTo = room - 0.5 }) -- 2 s backing down the flight
    if (f - at) % 15 == 0 then
      print(("TEST back f+%d: barrow turned %.0f, body %.0f, forward-vs-heading %.0f, y %.2f, tip %s"):format(f - at,
        deg(heading(st), from), deg(flat(player.facing()), from), deg(flat(st.forward), heading(st)), st.pos.y, tostring(st.tip)))
    end
    if f - at >= 120 then player.steer(nil); phase = "done" end
  end
end)
