-- The wheelbarrow (wheelbarrow.lua): three boards put in its tray, its handles taken, pushed to the ramp's foot,
-- up the ramp to the skip's rim, tipped in. Prints how many ride along, where it got to, and how many land in the
-- skip. NOBUILD=1 F=900 kdtests.sh wheelbarrow
local f = 0
local c, R, lo, hi
local boards = {}
local phase = "load"
local inSkip0 = 0
local worstHand, lastFar, toldWorst -- the hands on the grips: the worst gap, the last far frame logged
local function count(a, b)
  local n = 0
  for _, q in ipairs(carry.inside(a, b) or {}) do if q.mass > 1 then n = n + 1 end end
  return n
end
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
hook.Add("Think", "zz_barrow", function()
  f = f + 1
  if f == 10 then shared.look.setHour(13) end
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
    -- line up 2.5 m before the foot first, so the barrow comes onto the ramp straight
    local run = Vec(R.run.x, 0, R.run.z):normalized()
    local aim = R.lined and R.foot or (R.foot - run * 2.5)
    local d = Vec(aim.x - me.x, 0, aim.z - me.z)
    if not R.lined and d:length() < 0.45 then
      R.lined = true; log("lined up f%d, in the tray %d", f, #shared.cartLoad(c))
    elseif R.lined and d:length() < 0.45 then
      phase = "up"; log("at the ramp's foot f%d, in the tray %d, pushing %s", f, #shared.cartLoad(c), tostring(shared.pushingCart()))
    elseif f > 900 then phase = "up"; log("did not reach the ramp's foot by f900: me %s", tostring(me))
    else player.steer(d:normalized()) end
  elseif phase == "up" then
    local d = Vec(R.deck.x - me.x, 0, R.deck.z - me.z)
    -- On the deck and held by its edge (the barrow's wheel at the far rim stops the feet: Round 7 "walks into the
    -- handles") counts as there too.
    local held = me.y > R.top - 0.05 and R.lastMe and (me - R.lastMe):length() < 0.01
    R.lastMe = me
    if d:length() < 0.3 or held or f > 1500 then
      player.steer(nil); phase = "turn"; R.turnAt = f
      log("on the deck f%d at %s, height %.2f, in the tray %d", f, tostring(me), me.y, #shared.cartLoad(c))
      player.stand(me, R.out * -1, { seconds = 1.5 })
    else player.steer(d:normalized()) end
  elseif phase == "turn" then
    if player.standing() == "there" or f > R.turnAt + 120 then
      player.stand(nil); phase = "edge"; R.edgeAt = f; R.lastMe = nil
      log("facing the skip f%d, in the tray %d, cart at %s", f, #shared.cartLoad(c), tostring(cart.state(c.id).pos))
    end
  elseif phase == "edge" then
    -- up to the rim, as a player does before tipping: walk on toward the skip until the barrow's wheel holds you
    local held = R.lastMe and (me - R.lastMe):length() < 0.005
    R.lastMe = me
    if (held and f > R.edgeAt + 10) or f > R.edgeAt + 120 then
      player.steer(nil); phase = "tip"; R.tipAt = f
      log("at the rim f%d, cart at %s", f, tostring(cart.state(c.id).pos))
    else player.steer(R.out * -1) end
  elseif phase == "tip" then
    shared.cartTip = true
    if f == R.tipAt + 150 then
      shared.cartTip = nil
      log("tipped: in the tray %d, new in the skip %d of 3", #shared.cartLoad(c), count(lo, hi) - inSkip0)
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
  end
  if khy.option("barrowcam") and f > 20 then
    local p = cart.state(c.id).pos
    camera.hold(p + Vec(-2.6, 2.4, 3.2), p + Vec(0, 0.4, 0), { blend = 0.1 })
  end
end)
