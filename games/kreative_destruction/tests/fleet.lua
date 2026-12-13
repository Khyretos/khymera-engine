-- G437 (fleet.lua): two vehicles in the world, both used. The pickup is driven a few metres and left; the flatbed is
-- bought at the yard, driven out of its bay and left; then the pickup is driven again. Prints where each stands after
-- each step. tests/run.sh fleet 900 (KHY_OPTION_FLEET=0: the before, the flatbed is a stand-in of boxes)
local f = 0
local S = shared.state
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local function where(id) local st = id and vehicle.state(id); return st and st.pos and tostring(st.pos) or "gone" end
local pid, tid
hook.Add("Think", "zz_fleet", function()
  f = f + 1
  if f == 10 then
    S.vehicles = S.vehicles or {}
    S.vehicles.pickup = true
    S.yardAccess = true
    S.certificates = S.certificates or {}
    S.certificates.Flatbed = true
    S.money = math.max(S.money or 0, 100000)
    if shared.pickup and shared.pickup.spawn then shared.pickup.spawn() end
    pid = shared.pickup and shared.pickup.id and shared.pickup.id()
    log("pickup %s at %s", tostring(pid), where(pid))
  elseif f == 30 and pid then
    log("into the pickup: %s", tostring(shared.pickup.getIn()))
  elseif f > 30 and f < 150 and pid then
    vehicle.drive(pid, { throttle = 0.5, steer = 0, brake = 0, handBrake = 0 })
  elseif f == 150 and pid then
    shared.pickup.getOut()
    log("left the pickup at %s", where(pid))
  elseif f == 170 then
    local y = shared.yard
    if y and y.enter then y.enter(false) end
    local ok, why = false, "no yard"
    if y and y.bringOut then ok, why = y.bringOut("Flatbed") end
    log("flatbed out: %s %s", tostring(ok), tostring(why))
    local v = shared.fleet and shared.fleet.list and shared.fleet.list().Flatbed
    tid = v and v.id
    log("flatbed %s at %s (stand-in %s)", tostring(tid), where(tid), tostring(v and v.standIn))
  elseif f == 200 and tid then
    log("into the flatbed: %s", tostring(shared.fleet.getIn("Flatbed")))
  elseif f > 200 and f < 380 and tid then
    vehicle.drive(tid, { throttle = 0.5, steer = 0, brake = 0, handBrake = 0 })
  elseif f == 380 and tid then
    shared.fleet.getOut()
    log("left the flatbed at %s; the pickup still at %s", where(tid), where(pid))
  elseif f == 400 and pid then
    log("into the pickup again: %s", tostring(shared.pickup.getIn()))
  elseif f == 460 then
    log("both in the world: pickup %s, flatbed %s, riding %s", where(pid), where(tid), tostring(player.riding and player.riding()))
    if pid then shared.pickup.getOut() end
  end
end)
