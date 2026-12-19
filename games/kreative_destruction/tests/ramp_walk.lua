-- ramp_walk.lua: walking up and down the skip's ramp with nothing in your hands (Kees 16 Dec 00:22: "on the ramp there
-- is no foot IK, it's floating, the legs are flailing"). BUILD 8041047ae filmed pickup_ramp.lua (the barrow pushed up
-- the old pickup ramp) for this, which the barrow's pose decides, so KHY_OPTION_KD_CLIPS=1 and =0 came out the same.
-- --frames 760 (the down line prints at f740: a shorter run ends before it), with KHY_OPTION_KD_CLIPS=1 and =0. A side camera on the ramp (KHY_OPTION_RAMPCAM=chase: the game's).
-- Each frame: each foot's sole over the surface right under it (a ray down), the body's feet point over the surface.
-- The foot bone is the ankle, so the numbers are read against a flat walk first (BUILD 16 Dec: 0.12 / 0.17 m with no
-- flat number beside them): the start is 5 m before the ramp's foot (there the spawn guard also has its 2 m free).
-- TEST lines per leg of the walk (flat, up, down): frames, the lower foot's height over the surface (mean, worst: a floating
-- body), the frames the lower foot is over 6 cm up while the body is on the ground, and the worst frame-to-frame jump
-- of a foot (flailing).
local f, R, phase, st = 0, nil, nil, nil
local function surface(p)
  local hit = physics.raycast(Vec(p.x, p.y + 0.6, p.z), Vec(0, -1, 0), 2.5)
  return hit and hit.pos.y or nil
end
local function begin(name)
  st = { name = name, n = 0, low = 0, worst = 0, floating = 0, jump = 0, lastL = nil, lastR = nil, from = player.position() }
end
local function report()
  if not st then return end
  local me = player.position()
  print(("TEST ramp %s: from %.2f %.2f %.2f to %.2f %.2f %.2f"):format(st.name, st.from.x, st.from.y, st.from.z, me.x, me.y, me.z))
  print(("TEST ramp %s: %d frames, lower foot over the surface mean %.3f worst %.3f m, floating %d frames, foot jump worst %.3f m (clips %s)"):format(
    st.name, st.n, st.n > 0 and st.low / st.n or 0, st.worst, st.floating, st.jump, khy.option("kd_clips") == "0" and "off" or "on"))
end
hook.Add("Think", "zz_rampwalk", function()
  f = f + 1
  if f == 10 then shared.look.setHour(13) end
  if f == 20 then
    R = shared.cartRamp and shared.cartRamp()
    if not (R and R.foot and R.deck) then print("TEST FAIL: no skip ramp"); return end
    player.stow(true)
    -- (BUILD r6: walking along R.run from 5 m back met a wall 2.45 m ahead and he stood beside the ramp: now from the
    -- ramp's foot straight at its deck, the flat stretch the 3 m behind the foot on that line)
    local d = Vec(R.deck.x - R.foot.x, 0, R.deck.z - R.foot.z)
    R.up = d * (1 / math.max(0.01, d:length()))
    R.start = R.foot - R.up * 3
    local wallHit = physics.raycast(R.start + Vec(0, 0.4, 0), R.up, 3)
    if wallHit and wallHit.normal.y < 0.5 then R.start = R.foot end
    print(("TEST start %.2f %.2f, up the line %.2f %.2f"):format(R.start.x, R.start.z, R.up.x, R.up.z))
    player.teleport(R.start, R.up)
    -- (BUILD r5: up 260 frames with the feet not moving at all: what is ahead on the way up, at shin and chest height,
    -- and its normal: a slope reads normal.y about 0.92, a wall about 0)
    print(("TEST ramp at foot %.2f %.2f %.2f, deck %.2f %.2f %.2f, run %.2f %.2f, top %.2f"):format(R.foot.x, R.foot.y, R.foot.z,
      R.deck.x, R.deck.y, R.deck.z, R.run.x, R.run.z, R.top or -1))
    for _, h in ipairs({ 0.15, 0.4, 1.2 }) do
      local hit = physics.raycast(R.start + Vec(0, h, 0), R.up, 12)
      print(("TEST ahead at %.2f m up: %s"):format(h, hit and ("%.2f m, normal y %.2f, body %s"):format(hit.distance, hit.normal.y, tostring(hit.body)) or "nothing in 12 m"))
    end
  end
  if not (R and R.foot) then return end
  if khy.option("rampcam") ~= "chase" and f > 20 then
    local mid = (R.foot + R.deck) * 0.5
    camera.hold(mid - R.out * 6 + Vec(0, 1.4, 0), mid + Vec(0, 0.8, 0), { blend = 0 })
  end
  if f == 40 then phase = "flat"; begin("flat") end
  local me = player.position()
  if phase == "flat" then
    local left = (Vec(R.foot.x, 0, R.foot.z) - Vec(me.x, 0, me.z)):length()
    if left > 0.6 and f < 200 then player.steer(R.up, { toWall = true }) else report(); phase = "up"; begin("up") end
  end
  if phase == "up" then
    local left = (Vec(R.deck.x, 0, R.deck.z) - Vec(me.x, 0, me.z)):length()
    -- (toWall: no guard look ahead, going up the slope is the point; BUILD r4 "faces a wall 0.0 m". r3/r4's "up: 0
    -- frames" was a comment here that swallowed the else: the walk ended the frame it began)
    if left > 0.4 and f < 460 then player.steer(R.up, { toWall = true }) else
      player.steer(nil); report(); phase = "turn"
    end
  elseif phase == "turn" and f >= 490 then
    phase = "down"; begin("down")
  elseif phase == "down" then
    local left = (Vec(R.foot.x, 0, R.foot.z) - Vec(me.x, 0, me.z)):length()
    if left > 0.4 and f < 740 then player.steer(R.up * -1, { toWall = true }) else
      player.steer(nil); report(); phase = "done"
    end
  end
  if phase == "flat" or phase == "up" or phase == "down" then
    local l, r = player.bone("foot_l"), player.bone("foot_r")
    local sl, sr, sm = l and surface(l), r and surface(r), surface(me)
    if l and r and sl and sr and sm then
      local low = math.min(l.y - sl, r.y - sr)
      st.n, st.low, st.worst = st.n + 1, st.low + low, math.max(st.worst, low)
      if low > 0.06 and me.y - sm < 0.05 then st.floating = st.floating + 1 end
      if st.lastL then st.jump = math.max(st.jump, (l - st.lastL):length(), (r - st.lastR):length()) end
      st.lastL, st.lastR = l, r
    end
  end
end)
