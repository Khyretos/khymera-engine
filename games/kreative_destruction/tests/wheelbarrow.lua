-- The wheelbarrow (wheelbarrow.lua): three boards put in its tray, its handles taken, pushed to the ramp's foot,
-- up the walkway (flights and landings, R.path) to the skip's rim, tipped in. Prints how many ride along, where it got to,
-- and how many land in the skip. tests/run.sh wheelbarrow 1800
local f = 0
local c, R, lo, hi
local boards = {}
local phase = "load"
local lastLoad = nil -- G344: the tray count last frame
local inSkip0 = 0
local worstHand, lastFar, toldWorst -- the hands on the grips: the worst gap, the last far frame logged
-- G515 (n137: both hands 0.79 m off the grips for about 20 frames up the last flight): per walkway leg, the worst
-- hand-to-grip gap and how many frames were over 5 cm
local legHands = {}
local function count(a, b)
  local n = 0
  for _, q in ipairs(carry.inside(a, b) or {}) do if q.mass > 1 then n = n + 1 end end
  return n
end
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
-- the barrow's nose down from level, degrees (its forward axis below the horizon); tipping raises it
-- G344 (BUILD 322e12fe7: the wheel came at the walkway's foot 0.9 m off its middle, passed it, swung round to come back,
-- and climbed the bottom flight on its side edge, 0.44 m off; the feet beside the flight stopped at x 7.24 for 600
-- frames, and it was tipped on the ground beside the skip): the wheel follows the line from `a` to `b`, aiming `ahead` m
-- up the line from where it is level with it, never past `b`, so it closes onto the middle line instead of cutting in.
local function pursue(wheel, a, b, ahead)
  local ab = Vec(b.x - a.x, 0, b.z - a.z)
  local len = ab:length()
  if len < 0.01 then return Vec(b.x - wheel.x, 0, b.z - wheel.z) end
  local u = ab * (1 / len)
  local t = math.max(0, math.min(len, Vec(wheel.x - a.x, 0, wheel.z - a.z):dot(u) + ahead))
  return Vec(a.x + u.x * t - wheel.x, 0, a.z + u.z * t - wheel.z)
end
local function pitch()
  local fw = cart.state(c.id).forward
  return math.deg(math.asin(math.max(-1, math.min(1, -fw.y))))
