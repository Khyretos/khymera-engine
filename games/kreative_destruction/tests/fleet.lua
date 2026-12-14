-- G437 (fleet.lua): two vehicles in the world, both used. The pickup is driven a few metres and left; the flatbed is
-- bought at the yard, driven out of its bay and left; then the pickup is driven again. Prints where each stands after
-- each step. tests/run.sh fleet 900 (KHY_OPTION_FLEET=0: the before, the flatbed is a stand-in of boxes)
local f = 0
local S = shared.state
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local function where(id) local st = id and vehicle.state(id); return st and st.pos and tostring(st.pos) or "gone" end
local pid, tid
local failed = false
local tStart -- the flatbed's spot in its bay
hook.Add("Think", "zz_fleet", function()
  f = f + 1
  if f == 10 then
    S.vehicles = S.vehicles or {}
    S.vehicles.pickup = true
    S.yardAccess = true
    S.certificates = S.certificates or {}
    S.certificates.Flatbed = true
    S.money = math.max(S.money or 0, 100000)
    -- the yard first, its ground under everything, at level 3 (garage 2 open: garage 1 holds the pickup). BUILD on
    -- 948658599: the pickup was spawned before any ground (left at y -1.339), and Windows on 008071e25: "flatbed out:
    -- false every open bay is taken", so nothing drove out.
    S.yardLevel = math.max(S.yardLevel or 1, 3)
    if shared.yard and shared.yard.enter then shared.yard.enter(false) end
    if shared.pickup and shared.pickup.spawn then shared.pickup.spawn() end
    pid = shared.pickup and shared.pickup.id and shared.pickup.id()
    log("pickup %s at %s", tostring(pid), where(pid))
  elseif f == 30 and pid then
    -- (G308, 18d740028: the pickup moved 0.17 m and the flatbed 0.3 m at -0.04 m/s with throttle 0.8: without
    -- {drive = false} the player's (empty) input drove the vehicle every frame over the script's vehicle.drive, as in
    -- tests/pickup_load.lua and tests/minidigger.lua)
    log("into the pickup: %s", tostring(shared.pickup.getIn({ drive = false })))
  elseif f > 30 and f < 150 and pid then
    vehicle.drive(pid, { throttle = 0.5, steer = 0, brake = 0, handBrake = 0 })
  elseif f == 150 and pid then
    shared.pickup.getOut()
    log("left the pickup at %s", where(pid))
    local st = vehicle.state(pid)
    if st and st.pos and st.pos.y < -0.5 then log("FAIL fleet: the pickup is under the ground (y %.2f)", st.pos.y) end
  elseif f == 170 then
    local y = shared.yard
    local ok, why = false, "no yard"
    if y and y.bringOut then ok, why = y.bringOut("Flatbed") end
    log("flatbed out: %s %s", tostring(ok), tostring(why))
    local v = shared.fleet and shared.fleet.list and shared.fleet.list().Flatbed
    tid = v and v.id
    tStart = tid and vehicle.state(tid).pos
    log("flatbed %s at %s (stand-in %s)", tostring(tid), where(tid), tostring(v and v.standIn))
    if not tid then log("FAIL fleet: the flatbed did not come out (%s)", tostring(why)) end
  elseif f == 200 and tid then
    log("into the flatbed: %s", tostring(shared.fleet.getIn("Flatbed", { drive = false })))
  elseif f > 200 and f < 380 and tid then
    vehicle.drive(tid, { throttle = 0.8, steer = 0, brake = 0, handBrake = 0 })
    -- (G308, BUILD 1bad4bd02: it moved 0.3 m in 3 s: what holds it, every half second: where, how fast, what is ahead)
    if f % 30 == 0 then
      local st = vehicle.state(tid)
      local fw = st and st.forward or Vec(0, 0, 1)
      local hit = st and physics.raycast(st.pos + Vec(0, 1.0, 0) + fw * 3.0, fw, 6)
      log("flatbed f%d at %s speed %.2f m/s, ahead: %s", f, where(tid), st and (st.speed or 0) or -1,
        hit and ("body %s at %s"):format(tostring(hit.body), tostring(hit.pos)) or "nothing within 6 m")
    end
  elseif f == 380 and tid then
    shared.fleet.getOut()
    log("left the flatbed at %s; the pickup still at %s", where(tid), where(pid))
    local out = tStart and (vehicle.state(tid).pos - tStart):length() or 0
    log("the flatbed drove %.1f m out of its bay", out)
    if out < 5 then failed = true; log("FAIL fleet: the flatbed did not drive out of its bay (%.1f m)", out) end
  elseif f == 400 and pid then
    log("into the pickup again: %s", tostring(shared.pickup.getIn()))
  elseif f == 460 then
    log("both in the world: pickup %s, flatbed %s, riding %s", where(pid), where(tid), tostring(player.riding and player.riding()))
    if pid then shared.pickup.getOut() end
    local a, b = pid and vehicle.state(pid), tid and vehicle.state(tid)
    if a and b and a.pos and b.pos and a.pos.y > -0.5 and b.pos.y > -0.5 and not failed then log("PASS fleet: both vehicles out and on the ground") end
  end
end)
