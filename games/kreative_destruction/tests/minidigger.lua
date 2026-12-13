-- minidigger.lua (test, G445): the mini digger on a town 1 house. At the yard first (shared.yard.enter, as every
-- vehicle test), town 1 built; the digger comes out on row_north in front of town 1's first lot (on the street, facing
-- the house), you get in, it drives across the front garden until its tool reaches the house's front, then works:
-- the bucket for 8 s, the breaker for 6 s. A side camera on its left films the arm's end and the wall.
-- TEST lines: the digger (tracks or the stand-in), its drive in, each tool's strikes, misses, bonds broken and the
-- house's destroyed % (1 - breakable.standing / total) before and after each tool. FAIL lines say what did not happen.
-- Before: KHY_OPTION_MINI_DIGGER=0 (the digger drives, its tools do nothing).
-- tests/run.sh minidigger 2400
local f = 0
local S = shared.state
local B = shared.balance
local D = B.miniDigger or {}
local KIND = D.kind or "Mini digger"
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local phase, t0, vid, house, houseName = "setup", 0, nil, nil, nil
local before = {}

-- town 1's first lot, its house (structure) and where the digger comes out: on the lot's street, level with the lot,
-- 1.5 m from the street's middle toward the lot, facing it
local function firstLot()
  local L = shared.town1 and shared.town1.layout
  if not (L and L.lots and L.streets and L.origin) then return nil end
  local O = Vec(L.origin[1], L.origin[2], L.origin[3])
  for i, lot in ipairs(L.lots) do
    if lot.first then
      for _, s in ipairs(L.streets) do
        if s.id == lot.street then
          local a, b = s.points[1], s.points[#s.points]
          local dx, dz = b[1] - a[1], b[2] - a[2]
          local len = math.sqrt(dx * dx + dz * dz)
          local ux, uz = dx / len, dz / len
          local t = (lot.pos[1] - a[1]) * ux + (lot.pos[2] - a[2]) * uz
          local sx, sz = a[1] + ux * t, a[2] + uz * t
          local tx, tz = lot.pos[1] - sx, lot.pos[2] - sz
          local tl = math.sqrt(tx * tx + tz * tz)
          local at = O + Vec(sx + tx / tl * 1.5, 0, sz + tz / tl * 1.5)
          return i, lot, at, O + Vec(lot.pos[1], 0, lot.pos[2])
        end
      end
    end
  end
end
local function destroyed()
  local st = houseName and shared.structures and shared.structures[houseName]
  if not (st and st.id) then return nil end
  local left, all = breakable.standing(st.id)
  return all and all > 0 and (1 - left / all) * 100 or nil
end
-- Is p on the house (one of its parts' boxes, 0.3 m round it)? The tool's ray reached the lawn first: the digger stopped on
-- the street and dug the front garden, 0 bonds in 39 strikes (BUILD batch 5 on 92cc6a0dd).
local function onHouse(p)
  local st = houseName and shared.structures and shared.structures[houseName]
  if not (p and st and st.parts and st.origin) then return false end
  local q = p - st.origin
  for _, pt in ipairs(st.parts) do
    local h = pt.size * 0.5 + Vec(0.3, 0.3, 0.3)
    if math.abs(q.x - pt.pos.x) <= h.x and math.abs(q.y - pt.pos.y) <= h.y and math.abs(q.z - pt.pos.z) <= h.z then return true end
  end
  return false
end
-- (2 decimals: the house is a whole row of homes, one structure; what a digger knocks down in 14 s is well under 0.1% of
-- it, so BUILD's 2059f887c run read 0.0% after 1629 bonds. The pieces count says what came apart.)
local function pct(v) return v and ("%.2f%%"):format(v) or "? (asleep or not built)" end
local function pieces()
  local st = houseName and shared.structures and shared.structures[houseName]
  return st and st.id and breakable.pieces(st.id) or -1
end
local function sideCamera(st)
  if not (camera and camera.hold and st and st.pos) then return end
  local fw, side = st.forward or Vec(0, 0, 1), st.right or Vec(1, 0, 0)
  local look = st.pos + fw * 3.2 + Vec(0, 1.2, 0)
  local want = st.pos - side * 7 + fw * 1.0 + Vec(0, 3.0, 0)
  local eye = camera.clear and camera.clear(look, want, { radius = 0.4 }) or want
  if (eye - look):length() < 0.5 * (want - look):length() then eye = want end
  camera.hold(eye, look, { blend = 0.6 })
  log("side camera at %s looking at %s", tostring(eye), tostring(look))
end
hook.Add("DiggerHit", "zz_minidigger", function(tool, pos, broken)
  if pos and broken > 0 then log("%s hit at %s: %d bonds", tool, tostring(pos), broken) end
end)
hook.Add("Think", "zz_minidigger", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    S.vehicles = S.vehicles or {}
    S.yardAccess = true
    S.certificates = S.certificates or {}
    S.certificates[KIND] = true
    log("at the yard: %s", tostring(shared.yard and shared.yard.enter and shared.yard.enter()))
    local ids = shared.town1 and shared.town1.build and shared.town1.build()
    log("town 1 built: %d houses", ids and #ids or -1)
  elseif f == 30 then
    local i, lot, at, centre = firstLot()
    if not lot then log("FAIL minidigger: no town 1 first lot") phase = "done" return end
    houseName, house = ("town1_%s_%d"):format(lot.building, i), centre
    local yaw = math.deg(math.atan(centre.x - at.x, centre.z - at.z))
    local ok, why = shared.fleet.spawn(KIND, at, yaw)
    local v = shared.fleet.list()[KIND]
    vid = v and v.id
    log("digger out on %s at %s yaw %.0f: %s %s (stand-in %s, model %s)", lot.street, tostring(at), yaw, tostring(ok), tostring(why),
        tostring(v and v.standIn), tostring((B.certificates.vehicles[KIND] or {}).model))
    if not vid then log("FAIL minidigger: no digger") phase = "done" return end
    log("house %s at %s", houseName, tostring(centre))
  elseif f == 50 and vid then
    log("getIn: %s", tostring(shared.fleet.getIn(KIND, { drive = false })))
    log("riding the digger: %s", tostring(player.riding and player.riding() == vid))
    sideCamera(vehicle.state(vid))
    phase, t0 = "approach", f
  elseif phase == "approach" then
    local st = vehicle.state(vid)
    if not (st and st.pos) then log("FAIL minidigger: the digger is gone at f%d", f) phase = "done" return end
    local hit = shared.miniDigger.reaches()
    if hit and not onHouse(hit.pos) then hit = nil end -- the lawn, a fence, a bush: drive on
    local kmh = (st.speed or 0) * 3.6
    if hit then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      before.bucket = destroyed()
      before.pieces = pieces()
      log("at the house after %d frames: the tool reaches %s, %.1f m from the house's middle; destroyed %s", f - t0,
          tostring(hit.pos), (st.pos - house):length(), pct(before.bucket))
      sideCamera(st)
      shared.miniDigger.use("bucket")
      shared.miniDigger.hold(true)
      phase, t0 = "bucket", f
    elseif f - t0 > 900 then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      log("FAIL minidigger: the tool never reached the house (digger at %s, %.1f m from its middle)", tostring(st.pos), (st.pos - house):length())
      phase = "done"
    else
      vehicle.drive(vid, { throttle = kmh < 4 and 0.4 or 0, brake = 0, steer = 0, handBrake = 0 })
      if (f - t0) % 60 == 0 then log("driving in: %s, %.1f km/h, %.1f m from the house's middle", tostring(st.pos), kmh, (st.pos - house):length()) end
    end
  elseif phase == "bucket" or phase == "breaker" then
    local s = shared.miniDigger.state()
    if (f - t0) % 120 == 0 then log("%s: %d strikes, %d misses, %d bonds, destroyed %s", phase, s.strikes, s.misses, s.broken, pct(destroyed())) end
    if f - t0 >= (phase == "bucket" and 480 or 360) then
      local now = destroyed()
      log("%s done: %d strikes, %d misses, %d bonds broken; destroyed %s -> %s", phase, s.strikes, s.misses, s.broken, pct(before[phase]), pct(now))
      if s.strikes == 0 then log("FAIL minidigger: the %s never hit the house", phase) end
      if phase == "bucket" then
        before.breaker = now
        before.bonds = s.broken
        shared.miniDigger.use("breaker")
        phase, t0 = "breaker", f
      else
        shared.miniDigger.hold(nil)
        log("digger on the house: the bucket broke %d bonds, the breaker %d; destroyed %s -> %s; pieces %d -> %d", before.bonds or 0,
            s.broken, pct(before.bucket), pct(now), before.pieces or -1, pieces())
        if khy.option("mini_digger") ~= "0" and pieces() <= (before.pieces or 0) then log("FAIL minidigger: nothing came off the house") end
        if khy.option("mini_digger") ~= "0" and (before.bonds or 0) + s.broken == 0 then log("FAIL minidigger: the tools broke no bond of the house") end
        phase = "done"
      end
    end
  end
end)