end
hook.Add("Think", "zz_barrow", function()
  f = f + 1
  if f == 10 then shared.look.setHour(13) end
  -- (steer upTo: the way ends at the next point, so the spawn guard's look ahead stops there; toWall: up to the skip's
  -- rim on purpose. BUILD 1bad4bd02: 689 "faces a wall" lines with the default 8 m look ahead)
  if f == 20 then
    c = shared.carts and shared.carts[1]
    R = shared.cartRamp and shared.cartRamp()
    lo, hi = shared.economy.bounds()
    if not c then log("no wheelbarrow"); return end
    log("cart at %s", tostring(cart.state(c.id).pos))
    log("ramp top %.2f m, deck %s, foot %s; skip %s .. %s", R.top or -1, tostring(R.deck), tostring(R.foot), tostring(lo), tostring(hi))
    inSkip0 = count(lo, hi)
  end
  if not c then return end
  -- G344 (BUILD 322e12fe7: 'in the tray 0' at the tip): where each board leaves the tray
  if f > 110 and phase ~= "done" and phase ~= "regrab" then
    local n = #shared.cartLoad(c)
    if lastLoad and n < lastLoad then
      log("f%d %s: a board left the tray (%d -> %d), cart at %s up %s speed %.2f", f, phase, lastLoad, n,
        tostring(cart.state(c.id).pos), tostring(cart.state(c.id).up), cart.state(c.id).speed)
    end
    lastLoad = n
  end
  if f == 40 then -- three boards dropped into the tray
    local p = cart.state(c.id).pos
    for i = 1, 3 do
      local s = breakable.structure { pos = Vec(p.x, p.y + 0.15 + i * 0.07, p.z), ground = false, parts = {
        { pos = Vec(0, 0.03, 0), size = Vec(0.5, 0.04, 0.18), material = "wood", chunk = 1.0, grain = "x" } } }
      local b = (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
      boards[#boards + 1] = b
    end
  end
  if f == 110 then
    log("in the tray at rest: %d", #shared.cartLoad(c))
    -- stand behind the handles, facing along it, and take them
    local g1 = cart.state(c.id).pos
    local mid = shared.cartGripMid(c)
    local fwd = (g1 - mid); fwd = Vec(fwd.x, 0, fwd.z):normalized()
    player.teleport(mid - fwd * 0.5, fwd)
    local under = physics.raycast(mid - fwd * 0.5 + Vec(0, 1.5, 0), Vec(0, -1, 0), 3)
    if under then log("under the start: %s at %.2f m (body %s)", tostring(under.material), under.pos.y, tostring(under.body)) end
    log("Use took the handles: %s", tostring(shared.cartUse()))
  end
  if f > 120 and phase == "load" then phase = "toFoot" end
  local me = player.position()
  if phase == "toFoot" then
    -- line up before the foot first, so the barrow comes onto the ramp straight: out to the side, 2.5 m before the foot,
    -- then the foot, steering the wheel (it leads the feet by a metre; a 180 degree turn on the spot pulls it backward)
    local up1 = R.path and (R.path[2] - R.path[1]) or R.run -- up the bottom flight
    local run = Vec(up1.x, 0, up1.z):normalized()
    if not R.line then
      local perp = Vec(run.z, 0, -run.x)
      if Vec(me.x - R.foot.x, 0, me.z - R.foot.z):dot(perp) < 0 then perp = perp * -1 end
      -- (G344, 322e12fe7: 3.5 m back and 2 m out, then 2.5 m back left a 90 degree turn in 2.5 m; the wheel overshot
      -- the foot by 0.9 m) 5 m back and 1.5 m out, then 4 m back: the last 4 m run straight along the flight's line
      R.line = { R.foot - run * 5.0 + perp * 1.5, R.foot - run * 4.0, R.foot }
      R.lineAt = 1
    end
    local st = cart.state(c.id)
    local aim = R.line[R.lineAt]
    local d = Vec(aim.x - st.wheel.x, 0, aim.z - st.wheel.z)
    local toFoot = d:length()
    local pastFoot = R.lineAt == #R.line and Vec(st.wheel.x - R.foot.x, 0, st.wheel.z - R.foot.z):dot(run) > 0
    if R.lineAt == #R.line then d = pursue(st.wheel, R.line[#R.line - 1], R.foot, 1.0) end
    if pastFoot then
      phase = "up"; log("at the ramp's foot f%d (wheel past it, %.2f m off its line), in the tray %d", f, toFoot, #shared.cartLoad(c))
    elseif toFoot < 0.5 and R.lineAt < #R.line then
      R.lineAt = R.lineAt + 1
      log("lined up %d of %d f%d, in the tray %d", R.lineAt - 1, #R.line - 1, f, #shared.cartLoad(c))
    elseif toFoot < 0.5 then
      phase = "up"; log("at the ramp's foot f%d, in the tray %d, pushing %s", f, #shared.cartLoad(c), tostring(shared.pushingCart()))
    elseif f > 900 then phase = "up"; log("did not reach the ramp's foot by f900: me %s", tostring(me))
    -- (G336, b302d76a4: 'faces a wall 1.7-1.9 m ahead' at (3.50, 0.68, 5.56) while he turned on the spot at the start
    -- with the barrow: the walkway's deck edge beside him, swept by the turning look. The look ahead is 1.2 m at most:
    -- a wall closer than that is one he walks into.)
    else player.steer(d:normalized(), { upTo = math.min(d:length(), 1.2) }) end
  elseif phase == "up" then
    -- along the walkway (G344: flights with 90 degree landings), point by point (R.path), the barrow ahead of the feet
    R.leg = R.leg or 2
    local to = R.path and R.path[R.leg] or R.deck
    local st = cart.state(c.id)
    -- the next point when the wheel is there, or past it along the way from the point before (it may pass beside it)
    local from = R.path and R.path[R.leg - 1]
    local along = from and Vec(to.x - from.x, 0, to.z - from.z):normalized()
    local past = along and Vec(st.wheel.x - to.x, 0, st.wheel.z - to.z):dot(along) > 0
    if R.path and R.leg < #R.path and (Vec(to.x - st.wheel.x, 0, to.z - st.wheel.z):length() < 0.5 or past) then
      R.leg = R.leg + 1; to = R.path[R.leg]
      log("leg %d of %d f%d, wheel y %.2f", R.leg, #R.path, f, st.wheel.y)
    end
    local d = Vec(to.x - me.x, 0, to.z - me.z)
    if R.leg < #(R.path or {}) then
      d = Vec(to.x - st.wheel.x, 0, to.z - st.wheel.z)
      -- up a flight (from a foot to the landing above): along its middle line (G344, see pursue)
      if R.path and (R.leg - 1) % 2 == 1 then d = pursue(st.wheel, R.path[R.leg - 1], to, 1.0) end
    end
    -- at a landing the feet go onto it before the barrow turns (from the flight below, the turn swings them off its side)
    -- (R.path: the foot, then per landing its middle and the foot of the flight above, then the deck's side and the deck;
    -- a landing's middle is at an even place)
    local corner = R.path and R.leg >= 3 and (R.leg - 1) % 2 == 0 and R.leg - 1 <= #R.path - 3 and R.path[R.leg - 1]
    if corner and (R.feetOn or 0) < R.leg - 1 then
      local c = Vec(corner.x - me.x, 0, corner.z - me.z)
      if c:length() < 0.6 then R.feetOn = R.leg - 1; log("feet on the landing f%d", f) else d = c end
    elseif corner then
      -- on the landing: the wheel aims a metre up the next flight, on its middle line (to the flight's foot only, it
      -- came at it from the side and stopped at the landing's edge beside the flight)
      local on = Vec(to.x - corner.x, 0, to.z - corner.z):normalized()
      local aim = to + on * 1.0
      d = Vec(aim.x - st.wheel.x, 0, aim.z - st.wheel.z)
    end
    -- stuck (its wheel stopped at an edge it would drop off): back up a little, as a player would, then go on
    if f % 30 == 0 then
      if R.wasWheel and Vec(st.wheel.x - R.wasWheel.x, 0, st.wheel.z - R.wasWheel.z):length() < 0.03 and not R.backTill then
        R.backTill = f + 24; log("stuck f%d: backing up", f)
      end
      R.wasWheel = st.wheel
      log("f%d leg %d to %s wheel %s d %s", f, R.leg, tostring(to), tostring(st.wheel), tostring(d))
    end
    if R.backTill then
      if f < R.backTill then d = Vec(-st.forward.x, 0, -st.forward.z) else R.backTill = nil end
    end
    -- On the deck and held by its edge (the barrow's wheel at the far rim stops the feet: Round 7 "walks into the
    -- handles") counts as there too.
    local held = me.y > R.top - 0.05 and R.lastMe and (me - R.lastMe):length() < 0.01
    R.lastMe = me
    if d:length() < 0.3 or held or f > 1600 then
      if not held and d:length() >= 0.3 then
        log("FAIL did not get up the walkway by f1600: feet at %.2f m (deck %.2f m), leg %d of %d", me.y, R.top or -1, R.leg, #(R.path or {}))
      end
      player.steer(nil); phase = "turn"; R.turnAt = f
      log("on the deck f%d at %s, height %.2f, in the tray %d", f, tostring(me), me.y, #shared.cartLoad(c))
      -- turn where the barrow has room: the deck's back half, on its middle (turned where it came on, at the deck's
      -- side, the wheel swung over the rim, stopped there, and the barrow stood 45 degrees across the skip's corner)
      -- G344 (12 Dec): turned as a player turns it, the stick held toward the skip (the barrow swings round at its turn
      -- limit; its wheel stops at the lip, over the skip). player.stand's turn on the spot never finished with the
      -- barrow held ("turning" for 300 frames, 99 degrees off square): 0 of 3 landed in the skip.
      player.steer(nil)
    else
      -- (G336, 15ad44dee: 142 'faces a wall' on the climb: the guard's level ray at chest height met the flight and the
      -- deck ahead, 1.85 m up, while the feet were 0.68 m up the walkway; a climb meets its own slope by design.)
      -- Below the deck the run goes up a slope: no level look ahead; on the deck, only the way to the next point.
      local climbing = R.top and me.y < R.top - 0.05
      player.steer(d:normalized(), climbing and { toWall = true } or { upTo = d:length() })
    end
  elseif phase == "turn" then
    local fw0 = cart.state(c.id).forward
    local off0 = math.deg(math.acos(math.max(-1, math.min(1, Vec(fw0.x, 0, fw0.z):normalized():dot(R.out * -1)))))
    if off0 > 8 and f <= R.turnAt + 300 then player.steer(R.out * -1, { toWall = true })
    else
      local stood = off0 <= 8 and "there" or "timed out"
      player.steer(nil); phase = "edge"; R.edgeAt = f; R.lastMe = nil
      local fw = cart.state(c.id).forward
      local off = math.deg(math.acos(math.max(-1, math.min(1, Vec(fw.x, 0, fw.z):normalized():dot(R.out * -1)))))
      log("facing the skip f%d (%s), barrow %.0f deg off square, in the tray %d, cart at %s", f, stood, off,
        #shared.cartLoad(c), tostring(cart.state(c.id).pos))
    end
  elseif phase == "edge" then
    -- up to the rim, as a player does before tipping: walk on toward the skip until the barrow's wheel holds you
    local held = R.lastMe and (me - R.lastMe):length() < 0.005
    R.lastMe = me
    if (held and f > R.edgeAt + 10) or f > R.edgeAt + 120 then
      player.steer(nil); phase = "tip"; R.tipAt = f
      R.pitch0 = pitch() -- held, not tipped: the angle the regrab must come back to (G336)
      log("at the rim f%d, cart at %s, pitch held %.1f deg", f, tostring(cart.state(c.id).pos), R.pitch0)
    else player.steer(R.out * -1, { toWall = true }) end
  elseif phase == "tip" then
    shared.cartTip = true
    -- G335 (HARD's lean, hardtasks-g335-reach-lean): at full tip the body leans from the ankles to keep the hands on the
    -- grips; the feet must not step meanwhile (HARD's risk note). From the tip's start: how far each foot moved, and the
    -- hands to the grips at full tip (+90).
    local fl, fr = player.bone("foot_l"), player.bone("foot_r")
    if f == R.tipAt + 1 then R.foot0 = { fl, fr }; R.footMove = 0 end
    -- (G335 r2: he may step in behind it while the grips are past his leaned reach; from full tip on, the feet stay)
    if f == R.tipAt + 90 then R.footFull = { fl, fr }; R.footStill = 0 end
    if R.footFull and fl and fr then
      R.footStill = math.max(R.footStill, Vec(fl.x - R.footFull[1].x, 0, fl.z - R.footFull[1].z):length(), Vec(fr.x - R.footFull[2].x, 0, fr.z - R.footFull[2].z):length())
    end
    if R.foot0 and fl and fr then
      R.footMove = math.max(R.footMove, Vec(fl.x - R.foot0[1].x, 0, fl.z - R.foot0[1].z):length(), Vec(fr.x - R.foot0[2].x, 0, fr.z - R.foot0[2].z):length())
    end
    if f == R.tipAt + 90 then
      local st = cart.state(c.id)
      local hl, hr = player.bone("hand_l"), player.bone("hand_r")
      log("full tip f%d: hands to grips %.2f / %.2f m, feet moved at most %.2f m since the tip began", f,
        (hl - st.grips.left):length(), (hr - st.grips.right):length(), R.footMove or -1)
      -- G335 r2: the body's lean and bow drawn, and how far the grips stood past any reach from where the feet are
      local hrch = player.handsReach and player.handsReach() or {}
      log("full tip f%d: leaned %.1f deg, bowed %.1f deg, grips past reach %.2f m (lean cap %.0f)", f,
        hrch.leaned or -1, hrch.bowed or -1, hrch.short or -1, hrch.lean or -1)
    end
    if f == R.tipAt + 150 then
      log("the feet moved at most %.2f m during the tip (%s)", R.footMove or -1, (R.footMove or 1) <= 0.10 and "no step" or "STEPPED")
      log("from full tip on the feet moved at most %.2f m (%s)", R.footStill or -1, (R.footStill or 1) <= 0.10 and "planted" or "STEPPED")
      shared.cartTip = nil
      -- (G336, 15ad44dee: "6 of 3": the 3 boards landed and two broke in two on the skip's floor; the count is
      -- pieces. 3 or more new pieces = all three boards in.)
      local n = count(lo, hi) - inSkip0
      log("tipped: in the tray %d, new in the skip %d of 3%s", #shared.cartLoad(c), math.min(n, 3),
        n > 3 and (" (%d pieces: boards broke in the skip)"):format(n) or "")
      -- G336 (Kees n89: let go while tipped, take it again, "it's permanently tipped"): let go at the tip, Use again
      log("let go while tipped f%d: pitch %.1f deg (held %.1f)", f, pitch(), R.pitch0 or 0)
      shared.cartLetGo()
      phase = "regrab"; R.letAt = f
    end
  elseif phase == "regrab" then
    if f == R.letAt + 30 then shared.cartTake(c); log("taken again f%d", f) end
    if f == R.letAt + 60 then -- 0.5 s after the grab
      local off = math.abs(pitch() - (R.pitch0 or 0))
      log("0.5 s after the grab: pitch %.1f deg, %.1f deg from held level", pitch(), off)
      log("%s barrow level after regrab (<= 5 deg)", off <= 5 and "PASS" or "FAIL")
      shared.cartUse()
      phase = "done"
    end
  end
  if khy.option("boardlog") and f >= 120 and f <= 372 and f % 12 == 0 and boards[1] then
    local st = cart.state(c.id)
    local t = {}
    for i, b in ipairs(boards) do
      local q = carry.piece(b)
      if q then
        local d = q.pos - st.pos
        t[#t + 1] = ("%d:(%.2f %.2f %.2f)"):format(i, d:dot(st.right), d:dot(st.up), d:dot(st.forward))
      end
    end
    local ids = {}
    for _, it in ipairs(shared.cartLoad(c)) do ids[#ids + 1] = ("%s/%.1fkg"):format(tostring(it.body or it.id), it.mass or -1) end
    log("f%d load ids %s", f, table.concat(ids, " "))
    log("f%d boards in cart space (right up forward) %s; cart up %s speed %.2f me %s", f, table.concat(t, " "), tostring(st.up), st.speed, tostring(player.position()))
  end
  if f % ((phase == "up" or phase == "edge") and 10 or 60) == 0 and phase ~= "done" then
    local p = cart.state(c.id).pos
    local st = cart.state(c.id)
    log("f%d %s: me %s cart %s up %s load %d", f, phase, tostring(me), tostring(p), tostring(st.up), #shared.cartLoad(c))
  end
  -- The hands on the grips (BUILD Round 7: the wrists stayed 0.43-0.79 m off them): hand and shoulder to grip, every
  -- 30 frames while pushing.
  if f > 130 and f % 30 == 0 and shared.pushingCart and shared.pushingCart() then
    local st = cart.state(c.id)
    local hl, hr, sl, me = player.bone("hand_l"), player.bone("hand_r"), player.bone("upperarm_l"), player.position()
    if hl and hr and sl then
      log("f%d hands to grips %.2f / %.2f m, left shoulder to grip %.2f m; grip %.2f m up, %.2f m ahead; shoulder %.2f m up",
        f, (hl - st.grips.left):length(), (hr - st.grips.right):length(), (sl - st.grips.left):length(),
        st.grips.left.y - me.y, Vec(st.grips.left.x - me.x, 0, st.grips.left.z - me.z):length(), sl.y - me.y)
    end
  end
  -- Every frame while pushing: the worst hand-to-grip gap, and when a hand is over 0.25 m off, why (BUILD 2026-12-02: a
  -- hard turn put the right hand 0.71 m off for 30 frames): the body's facing against the barrow's, the shoulder to that
  -- grip (out of reach?) and the hand to its shoulder.
  if f > 130 and shared.pushingCart and shared.pushingCart() then
    local st = cart.state(c.id)
    local hl, hr = player.bone("hand_l"), player.bone("hand_r")
    local sl, sr = player.bone("upperarm_l"), player.bone("upperarm_r")
    if hl and hr and sl and sr then
      local dl, dr = (hl - st.grips.left):length(), (hr - st.grips.right):length()
      worstHand = math.max(worstHand or 0, dl, dr)
      if phase == "up" and R.leg then
        local h = legHands[R.leg] or { worst = 0, over = 0, n = 0 }
        legHands[R.leg] = h
        h.worst = math.max(h.worst, dl, dr)
        h.n = h.n + 1
        if math.max(dl, dr) > 0.05 then h.over = h.over + 1 end
      end
      if math.max(dl, dr) > 0.25 and f - (lastFar or -99) >= 2 then
        lastFar = f
        local across = st.grips.right - st.grips.left
        local cartFwd = Vec(-across.z, 0, across.x):normalized()
        local fa = player.facing()
        local deg = math.deg(math.acos(math.max(-1, math.min(1, Vec(fa.x, 0, fa.z):normalized():dot(cartFwd)))))
        -- the far grip and hand in the body's frame (right, up, ahead of the feet)
        local fw = Vec(fa.x, 0, fa.z):normalized()
        local rt = Vec(fw.z, 0, -fw.x)
        local me = player.position()
        local g = dl > dr and st.grips.left or st.grips.right
        local h = dl > dr and hl or hr
        local function loc(v) local d = v - me; return ("(%.2f, %.2f, %.2f)"):format(d:dot(rt), d.y, d:dot(fw)) end
        log("f%d %s hand far: %.2f / %.2f m; facing %.0f deg off the barrow; shoulder to grip %.2f / %.2f m; hand to shoulder %.2f / %.2f m; far grip %s hand %s",
          f, phase, dl, dr, 180 - deg, (sl - st.grips.left):length(), (sr - st.grips.right):length(), (hl - sl):length(), (hr - sr):length(), loc(g), loc(h))
      end
    end
  end
  if phase == "done" and worstHand and not toldWorst then
    toldWorst = true
    log("worst hand to grip while pushing: %.2f m", worstHand)
    -- G515: each leg up the walkway (R.path: legs 2, 4, .. go up a flight; the last flight is the leg before the deck)
    for leg = 2, #(R.path or {}) do
      local h = legHands[leg]
      if h then log("G515 leg %d: worst hand to grip %.2f m, %d of %d frames over 5 cm", leg, h.worst, h.over, h.n) end
    end
    local last = legHands[#(R.path or {}) - 1]
    if last then
      log("G515 %s last flight: worst hand to grip %.2f m (old fault 0.79 m; bar 0.25 m)", last.worst < 0.25 and "PASS" or "FAIL", last.worst)
      log("G515 %s last flight per frame under 5 cm (%d of %d frames over)", last.over == 0 and "PASS" or "FAIL", last.over, last.n)
    else
      log("G515 FAIL no frames pushed up the last flight")
    end
  end
  if khy.option("barrowcam") and f > 20 then
    local p = cart.state(c.id).pos
    camera.hold(p + Vec(-2.6, 2.4, 3.2), p + Vec(0, 0.4, 0), { blend = 0.1 })
  end
end)
