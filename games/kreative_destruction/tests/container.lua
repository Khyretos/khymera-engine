-- G436 (container.lua): the container truck. Locked before B.containerTruck.hauls hauls (the computer's card dark, no
-- price, bringOut refused), open after the last one; bought, it is put behind the wheelbarrow, its ramp laid; three
-- boards in the barrow, pushed up the ramp into the container and tipped there; then unloaded behind it with its kg.
-- All of it at the yard (its own ground, open tarmac south of the garages; a second barrow is put there for the test):
-- never in town, where the truck would land in the meteor house and the hut's boards.
-- TEST lines: the lock before and after, the barrow's height every 30 frames, kg in the container, what unloading put down.
-- The film is shot from a side camera on the ramp once the push starts (camera.hold), released 2 s after unloading.
-- tests/run.sh container 1500
local f = 0
local S = shared.state
local B = shared.balance
local KIND = (B.containerTruck or {}).kind or "Container truck"
local D = B.certificates.vehicles[KIND] or {}
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local function flat(v) return Vec(v.x, 0, v.z):normalized() end
local c, tid, phase, way, leg, at = nil, nil, "setup", nil, 1, 0
local R0 -- G673: where the truck stood before its drive
local stuck = nil -- {d, f}: the last leg's best distance and when
local startY = nil -- the barrow's height when the push starts
-- a barrow on the yard's open tarmac (yard space (-4, -88), facing +x: 8 m clear of the tipper bin, 10 m south of the
-- garages), drawn with the town barrow's model; wheelbarrow.lua pushes it as any of shared.carts
local function yardBarrow()
  local first = shared.carts and shared.carts[1]
  if not first then return nil end
  local at = ((B.yard or {}).offset or Vec(300, 0, 180)) + Vec(-4, 0.05, -88)
  local C = B.cart or {}
  local nb = { spot = { pos = at, yaw = 90 } }
  nb.id = cart.spawn(at, 90, C.shape or (first.spot or {}).shape)
  if first.inst and first.spot and first.spot.model and shared.assets then
    local m = models.load(shared.assets.path(first.spot.model))
    if m then nb.inst = models.spawn(m, { pos = at, yaw = 90, group = "site" }); nb.wheelAt = first.wheelAt end
  end
  shared.carts[#shared.carts + 1] = nb
  return nb
end
-- the proof's side camera (BUILD 0640e51d8: from behind the player the barrow hid in every frame): 7 m off the
-- barrow's way, 4.5 m up (over the container's wall, so the tray shows inside it), looking at the middle of the way
local function sideCamera()
  if not (camera and camera.hold and way and c) then return end
  local from = cart.state(c.id).pos
  local mid = (from + way[#way]) * 0.5
  local v = Vec(way[#way].x - from.x, 0, way[#way].z - from.z)
  local side = Vec(v.z, 0, -v.x):normalized()
  local eye = mid + side * 7 + Vec(0, 4.5, 0)
  camera.hold(eye, mid + Vec(0, 1.2, 0), { blend = 0.6 })
  log("side camera at %s on the ramp (way %.1f m)", tostring(eye), v:length())
end
local function cardOf(kind)
  for _, k in ipairs(shared.certificates and shared.certificates.cards and shared.certificates.cards() or {}) do
    if k.kind == kind then return k end
  end
end
hook.Add("Think", "zz_container", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    S.vehicles = S.vehicles or {}
    S.vehicles.pickup = true
    S.yardAccess = true
    S.certificates = S.certificates or {}
    S.certificates[KIND] = true
    S.money = math.max(S.money or 0, 100000)
    S.hauls = 0
    log("at the yard: %s", tostring(shared.yard.enter()))
  elseif f == 20 then
    local card = cardOf(KIND)
    log("before: hauls %d, %d to go, card %s locked %s", shared.hauls.count(), shared.hauls.left(KIND),
        card and card.name or "none", tostring(card and card.locked))
    local ok, why = shared.yard.bringOut(KIND)
    log("before: buy the %s: %s %s", KIND, tostring(ok), tostring(why))
  elseif f == 25 then -- the hauls: all but one set, the last one paid out at the yard's bins
    S.hauls = shared.hauls.left(KIND) - 1
    hook.Run("YardPaid", 60, 420)
    local card = cardOf(KIND)
    log("after: hauls %d, %d to go, card locked %s", shared.hauls.count(), shared.hauls.left(KIND), tostring(card and card.locked))
  elseif f == 30 then
    local ok, why = shared.yard.bringOut(KIND)
    log("after: buy the %s: %s %s", KIND, tostring(ok), tostring(why))
    local v = shared.fleet and shared.fleet.list and shared.fleet.list()[KIND]
    tid = v and v.id
    c = yardBarrow()
    if not (tid and c) then log("no truck (%s) or no barrow (%s)", tostring(tid), tostring(c)); phase = "done"; return end
    -- the truck goes ahead of the barrow, its back to it
    local st = cart.state(c.id)
    local fwd = flat(st.forward)
    local R = B.containerTruck.ramp or {}
    local rampLen = ((D.bedFloor or 1.15) + (R.toTop ~= false and (D.bedWall or 0.7) or 0) + 0.4) / (R.slope or 0.36)
    local mid = st.pos + fwd * (2.0 + rampLen - (D.rear or -3.9))
    vehicle.reset(tid, Vec(mid.x, st.pos.y + 0.6, mid.z), math.deg(math.atan(fwd.x, fwd.z)))
    log("truck %s put at %s, model %s (stand-in %s)", tostring(tid), tostring(mid), tostring(D.model), tostring(v.standIn))
  elseif f == 40 and c then -- three boards in the tray
    local p = cart.state(c.id).pos
    for i = 1, 3 do
      local s = breakable.structure { pos = Vec(p.x, p.y + 0.15 + i * 0.07, p.z), ground = false, parts = {
        { pos = Vec(0, 0.03, 0), size = Vec(0.5, 0.04, 0.18), material = "wood", chunk = 1.0, grain = "x" } } }
      breakable.release(s, 1, Vec(0, 0, 0))
    end
  elseif f == 100 and tid then
    log("ramp laid: %s", tostring(shared.container.rampLay()))
    local st = vehicle.state(tid)
    local r = math.rad(st.yaw or 0)
    local tfwd = Vec(math.sin(r), 0, math.cos(r))
    local rear = st.pos + tfwd * (D.rear or -3.9)
    -- up the ramp to the tailgate's top edge (the barrow stops there, CartModule) and tip it over into the container
    local foot = shared.container.rampFoot and shared.container.rampFoot() or (rear - tfwd * 5.5)
    way = { foot - tfwd * 1.5, rear + tfwd * 0.3 } -- (on to the lip over the tailgate: the barrow stops at its end)
    log("barrow in the tray: %d pieces; container floor y %.2f", #shared.cartLoad(c), st.pos.y + (D.bedFloor or 1.15))
    local mid = shared.cartGripMid(c)
    local bf = flat(cart.state(c.id).pos - mid)
    player.teleport(mid - bf * 0.5, bf)
  elseif f == 110 and c and way then
    log("took the handles: %s", tostring(shared.cartUse()))
    startY = cart.state(c.id).pos.y
    sideCamera()
    phase, leg = "push", 1
  elseif phase == "push" then
    local st = cart.state(c.id)
    local to = way[leg]
    local d = Vec(to.x - st.pos.x, 0, to.z - st.pos.z)
    if d:length() < 0.6 then leg = leg + 1 end
    -- at the top edge the barrow stops (CartModule: the ground drops away): no headway for 1 s on the last leg = there
    -- (only up on the ramp, 1 m over where it started: BUILD 9ee9c5e62 saw it give up at the ramp's foot)
    if leg == #way and st.pos.y > (startY or st.pos.y) + 1.0 then
      if not stuck or d:length() < stuck.d - 0.05 then stuck = { d = d:length(), f = f } end
      if f - stuck.f > 90 then leg = leg + 1 end
    end
    if f % 30 == 0 then log("push f%d: barrow y %.2f, leg %d, %.1f m to go, %d pieces in the tray", f, st.pos.y, leg, d:length(), #shared.cartLoad(c)) end
    if not way[leg] or f > 1100 then
      player.steer(nil)
      log("at the end of the push: barrow %s (y %.2f), leg %d, %d pieces in the tray; container floor y %.2f", tostring(st.pos), st.pos.y, leg,
          #shared.cartLoad(c), vehicle.state(tid).pos.y + (D.bedFloor or 1.15))
      shared.cartTip = true
      phase, at = "tip", f
      return
    end
    -- toWall: this push is meant to end at the container (the spawn guard's 8 m look ahead saw it as a wall every frame:
    -- 468 errors, the run FAILED, BUILD on 2059f887c)
    player.steer(d:normalized(), { toWall = true })
  elseif phase == "tip" and f - at >= 60 then
    shared.cartTip = nil
    if shared.cartLetGo then shared.cartLetGo() end
    phase, at = "settle", f
  elseif phase == "settle" and f - at >= 90 then
    local list, kg = shared.container.load()
    log("in the container: %d pieces, %.0f kg of %d", #list, kg, shared.container.capacity())
    local put, ukg = shared.container.unload()
    log("unloaded: %d pieces, %.0f kg", put, ukg)
    phase, at = "show", f
  elseif phase == "show" and f - at >= 120 then -- 2 s on what was put down, then the gameplay camera back
    if camera and camera.release then camera.release() end
    -- G673 (BUILD 322e12fe7, PARTIAL: "this run does not drive it"): get in and drive it 6 m on, slowly, the ramp up
    local ok, why = shared.fleet.getIn(KIND, { drive = false })
    log("got in the %s: %s %s", KIND, tostring(ok), tostring(why or ""))
    R0 = vehicle.state(tid).pos
    phase, at = ok and "drive" or "done", f
  elseif phase == "drive" then
    local st = vehicle.state(tid)
    local moved = Vec(st.pos.x - R0.x, 0, st.pos.z - R0.z):length()
    if moved < 6 and f - at < 360 then
      vehicle.drive(tid, { throttle = 0.5, brake = 0, steer = 0, handBrake = 0 })
      if (f - at) % 60 == 0 then log("driving f%d: %.1f m on, %.1f m/s", f, moved, st.speed or 0) end
    else
      vehicle.drive(tid, { throttle = 0, brake = 1, steer = 0, handBrake = 1 })
      log("%s the %s drove %.1f m on its own wheels (stand-in %s)", moved >= 5 and "PASS" or "FAIL", KIND, moved,
        tostring((shared.fleet.list()[KIND] or {}).standIn))
      phase = "done"
    end
  end
end)
