-- miniloader.lua (test, G444): buys the mini loader and the container truck at the yard, puts six broken boards and
-- bricks on the ground ahead of the loader, drives it into them with the bucket low (scoop), raises the arms, puts the
-- container truck crosswise ahead of the bucket and holds fire at the top (dump), then backs off. All at the yard: the
-- loader drives out of its bay (garage 1) onto the yard's own ground (yard.enter builds it), the truck waits in bay 2.
-- TEST lines: the purchase, the bucket every 30 frames (arm 0..1, curl, kg), what was scooped, what was tipped and the kg
-- that ended up inside the container (carry.inside over its box), whether you ride it (the driver). Filmed from side
-- cameras on the loader's left (camera.hold): one on the scoop, one on the dump.
-- tests/run.sh miniloader 1500
local f = 0
local S = shared.state
local B = shared.balance
local L = B.miniLoader or {}
local KIND = L.kind or "Mini loader"
local TRUCK = (B.containerTruck or {}).kind or "Container truck"
local T = B.certificates.vehicles[TRUCK] or {}
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local lid, tid, phase, t0, home = nil, nil, "setup", 0, nil
local function fwdOf(st) local r = math.rad(st.yaw or 0) return Vec(math.sin(r), 0, math.cos(r)) end
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  return s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
end
local function inContainer()
  local st = tid and vehicle.state(tid)
  if not st then return 0, 0 end
  local fw = fwdOf(st)
  local a = st.pos + fw * (T.rear or -3.9)
  local b = st.pos + fw * ((T.rear or -3.9) + (T.bed or 4.2))
  local lo = Vec(math.min(a.x, b.x) - 1.3, st.pos.y + (T.bedFloor or 1.15) - 0.2, math.min(a.z, b.z) - 1.3)
  local hi = Vec(math.max(a.x, b.x) + 1.3, st.pos.y + (T.bedFloor or 1.15) + 2.5, math.max(a.z, b.z) + 1.3)
  local n, kg = 0, 0
  for _, p in ipairs(carry.inside(lo, hi) or {}) do n, kg = n + 1, kg + p.mass end
  return n, kg
