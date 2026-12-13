-- excavator.lua (test, G445 rest): the level 3 excavator on a town 1 house, every tool in turn. At the yard first
-- (shared.yard.enter, as every vehicle test), town 1 built; the excavator comes out on row_north in front of town 1's
-- first lot (on the street, facing the house), you get in, it drives across the front garden until its tool reaches
-- the house's front, then works each tool for `SECONDS` s: bucket, ripper, breaker, auger, rock drill (B.excavator.order).
-- A side camera on its left films the arm's end and the wall; a "FILM <tool> from frame N" line marks each tool's part
-- (the proof film is cut per tool from those).
-- TEST lines: the excavator (tracks or the stand-in), its drive in, each tool's strikes, misses, bonds broken, a bore's
-- depth and the house's destroyed % (1 - breakable.standing / total) before and after each tool. FAIL lines say what
-- did not happen. Before: KHY_OPTION_MINI_DIGGER=0 (the excavator drives, its tools do nothing).
-- tests/run.sh excavator 4400
local f = 0
local S = shared.state
local B = shared.balance
local D = B.excavator or {}
local KIND = D.kind or "Excavator"
local TOOLS = D.order or { "bucket", "ripper", "breaker", "auger", "drill" }
local SECONDS = 6
local X = function() return shared.excavator end
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local phase, t0, vid, house, houseName = "setup", 0, nil, nil, nil
local before, done, k = {}, {}, 0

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
local function pct(v) return v and ("%.1f%%"):format(v) or "? (asleep or not built)" end
local function sideCamera(st)
  if not (camera and camera.hold and st and st.pos) then return end
  local fw, side = st.forward or Vec(0, 0, 1), st.right or Vec(1, 0, 0)
  local look = st.pos + fw * 6.5 + Vec(0, 1.8, 0)
  local want = st.pos - side * 14 + fw * 3.5 + Vec(0, 5.0, 0)
  local eye = camera.clear and camera.clear(look, want, { radius = 0.4 }) or want
  if (eye - look):length() < 0.5 * (want - look):length() then eye = want end
  camera.hold(eye, look, { blend = 0.6 })
  log("side camera at %s looking at %s", tostring(eye), tostring(look))
end
hook.Add("DiggerHit", "zz_excavator", function(tool, pos, broken)
  if pos and broken > 0 then log("%s hit at %s: %d bonds", tool, tostring(pos), broken) end
end)
hook.Add("Think", "zz_excavator", function()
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
    if not lot then log("FAIL excavator: no town 1 first lot") phase = "done" return end
    houseName, house = ("town1_%s_%d"):format(lot.building, i), centre
    local yaw = math.deg(math.atan(centre.x - at.x, centre.z - at.z))
    local ok, why = shared.fleet.spawn(KIND, at, yaw)
    local v = shared.fleet.list()[KIND]
    vid = v and v.id
    log("excavator out on %s at %s yaw %.0f: %s %s (stand-in %s, model %s)", lot.street, tostring(at), yaw, tostring(ok), tostring(why),
        tostring(v and v.standIn), tostring((B.certificates.vehicles[KIND] or {}).model))
    if not vid then log("FAIL excavator: no excavator") phase = "done" return end
    log("house %s at %s", houseName, tostring(centre))
  elseif f == 50 and vid then
    log("getIn: %s", tostring(shared.fleet.getIn(KIND, { drive = false })))
    log("riding the excavator: %s", tostring(player.riding and player.riding() == vid))
    sideCamera(vehicle.state(vid))
    phase, t0 = "approach", f
  elseif phase == "approach" then
    local st = vehicle.state(vid)
    if not (st and st.pos) then log("FAIL excavator: the digger is gone at f%d", f) phase = "done" return end
    local hit = X().reaches()
    local kmh = (st.speed or 0) * 3.6
    if hit then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      log("at the house after %d frames: the tool reaches %s, %.1f m from the house's middle; destroyed %s", f - t0,
          tostring(hit.pos), (st.pos - house):length(), pct(destroyed()))
      sideCamera(st)
      phase = "next"
    elseif f - t0 > 900 then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      log("FAIL excavator: the tool never reached the house (digger at %s, %.1f m from its middle)", tostring(st.pos), (st.pos - house):length())
      phase = "done"
    else
      vehicle.drive(vid, { throttle = kmh < 4 and 0.4 or 0, brake = 0, steer = 0, handBrake = 0 })
      if (f - t0) % 60 == 0 then log("driving in: %s, %.1f km/h, %.1f m from the house's middle", tostring(st.pos), kmh, (st.pos - house):length()) end
    end
  elseif phase == "next" then
    k = k + 1
    local tool = TOOLS[k]
    if not tool then
      X().hold(nil)
      local parts = {}
      for _, t in ipairs(TOOLS) do parts[#parts + 1] = ("%s %d bonds %s"):format(t, done[t] and done[t].broken or 0, done[t] and done[t].delta or "-") end
      log("excavator on the house: %s; destroyed %s -> %s", table.concat(parts, ", "), pct(before.first), pct(destroyed()))
      phase = "done"
      return
    end
    before[tool] = destroyed()
    before.first = before.first or before[tool]
    local ok, why = X().use(tool)
    if not ok then log("FAIL excavator: no %s (%s)", tool, tostring(why)) end
    phase, t0 = "align", f
  elseif phase == "align" then
    -- each tool looks its own way (reach, down): creep in until this one touches the house, 5 s at most
    local tool = TOOLS[k]
    local st = vehicle.state(vid)
    local kmh = st and (st.speed or 0) * 3.6 or 0
    if X().reaches() or f - t0 > 300 then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      if f - t0 > 300 then log("FAIL excavator: the %s does not reach the house from %s", tool, tostring(st and st.pos)) end
      before[tool] = destroyed()
      log("FILM %s from frame %d", tool, f)
      X().hold(true)
      phase, t0 = "work", f
    else
      vehicle.drive(vid, { throttle = kmh < 2 and 0.3 or 0, brake = 0, steer = 0, handBrake = 0 })
    end
  elseif phase == "work" then
    local tool = TOOLS[k]
    local s = X().state()
    if (f - t0) % 120 == 0 then log("%s: %d strikes, %d misses, %d bonds, depth %.2f m, destroyed %s", tool, s.strikes, s.misses, s.broken, s.depth or 0, pct(destroyed())) end
    if f - t0 >= SECONDS * 60 then
      local now = destroyed()
      log("%s done: %d strikes, %d misses, %d bonds broken, depth %.2f m; destroyed %s -> %s", tool, s.strikes, s.misses, s.broken, s.depth or 0, pct(before[tool]), pct(now))
      if s.strikes == 0 then log("FAIL excavator: the %s never hit the house", tool) end
      done[tool] = { broken = s.broken, delta = (before[tool] and now) and ("+%.1f%%"):format(now - before[tool]) or "?" }
      X().hold(false)
      phase = "next"
    end
  end
end)
