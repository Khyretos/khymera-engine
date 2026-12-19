-- ramp_walk.lua: walking up and down the skip's ramp with nothing in your hands (Kees 16 Dec 00:22: "on the ramp there
-- is no foot IK, it's floating, the legs are flailing").
-- --frames 1500 (the last line is 'TEST ramp done'), with KHY_OPTION_KD_CLIPS=1 and =0. A camera from the ramp's side
-- that follows you (KHY_OPTION_RAMPCAM=chase: the game's).
-- The ramp is a plank walkway (B.ramp at "end", landings 1): a flight, a square landing, a 90 degree turn, a flight,
-- the deck. BUILD r8 walked a straight line from its foot at the deck: that cuts the corner and stays on the ground
-- beside it (y 0.00 all the way). Now the walk follows R.path (the foot, the landing, the foot of the flight above it,
-- the deck's side, the deck: wheelbarrow.lua builds it), the way ramp_panel.lua walks it.
-- Each frame: each foot's sole over the surface right under it (a ray down). The foot bone is the ankle, so up and down
-- are read against a flat walk first: from the foot 2.5 m away from the ramp on the ground (it stops early at a wall).
-- TEST lines per leg (flat, up, down): from/to, frames, highest you got (up must reach the deck's top), the lower foot
-- over the surface (mean, worst), frames that foot is over 6 cm up while the body is on the ground, worst foot jump.
local f, R, phase, st, leg, legAt = 0, nil, nil, nil, 1, 0
local function flat(v) return Vec(v.x, 0, v.z) end
local function surface(p)
  local hit = physics.raycast(Vec(p.x, p.y + 0.6, p.z), Vec(0, -1, 0), 2.5)
  return hit and hit.pos.y or nil
end
local function begin(name)
  st = { name = name, n = 0, low = 0, worst = 0, floating = 0, jump = 0, lastL = nil, lastR = nil, from = player.position(), high = -99, at = f,
    leanSum = 0, leanN = 0, leanWorst = -99, lastMe = nil }
  legAt = f
end
local function report()
  if not st then return end
  local me = player.position()
  print(("TEST ramp %s: from %.2f %.2f %.2f to %.2f %.2f %.2f, highest %.2f (deck top %.2f)"):format(st.name, st.from.x, st.from.y,
    st.from.z, me.x, me.y, me.z, st.high, R.top or -1))
  print(("TEST ramp %s: %d frames, lower foot over the surface mean %.3f worst %.3f m, floating %d frames, foot jump worst %.3f m (clips %s)"):format(
    st.name, st.n, st.n > 0 and st.low / st.n or 0, st.worst, st.floating, st.jump, khy.option("kd_clips") == "0" and "off" or "on"))
  -- G879 (Kees 15 Dec: "leans in too much walking up the ramp"): the body's lean while walking, pelvis to head from
  -- straight up, + forward along the way it walks; flat is the reference
  print(("TEST ramp %s: walking lean mean %.1f worst %.1f deg forward (%d frames)"):format(st.name,
    st.leanN > 0 and st.leanSum / st.leanN or 0, st.leanWorst, st.leanN))
end
-- steer at way point `way[leg]`; true once the last one is reached (or this leg ran out of time)
local function follow(way, limit)
  local to = way[leg]
  if not to then return true end
  local me = player.position()
  local d = flat(to - me)
  if d:length() < 0.35 then
    leg = leg + 1
    print(("TEST ramp %s: way point %d reached at f%d, y %.2f"):format(st.name, leg - 1, f, me.y))
    return way[leg] == nil
  end
  if f - st.at > limit then
    print(("TEST ramp %s: out of time at way point %d (%.2f m from it, y %.2f)"):format(st.name, leg, d:length(), me.y))
    return true
  end
  player.steer(d:normalized(), { toWall = true })
  return false
end
local downWay
hook.Add("Think", "zz_rampwalk", function()
  f = f + 1
  if f == 10 then shared.look.setHour(13) end
  if f == 20 then
    R = shared.cartRamp and shared.cartRamp()
    if not (R and R.foot and R.deck and R.path and #R.path >= 2) then print("TEST FAIL: no skip ramp or no R.path"); return end
    player.stow(true)
    local foot = flat(R.path[1])
    R.up1 = flat(R.path[2] - R.path[1]):normalized()
    downWay = {}
    for k = #R.path - 1, 1, -1 do downWay[#downWay + 1] = R.path[k] end
    player.teleport(foot, R.up1 * -1)
    print(("TEST ramp at foot %.2f %.2f, deck %.2f %.2f %.2f, top %.2f, %d way points, first flight %.2f %.2f"):format(foot.x, foot.z,
      R.deck.x, R.deck.y, R.deck.z, R.top or -1, #R.path, R.up1.x, R.up1.z))
    for i, p in ipairs(R.path) do print(("TEST way point %d: %.2f %.2f %.2f"):format(i, p.x, p.y, p.z)) end
  end
  if not (R and R.path and R.up1) then return end
  local me = player.position()
  if khy.option("rampcam") ~= "chase" and f > 20 then
    local mid = (R.path[1] + R.deck) * 0.5
    camera.hold(flat(mid) - R.out * 7 + Vec(0, 2.6, 0), me + Vec(0, 0.6, 0), { blend = 0 })
  end
  if f == 40 then phase = "flat"; begin("flat") end
  if phase == "flat" then
    -- away from the ramp on the ground, then back to its foot
    if (flat(me) - flat(R.path[1])):length() < 2.5 and f - st.at < 150 then player.steer(R.up1 * -1, { toWall = true }) else
      player.steer(nil); report(); phase = "back"; leg = 1; st.at = f
    end
  elseif phase == "back" then
    if follow({ R.path[1] }, 200) then player.steer(nil); phase = "up"; leg = 2; begin("up") end
  elseif phase == "up" then
    if follow(R.path, 650) then player.steer(nil); report(); phase = "turn"; legAt = f end
  elseif phase == "turn" and f - legAt >= 30 then
    leg = 1; phase = "down"; begin("down")
  elseif phase == "down" then
    if follow(downWay, 650) then player.steer(nil); report(); phase = "done"; print("TEST ramp done") end
  end
  if phase == "flat" or phase == "up" or phase == "down" then
    st.high = math.max(st.high, me.y)
    local step = st.lastMe and Vec(me.x - st.lastMe.x, 0, me.z - st.lastMe.z) or nil
    local hips, head = player.bone("pelvis"), player.bone("head")
    if step and step:length() > 0.005 and hips and head then -- walking (over 0.3 m/s at 60 fps)
      local up, ahead = head - hips, step * (1 / step:length())
      local lean = math.deg(math.atan(up:dot(ahead), math.max(1e-4, up.y)))
      st.leanSum, st.leanN, st.leanWorst = st.leanSum + lean, st.leanN + 1, math.max(st.leanWorst, lean)
    end
    st.lastMe = me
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