end
-- the proof's side cameras (BUILD 0640e51d8: from behind the loader the bucket and the cab's driver did not show).
-- Scoop: ahead and to the left of the loader (the driver's side, model +x), 5 m off its line and 6 m past the middle
-- of its 8 m creep, 2.5 m up, looking back at the bucket and the cab (BUILD b97e6b78c: 7 m straight off its left the
-- eye sat inside the yard's garages and the truck in bay 2, the frames black; ahead is the open tarmac it drives onto).
-- Dump: 6 m off its left and 2 m back, 4.5 m up, looking at the bucket's lip over the container (down into it).
-- Each eye goes through camera.clear from where it looks: anything solid in between pulls it in, never inside a model.
-- When it keeps under half the way, the look point itself is inside something (the dump's is over the container, inside
-- the truck's box: BUILD cdf42c8e9 kept 0.1 m of 7, the frames dark inside the truck) and the wanted eye is used as is
-- (that spot filmed the dump with the driver in view on b97e6b78c).
local function sideCamera(st, ahead, eyeUp, eyeSide, eyeBack, lookUp)
  if not (camera and camera.hold and st and st.pos) then return end
  local fw = fwdOf(st)
  local side = Vec(fw.z, 0, -fw.x)
  local at = st.pos + fw * ahead
  local look = at + Vec(0, lookUp, 0)
  local want = at + side * eyeSide - fw * eyeBack + Vec(0, eyeUp, 0)
  local eye = camera.clear and camera.clear(look, want, { radius = 0.4 }) or want
  if (eye - look):length() < 0.5 * (want - look):length() then eye = want end
  camera.hold(eye, look, { blend = 0.6 })
  log("side camera at %s on %s (%.1f m of the %.1f m wanted)", tostring(eye), tostring(at), (eye - look):length(), (want - look):length())
end
hook.Add("LoaderScooped", "zz_miniloader", function(n, kg) log("scooped: %d pieces, %.0f kg in the bucket", n, kg) end)
hook.Add("LoaderTipped", "zz_miniloader", function(kg) log("tipped: %.0f kg out of the bucket", kg) end)
hook.Add("Think", "zz_miniloader", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    S.vehicles = S.vehicles or {}
    S.vehicles.pickup = true
    S.yardAccess = true
    S.yardLevel = math.max(S.yardLevel or 1, 6) -- three bays open (garages 1-3): the pickup, the loader, the truck
    S.certificates = S.certificates or {}
    S.certificates[KIND], S.certificates[TRUCK] = true, true
    S.money = math.max(S.money or 0, 100000)
    log("at the yard: %s", tostring(shared.yard.enter()))
    if shared.hauls and shared.hauls.left then S.hauls = (S.hauls or 0) + shared.hauls.left(TRUCK) end
  elseif f == 20 then
    local ok, why = shared.yard.bringOut(KIND)
    log("buy the %s: %s %s (price %s)", KIND, tostring(ok), tostring(why), tostring(shared.yard.priceOf and shared.yard.priceOf(KIND)))
    ok, why = shared.yard.bringOut(TRUCK)
    log("buy the %s: %s %s", TRUCK, tostring(ok), tostring(why))
    local l, t = shared.fleet.list()[KIND], shared.fleet.list()[TRUCK]
    lid, tid = l and l.id, t and t.id
    if not (lid and tid) then log("no loader (%s) or truck (%s)", tostring(lid), tostring(tid)); phase = "done" return end
    local st = vehicle.state(lid)
    home = st.pos
    log("loader at %s yaw %.0f (stand-in %s), model %s", tostring(st.pos), st.yaw or 0, tostring(l.standIn), tostring(B.certificates.vehicles[KIND].model))
  elseif f == 40 and phase == "setup" and lid then -- the rubble: 3 boards, 3 bricks on the ground 5 m ahead
    local st = vehicle.state(lid)
    local fw = fwdOf(st)
    local side = Vec(fw.z, 0, -fw.x)
    local at = st.pos + fw * 5.5
    for i = -1, 1 do
      piece(Vec(at.x + side.x * i * 0.4, st.pos.y + 0.1, at.z + side.z * i * 0.4), Vec(0.18, 0.04, 0.6), "wood")
      piece(Vec(at.x + side.x * i * 0.4 + fw.x * 0.3, st.pos.y + 0.2, at.z + side.z * i * 0.4 + fw.z * 0.3), Vec(0.22, 0.07, 0.11), "brick")
    end
    -- (drive = false: the test drives it; with your keys in charge the throttle below did nothing, BUILD 13 Dec: 0.3 m)
    log("getIn: %s", tostring(shared.fleet.getIn(KIND, { drive = false })))
    -- the driver: player.ride seats a copy of your body on the loader's seat (VehicleRider); riding() says it took
    log("riding the loader: %s (riding %s, loader %s)", tostring(player.riding and player.riding() == lid),
        tostring(player.riding and player.riding()), tostring(lid))
    sideCamera(st, 4, 2.5, 5, -6, 0.6)
    shared.miniLoader.hold { down = true }
    phase, t0 = "scoop", f
  elseif phase == "scoop" then -- creep ahead through the pile, the bucket on the ground
    local st = vehicle.state(lid)
    if not (st and st.pos and home) then log("the loader is gone at f%d", f); phase = "done" return end
    local kmh = (st.speed or 0) * 3.6
    vehicle.drive(lid, { throttle = kmh < 5 and 0.6 or 0, brake = 0, steer = 0 })
    if (st.pos - home):length() > 8 or f - t0 > 400 then
      vehicle.drive(lid, { throttle = 0, brake = 0, steer = 0, handBrake = 1 }) -- (brake = 1 at a stop reversed it 17 m)
      phase, t0 = "raise", f
      shared.miniLoader.hold { up = true }
      log("scoop done after %.1f m: bucket %.0f kg", (st.pos - home):length(), shared.miniLoader.state().kg)
    end
  elseif phase == "raise" then
    local b = shared.miniLoader.state()
    if not b then log("no bucket at f%d", f); phase = "done" return end
    if b.h >= 0.95 then -- the truck crosswise ahead of the bucket, then hold up to dump
      shared.miniLoader.hold {} -- arms stay up (no down), the curl back to hold while it is placed
      local st = vehicle.state(lid)
      local fw = fwdOf(st)
      -- its near side 0.5 m short of the bucket's lip: what tips out falls inside the container
      local mid = st.pos + fw * ((b.ahead or L.ahead or 1.7) + 1.0)
      local side = Vec(fw.z, 0, -fw.x)
      local truckAt = mid - side * ((T.rear or -3.9) + (T.bed or 4.2) * 0.5)
      vehicle.reset(tid, Vec(truckAt.x, st.pos.y + 0.6, truckAt.z), math.deg(math.atan(side.x, side.z)))
      sideCamera(st, (b.ahead or L.ahead or 1.7) + 0.5, 4.5, 6, 2, 1.6)
      phase, t0 = "place", f
    end
  elseif phase == "place" and f - t0 > 90 then
    log("before the dump: container holds %d pieces, %.0f kg", inContainer())
    shared.miniLoader.hold { up = true }
    phase, t0 = "dump", f
  elseif phase == "dump" and f - t0 > 150 then
    shared.miniLoader.hold { down = true }
    phase, t0 = "after", f
  elseif phase == "after" and f - t0 > 120 then
    local n, kg = inContainer()
    log("after the dump: container holds %d pieces, %.0f kg; bucket %.0f kg", n, kg, shared.miniLoader.state().kg)
    shared.miniLoader.hold {}
    if camera and camera.release then camera.release() end
    phase = "done" -- (you stay in the loader: getting out by its door put you on the truck's roof, BUILD 13 Dec)
  end
  if phase ~= "done" and phase ~= "setup" and f % 30 == 0 then
    local b = shared.miniLoader.state()
    local st = lid and vehicle.state(lid)
    if b then log("f%d %s: arm %.2f, curl %.0f, %.0f kg, ground y %.2f, bucket floor y %.2f; loader %.1f m out, %.1f km/h", f, phase,
                  b.h, b.curl, b.kg, b.groundY or -99, b.floor and physics.position(b.floor).y or -99,
                  (st and home) and (st.pos - home):length() or -1, st and (st.speed or 0) * 3.6 or 0) end
  end
end)
