-- heavy.lua (test, G447 slice): the level 3 wheel loader or bulldozer, driven, working a rubble pile on the yard.
--   KHY_OPTION_HEAVY=loader (the default): the wheel loader lowers its bucket, drives 9 m through the pile, raises it
--                                           and tips it out at the top (TEST lines: kg scooped, kg tipped)
--   KHY_OPTION_HEAVY=dozer: the bulldozer drives 12 m through the pile with its blade down (TEST lines: how far the
--                           pile moved along its way, and how many pieces it shoved more than 1 m)
-- At the yard first (shared.yard.enter, as every vehicle test): the machine comes out on the yard's ground facing west,
-- the pile (20 boards and bricks) 6 m ahead of its front. A side camera films the bucket or the blade.
-- FAIL lines say what did not happen. Before: B.loaders without the machine (the machine drives, no bucket or blade).
-- tests/run.sh heavy 1500
local f = 0
local S = shared.state
local B = shared.balance
local which = khy.option("heavy") == "dozer" and "dozer" or "loader"
local L = which == "dozer" and B.bulldozer or B.wheelLoader
local KIND = L.kind
local AT, YAW = Vec(330, 0, 108), 270 -- on the yard's ground (world x 234..354, z 83..133), facing west
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local vid, phase, t0, home, pile = nil, "setup", 0, nil, nil
local function fwdOf(st) local r = math.rad(st.yaw or 0) return Vec(math.sin(r), 0, math.cos(r)) end
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local function api() return shared.loaders and shared.loaders[KIND] end
-- the pile's pieces now: how many, their mean distance along `fw` from `from`, and how many are past `past` m
local function pileAlong(from, fw, past)
  local lo, hi = from - Vec(30, 2, 30), from + Vec(30, 4, 30)
  local n, sum, far = 0, 0, 0
  for _, p in ipairs(carry and carry.inside and carry.inside(lo, hi) or {}) do
    local d = (p.pos - from):dot(fw)
    n, sum = n + 1, sum + d
    if past and d > past then far = far + 1 end
  end
  return n, n > 0 and sum / n or 0, far
end
local function sideCamera(st, ahead)
  if not (camera and camera.hold and st and st.pos) then return end
  local fw = fwdOf(st)
  local side = Vec(fw.z, 0, -fw.x)
  local look = st.pos + fw * ahead + Vec(0, 1.0, 0)
  local want = look + side * 11 - fw * 2 + Vec(0, 4.5, 0)
  local eye = camera.clear and camera.clear(look, want, { radius = 0.4 }) or want
  if (eye - look):length() < 0.5 * (want - look):length() then eye = want end
  camera.hold(eye, look, { blend = 0.6 })
  log("side camera at %s on %s", tostring(eye), tostring(look))
end
hook.Add("LoaderScooped", "zz_heavy", function(n, kg, kind) if kind == KIND then log("scooped: %d pieces, %.0f kg in the bucket", n, kg) end end)
hook.Add("LoaderTipped", "zz_heavy", function(kg, kind) if kind == KIND then log("tipped: %.0f kg out of the bucket", kg) end end)
hook.Add("Think", "zz_heavy", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    S.yardAccess = true
    S.certificates = S.certificates or {}
    S.certificates[KIND] = true
    log("at the yard: %s", tostring(shared.yard and shared.yard.enter and shared.yard.enter()))
  elseif f == 30 then
    local ok, why = shared.fleet.spawn(KIND, AT, YAW)
    local v = shared.fleet.list()[KIND]
    vid = v and v.id
    log("%s out at %s yaw %d: %s %s (stand-in %s, model %s)", KIND, tostring(AT), YAW, tostring(ok), tostring(why),
        tostring(v and v.standIn), tostring((B.certificates.vehicles[KIND] or {}).model))
    if not vid then log("FAIL heavy: no %s", KIND) phase = "done" return end
  elseif f == 60 and vid then
    local st = vehicle.state(vid)
    local fw = fwdOf(st)
    local side = Vec(fw.z, 0, -fw.x)
    local b = api() and api().state()
    local front = (b and b.ahead or L.ahead or 3) + 6
    pile = st.pos + fw * front
    for i = -2, 2 do
      for j = 0, 1 do
        local at = pile + side * (i * 0.5) + fw * (j * 0.6)
        piece(Vec(at.x, st.pos.y + 0.1, at.z), Vec(0.18, 0.05, 0.9), "wood")
        piece(Vec(at.x + fw.x * 0.3, st.pos.y + 0.3, at.z + fw.z * 0.3), Vec(0.22, 0.07, 0.11), "brick")
      end
    end
    home = st.pos
    local n, mean = pileAlong(home, fw)
    pile = { n = n, mean = mean, fw = fw }
    log("the pile: %d pieces, %.1f m ahead of the %s's middle (its %s %.1f m ahead)", n, mean, KIND,
        which == "dozer" and "blade" or "bucket", b and b.ahead or -1)
    log("getIn: %s", tostring(shared.fleet.getIn(KIND, { drive = false })))
    sideCamera(st, front * 0.6)
    if not api() then log("FAIL heavy: the %s has no bucket or blade (miniloader.lua)", KIND) phase = "done" return end
    api().hold { down = true }
    phase, t0 = "push", f
  elseif phase == "push" then
    local st = vehicle.state(vid)
    if not (st and st.pos) then log("FAIL heavy: the %s is gone at f%d", KIND, f) phase = "done" return end
    local kmh = (st.speed or 0) * 3.6
    vehicle.drive(vid, { throttle = kmh < 5 and 0.6 or 0, brake = 0, steer = 0 })
    local went = (st.pos - home):length()
    if (f - t0) % 60 == 0 then log("driving: %.1f m, %.1f km/h", went, kmh) end
    if went > (which == "dozer" and 12 or 9) or f - t0 > 600 then
      vehicle.drive(vid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 })
      log("drove %.1f m in %d frames", went, f - t0)
      if which == "dozer" then
        local n, mean, far = pileAlong(home, pile.fw, pile.mean + 1.0)
        log("the pile after the blade: %d pieces, %.1f m ahead (was %.1f): moved %.1f m on, %d pieces shoved over 1 m", n, mean,
            pile.mean, mean - pile.mean, far)
        if mean - pile.mean < 1.0 then log("FAIL heavy: the blade did not shove the pile (%.1f m)", mean - pile.mean) end
        api().hold {}
        phase = "done"
      else
        local b = api().state()
        log("scoop done: bucket %.0f kg", b.kg)
        if b.kg <= 0 then log("FAIL heavy: nothing in the wheel loader's bucket") end
        api().hold { up = true }
        phase, t0 = "raise", f
      end
    end
  elseif phase == "raise" then
    local b = api().state()
    if b.h >= 0.99 and f - t0 > 60 then
      if f - t0 > 400 or b.kg <= 0.5 then
        log("after the top: bucket %.0f kg (tipped at the top)", b.kg)
        api().hold {}
        phase = "done"
      end
    end
    if (f - t0) % 30 == 0 then log("raise: arms %.2f, curl %.0f, %.0f kg", b.h, b.curl, b.kg) end
  end
end)
