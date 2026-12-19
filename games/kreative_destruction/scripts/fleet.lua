-- fleet.lua: the yard's trucks you buy, driven for real, while the pickup stays where you parked it (G437, Kees
-- 2026-12-08 11:17: "several vehicles at once ... the pickup parked at the job while you fetch the container truck").
-- yard.lua's bringOut asks here first: the kind's model from B.certificates.vehicles (the Synty truck) goes on the
-- engine's vehicle physics in its bay; a model that doesn't drive yet gets the pickup's body as a stand-in (as the
-- certificate run does), named for the truck. Each one: E at its driver's door gets in (the move keys drive, jump is the
-- handbrake), E again gets out by the door; it parks (asleep) when it stands still (shared.parkWhenStill, G451); its sign
-- says what it is and how to drive it. Only one is driven at a time (player.ride); every other one stays in the world.
-- What you can edit: B.fleet (door, halfWidth, camera, standIn) in 00_balance.lua, the models in B.certificates.vehicles.
-- KHY_OPTION_FLEET=0: the yard's old stand-in boxes instead (the before).

-- the interact button's name in plain text: E on a keyboard, Interact on a phone (02_interact.lua)
local function useKey() return shared.interact and shared.interact.key and shared.interact.key() or "E" end
local B, S = shared.balance, shared.state
local A = shared.assets
local F = B.fleet or {}
local CB = B.certificates or {}
local P = (B.yard or {}).pickup or {}
local fleet = {} -- kind -> { id, kind, standIn, sign, memo }
shared.fleet = { list = function() return fleet end }
if khy.option("fleet") == "0" or not (vehicle and vehicle.spawn and player and player.ride) then return end

local function pathOf(name) return A and A.path and A.path(name) or name end
local function yawVecs(yaw)
  local r = math.rad(yaw or 0)
  return Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
end
local function riding(v) return player.riding and player.riding() == v.id end
-- its driver's door: m beside and ahead of its middle (a stand-in is the pickup's body: the pickup's door)
local function doorOf(v, st, out)
  local fwd, left = yawVecs(st.yaw)
  local half = v.standIn and (P.halfWidth or 1.05) or (F.halfWidth or P.halfWidth or 1.05)
  local ahead = v.standIn and (P.door or 0.3) or (F.door or P.door or 0.3)
  return st.pos + left * (half + out) + fwd * ahead, fwd
end

-- G305 sockets: a shape of a model (interactions.json, set in the editor) in the model's own space, or nil: read off a
-- hidden copy at the origin, unturned
local function readShape(model, name)
  if not (interact and interact.point) then return nil end
  local base = Vec(0, -500, 0)
  local inst = models.spawn(model, { pos = base, yaw = 0, group = "fleet" })
  if not inst then return nil end
  if models.visible then models.visible(inst, false) end
  local ok, p = pcall(interact.point, inst, name)
  models.remove(inst)
  if not (ok and p and p.pos) then return nil end
  return { pos = p.pos - base, forward = p.forward or Vec(0, 0, 1), up = p.up or Vec(0, 1, 0), from = "the editor's shape \"" .. name .. "\"" }
end
local function span(lo, hi, dir) -- how far the box reaches along dir: its least and most
  local a, b = math.huge, -math.huge
  for _, x in ipairs({ lo.x, hi.x }) do
    for _, y in ipairs({ lo.y, hi.y }) do
      for _, z in ipairs({ lo.z, hi.z }) do
        local t = Vec(x, y, z):dot(dir)
        a, b = math.min(a, t), math.max(b, t)
      end
    end
  end
  return a, b
end
-- the tray's socket from its bounds: its long side its forward, its hinge end the one nearer its origin (lookFront
-- "+x", "-x", "+z" or "-z" in the balance file says it outright), at its bottom, in the middle across
local function plugFromBounds(lo, hi, front)
  local alongX = (hi.x - lo.x) > (hi.z - lo.z)
  local sign
  if front then
    alongX, sign = front:sub(2, 2) == "x", front:sub(1, 1) == "-" and -1 or 1
  elseif alongX then
    sign = math.abs(lo.x) <= math.abs(hi.x) and 1 or -1
  else
    sign = math.abs(lo.z) <= math.abs(hi.z) and 1 or -1
  end
  local mid = (lo + hi) * 0.5
  if alongX then
    return { pos = Vec(sign > 0 and lo.x or hi.x, lo.y, mid.z), forward = Vec(sign, 0, 0), up = Vec(0, 1, 0), from = "its bounds" }
  end
  return { pos = Vec(mid.x, lo.y, sign > 0 and lo.z or hi.z), forward = Vec(0, 0, sign), up = Vec(0, 1, 0), from = "its bounds" }
end
local function basis(f, u) -- a socket's axes: z its forward, y its up (square to it), x = y cross z
  local z = f:normalized()
  local y = (u - z * u:dot(z)):normalized()
  return y:cross(z), y, z
end
-- What is known before the truck is made: the tray's socket, size and scale, the bed the engine is to make for it
local function trayFit(kind, d, lookModel, truck)
  local tlo, thi = models.bounds(lookModel)
  local mlo, mhi = models.bounds(truck)
  if not (tlo and thi and mlo and mhi) then return nil end
  local plug = readShape(lookModel, "tray_hinge") or plugFromBounds(tlo, thi, d.lookFront)
  local _, _, z = basis(plug.forward, plug.up)
  local x = Vec(0, 1, 0):cross(z):normalized()
  local a0, a1 = span(tlo, thi, z)
  local w0, w1 = span(tlo, thi, x)
  local len, wide = a1 - a0, w1 - w0
  local long, across = math.max(mhi.x - mlo.x, mhi.z - mlo.z), math.min(mhi.x - mlo.x, mhi.z - mlo.z)
  local scale = d.lookScale or math.min(1, (d.lookFill or 0.66) * long / len, 0.95 * across / wide)
  local mount = readShape(truck, "tray_mount")
  local floor = mount and (mount.pos.y + 0.08) or d.bedFloor or 1.2
  print(("fleet.lua: the %s's tray: %.2f m long, %.2f wide (%s); the truck %.2f long, %.2f wide: drawn at %.2f; its hinge from %s; the truck's mount from %s")
    :format(kind, len, wide, d.look, long, across, scale, plug.from, mount and mount.from or "the engine's tray hinge"))
  return { plug = plug, mount = mount, scale = scale, floor = floor, len = len * scale, bed = math.max(1, len * scale - 0.1),
           bedWidth = math.max(1, wide * scale - 0.15) }
end
-- The engine made it: its turn (models built along x are turned to face +z), its body and its tray hinge, so the tray goes
-- on in the body's own space: its socket's axes onto the mount's, its hinge on the mount
local function seatTray(kind, fit, st, inst)
  local t = st.turned or 0
  local function spin(q) -- raw model space to the body's (as the engine's splitVehicleModel)
    if t > 45 then return Vec(-q.z, q.y, q.x) elseif t < -45 then return Vec(q.z, q.y, -q.x) end
    return q
  end
  local hinge = st.trayHinge
  if not hinge and st.bodyMin and st.bodyMax then
    hinge = Vec(0, fit.floor - 0.08, st.bodyMin.z + 0.03 * (st.bodyMax.z - st.bodyMin.z))
  end
  if not hinge then print(("fleet.lua: the %s: no tray hinge from the engine: the tray stays where it was drawn"):format(kind)) return nil end
  local m = fit.mount and { pos = spin(fit.mount.pos), forward = spin(fit.mount.forward), up = spin(fit.mount.up) }
    or { pos = hinge, forward = Vec(0, 0, 1), up = Vec(0, 1, 0) }
  local xm, ym, zm = basis(m.forward, m.up)
  local xp, yp, zp = basis(fit.plug.forward, fit.plug.up)
  local function R(e) return xm * xp:dot(e) + ym * yp:dot(e) + zm * zp:dot(e) end
  local s = fit.scale
  local origin = m.pos - R(fit.plug.pos * s)
  local front = m.pos + zm * fit.len
  local off = (m.pos - hinge):length()
  local turnDeg = math.deg(math.acos(math.max(-1, math.min(1, zm:dot(Vec(0, 0, 1))))))
  print(("fleet.lua: the %s's tray seated: hinge (%.2f, %.2f, %.2f) on the truck, the engine's (%.2f, %.2f, %.2f), %.3f m apart; along the truck within %.1f deg; front %.2f m ahead of it (the body ends at %.2f); engine turn %.0f deg")
    :format(kind, m.pos.x, m.pos.y, m.pos.z, hinge.x, hinge.y, hinge.z, off, turnDeg, fit.len, st.bodyMax and st.bodyMax.z or 0, t))
  if not fit.mount then
    local back = t > 45 and Vec(hinge.z, hinge.y, -hinge.x) or (t < -45 and Vec(-hinge.z, hinge.y, hinge.x) or hinge)
    print(("fleet.lua: to keep it, the shapes for interactions.json (Animation Studio > Object): truck \"tray_mount\" at (%.3f, %.3f, %.3f) forward %s; tray \"tray_hinge\" at (%.3f, %.3f, %.3f) forward %s")
      :format(back.x, back.y, back.z, tostring(t > 45 and Vec(1, 0, 0) or (t < -45 and Vec(-1, 0, 0) or Vec(0, 0, 1))),
              fit.plug.pos.x, fit.plug.pos.y, fit.plug.pos.z, tostring(fit.plug.forward)))
  end
  local gate = false
  local rig = interact and interact.vehicle and inst and interact.vehicle(inst)
  for _, j in ipairs(rig and rig.joints or {}) do if j.name == "tailgate" then gate = true end end
  print(("fleet.lua: the %s's drawn tailgate: %s"):format(kind, gate and "its \"tailgate\" joint opens while it tips"
    or "no \"tailgate\" joint on the tray (Animation Studio > Object > Vehicle, on its tailgate part): drawn shut; the engine's opens"))
  return { hinge = hinge, origin = origin, rawZ = R(Vec(0, 0, 1)), rawY = R(Vec(0, 1, 0)), along = zm, scale = s, gate = gate,
           front = front, mountOff = off, turnDeg = turnDeg }
end

-- kind (the yard catalogue's, "Flatbed"), where (on the ground) and facing (yaw degrees): true, or false and why
-- opts (G305): { tilt = degrees, tiltSpeed = deg/s } from the yard level's vehicle entry (levels/yard.level.json
-- "vehicle" props tilt and tiltSpeed, edited in the editor's Level panel): a tilt above 0 gives the truck a tipping tray
-- (vehicle.spawn tray, the engine's), its model's parts named with B.certificates.vehicles[kind].trayPart ("Tray") turn with it
shared.fleet.spawn = function(kind, at, yaw, opts)
  if fleet[kind] then return false, "out already" end
  local d = (CB.vehicles or {})[kind]
  if not (d and d.model) then return false, "no model to drive" end
  -- d.look: a model of the same rig drawn on the body (the container truck's SK_Veh_Truck_01_DumpsterTray: the hook
  -- arms, legs and the container, no wheels of their own, G673); without it on this machine the bed is drawn in bedColor
  local lookModel = d.look and models.load(pathOf(d.look))
  local tilt = tonumber(opts and opts.tilt) or 0
  local tray = tilt > 0 and { tilt = math.max(1, math.min(90, tilt)), speed = tonumber(opts.tiltSpeed) or 8, part = d.trayPart or "Tray" } or nil
  -- G305 (BUILD c9a3839a9: the drawn tray stood crosswise beside the cab, far too big, and tipped in the air; Kees 14 Dec
  -- 15:48: "the bed connects at this point with the truck on this point, and then you basically paste them together").
  -- The tray is put on the truck by two sockets: the truck's "tray_mount" (where the tray's hinge sits on the chassis,
  -- its forward to the cab) and the tray's "tray_hinge" (its rear bottom edge, its forward to its front), both shapes in
  -- interactions.json set in the editor (Animation Studio > Object > shapes). Without them each is found from the models'
  -- bounds: the tray's long side runs along the truck, its hinge end is the one nearer its own origin (Synty's tray is
  -- made in its own space, origin at the hinge), it is scaled to `lookFill` of the truck's length, and it sits on the
  -- engine's own tray hinge (vehicle.state trayHinge), so the drawn tray and the one the load slides off turn as one.
  local fit
  if lookModel and d.lookTips and tray then
    local truck = models.load(pathOf(d.model))
    fit = truck and trayFit(kind, d, lookModel, truck) or nil
    if not fit then print(("fleet.lua: the %s: no bounds for %s or %s: the drawn tray keeps the balance file's hinge"):format(kind, d.look, d.model)) end
  end
  local id, why = vehicle.spawn(pathOf(d.model), at + Vec(0, 0.4, 0), { yaw = yaw or 0, bed = fit and fit.bed or d.bed,
                                                                        bedFloor = fit and fit.floor or d.bedFloor,
                                                                        bedWall = d.bedWall, bedWidth = fit and fit.bedWidth or d.bedWidth,
                                                                        bedColor = not lookModel and d.bedColor or nil, mass = d.mass,
                                                                        tracks = d.tracks, steer = d.steer, torque = d.torque, -- (G445: a digger's tracks)
                                                                        tray = tray, ramp = (shared.fleetRamps or {})[kind] }) -- (G672: the truck's own ramp, container.lua)
  local standIn = false
  -- (why it doesn't: BUILD 13 Dec saw the container truck's SK_Veh_Truck_01_DumpsterTray come out as the stand-in)
  if not id then print(("fleet.lua: the %s's own model %s doesn't drive: %s"):format(kind, d.model, tostring(why))) end
  if not id then -- its own model doesn't drive yet: the pickup's body, as the certificate run does
    id, why = vehicle.spawn(pathOf(F.standIn or CB.standIn or "SK_Veh_Pickup_01"), at + Vec(0, 0.4, 0),
                            { yaw = yaw or 0, bed = P.bed, bedFloor = P.bedFloor, bedWall = P.bedWall, mass = P.mass, tray = tray })
    -- (G305, BUILD 1bad4bd02: "no tray on the Small tipper" when its own model didn't drive: the stand-in tips too, its
    -- whole bed as the tray since none of the pickup's parts is named like the tipper's tray part)
    standIn = true
  end
  if not id then return false, tostring(why) end
  vehicle.drive(id, { throttle = 0, brake = 0, steer = 0, handBrake = 1 }) -- parked in its bay
  local v = { id = id, kind = kind, standIn = standIn, memo = {}, tray = tray, tail = d.tail or 3.2 }
  if lookModel and not standIn then
    local st = vehicle.state(id)
    local r = math.rad(yaw or 0)
    local d0 = (at + Vec(0, 0.4, 0)) - st.pos -- the model's origin from the body's position, in its own axes
    v.look = { inst = models.spawn(lookModel, { pos = at, yaw = (yaw or 0) + (d.lookTurn or 0), group = "fleet" }), turn = d.lookTurn or 0,
               off = Vec(d0.x * math.cos(r) - d0.z * math.sin(r), d0.y, d0.x * math.sin(r) + d0.z * math.cos(r)) }
    if fit then v.look.fit = seatTray(kind, fit, st, v.look.inst) end
    print(("fleet.lua: the %s drawn with %s on it"):format(kind, d.look))
  end
  v.sign = sign and sign.add and sign.add { pos = at + Vec(0, 3.2, 0), title = kind, text = "", reach = 25 }
  fleet[kind] = v
  print(("fleet.lua: the %s stands at (%.0f, %.0f)%s"):format(kind, at.x, at.z, standIn and " (the pickup's body stands in: its own model doesn't drive yet)" or ""))
  hook.Run("FleetReady", kind, id)
  return true
end

-- the look follows the body: where the body's own model copy is (models.position), else its origin from the body
hook.Add("Think", "fleet.look", function()
  for _, v in pairs(fleet) do
    local L = v.look
    local st = L and vehicle.state(v.id)
    if st and st.pos then
      local ok, pos, y = false, nil, nil
      if st.body then ok, pos, y = pcall(models.position, st.body) end
      if not (ok and pos and y) then
        local r = math.rad(st.yaw or 0)
        local o = L.off
        pos = st.pos + Vec(o.x * math.cos(r) + o.z * math.sin(r), o.y, -o.x * math.sin(r) + o.z * math.cos(r))
        y = (st.yaw or 0) + L.turn
      end
      local T = L.fit
      local a = T and vehicle.tip and vehicle.tip(v.id) or 0
      local fw, sd = yawVecs(y)
      if T then
        -- the tray turned up `a` degrees about the engine's hinge (as vehicleTrayTurn: about the body's x, its front up)
        local c, s = math.cos(math.rad(a)), math.sin(math.rad(a))
        local function tipped(p) -- a point in the body's space, turned with the tray
          local dy, dz = p.y - T.hinge.y, p.z - T.hinge.z
          return Vec(p.x, T.hinge.y + dy * c + dz * s, T.hinge.z - dy * s + dz * c)
        end
        local function tippedDir(q) return Vec(q.x, q.y * c + q.z * s, -q.y * s + q.z * c) end
        -- (G305, BUILD 97edafbf0 tipper: the engine's tray hinge, found by rays, lay 4.5 cm higher and 5.5 cm further
        -- back than the drawn one: the model's space was put in the world by its heading alone, flat, while the truck
        -- sits a little nose-down or up on its springs. Its own axes (vehicle.state forward and up, which follow it as it
        -- leans) now place the tray; its x is up x forward, as the heading's side above.)
        local ax, ay, az = sd, Vec(0, 1, 0), fw
        if st.forward and st.up then
          az, ay = st.forward, st.up
          ax = Vec(ay.y * az.z - ay.z * az.y, ay.z * az.x - ay.x * az.z, ay.x * az.y - ay.y * az.x)
        end
        local function world(p) return pos + ax * p.x + ay * p.y + az * p.z end
        local function worldDir(q) return ax * q.x + ay * q.y + az * q.z end
        models.aim(L.inst, world(tipped(T.origin)), worldDir(tippedDir(T.rawZ)), worldDir(tippedDir(T.rawY)), T.scale)
        L.hinge = world(T.hinge)
        L.axes = { along = worldDir(tippedDir(T.along)), origin = world(tipped(T.origin)) }
        -- the tailgate (Kees 15:48: "the gates should be opened so that it can flow out"): the tray's vehicle joint
        -- "tailgate" opens while it tips; the engine's own tailgate box already leaves as the tray starts up. Default in
        -- interactions.json: the FBX's child node SK_Veh_Truck_01_DumpTray_01_Door (G305-tray-nodes.txt: its pivot
        -- (-47.769, 0.273, 182.701) cm under the tray's -90 deg about x = (-0.478, 1.827, -0.003) m, the top of the
        -- tray's back), turning about -z up to 70 deg so its bottom swings out back; edit it in Animation Studio >
        -- Object > Vehicle
        if T.gate and interact and interact.rig then
          local ok, rs = pcall(interact.rig, L.inst, { tailgate = a > 1 and 1 or -1 })
          L.gate = ok and rs and rs.joints and rs.joints.tailgate or nil
        end
      else
        models.move(L.inst, pos, y + L.turn)
      end
    end
  end
end)

local since = 0
local function hooksOf(kind) return shared.fleetHooks and shared.fleetHooks[kind] or {} end -- container.lua (G436)
local function getIn(v, opts) -- opts: player.ride's (tests: {drive = false}, the script drives)
  local guard = hooksOf(v.kind).guard
  if guard then
    local ok, why = guard(v)
    if not ok then
      if callout and callout.show then callout.show("fleet.guard", { pos = vehicle.state(v.id).pos + Vec(0, 2.6, 0), name = v.kind, detail = why, label = "fleet" }) end
      return false, why
    end
  end
  if carry and carry.held and carry.held() then carry.drop() end
  vehicle.drive(v.id, { throttle = 0, brake = 0, steer = 0, handBrake = 0 })
  local ok, why = player.ride(v.id, { camera = F.camera or P.camera, drive = (opts or {}).drive })
  if ok then
    since = khy.time()
    if player.cameraFade then v.fade = { player.cameraFade() }; player.cameraFade(false) end
    print(("fleet.lua: you drive the %s"):format(v.kind))
    hook.Run("FleetRide", v.kind, true)
  end
  return ok, why
end
local function getOut(v)
  player.ride()
  vehicle.drive(v.id, { throttle = 0, brake = 0, steer = 0, handBrake = 1 }) -- parked where you left it
  local st = vehicle.state(v.id)
  if st and st.pos then
    local door, fwd = doorOf(v, st, 0.7)
    local ground = physics.raycast(door + Vec(0, 3, 0), Vec(0, -1, 0), 8)
    player.teleport(ground and ground.pos or Vec(door.x, st.pos.y, door.z), fwd)
  end
  if v.fade and player.cameraFade then player.cameraFade(table.unpack(v.fade)); v.fade = nil end
  print(("fleet.lua: you got out of the %s"):format(v.kind))
  hook.Run("FleetRide", v.kind, false)
end
-- G305: the tray up (on) or down; its load goes loose first (vehicle.load carried it as one), so it slides off the back
local function tip(v, on)
  if not (v.tray and vehicle.tip) then return false, "no tray" end
  if on and vehicle.unload then vehicle.unload(v.id) end
  vehicle.tip(v.id, on)
  v.tipped = on
  print(("fleet.lua: the %s's tray %s"):format(v.kind, on and "goes up" or "comes down"))
  return true
end
shared.fleet.tip = function(kind, on) local v = fleet[kind]; if v then return tip(v, on) end return false, "not out" end
-- tests (G305): where the drawn tray's hinge is in the world now (its rear bottom edge), nil without a tipping look
shared.fleet.hinge = function(kind) local v = fleet[kind]; return v and v.look and v.look.hinge or nil end
-- tests (G305): the seated tray: its axes now ({along, origin}) and the fit (turnDeg, mountOff, scale, front, hinge)
shared.fleet.trayFit = function(kind) local v = fleet[kind]; return v and v.look and v.look.fit, v and v.look and v.look.axes end
-- tests (G305): the drawn tailgate's angle now (degrees open), nil without a tailgate joint
shared.fleet.tailgate = function(kind) local v = fleet[kind]; return v and v.look and v.look.gate or nil end
shared.fleet.trayAngle = function(kind) local v = fleet[kind]; return v and v.tray and vehicle.tip and vehicle.tip(v.id) or nil end
shared.fleet.getIn = function(kind, opts) local v = fleet[kind]; if v then return getIn(v, opts) end return false, "not out" end
shared.fleet.getOut = function() for _, v in pairs(fleet) do if riding(v) then getOut(v); return true end end return false end
shared.fleet.riding = function() for k, v in pairs(fleet) do if riding(v) then return k end end end

hook.Add("Think", "fleet", function()
  for kind, v in pairs(fleet) do
    local st = vehicle.state(v.id)
    if st and st.pos then
      local on = riding(v)
      if v.sign and sign then
        sign.move(v.sign, st.pos + Vec(0, 3.2, 0))
        local note = not on and hooksOf(kind).note
        sign.text(v.sign, kind, on and "" or ((note and (note(v, st) .. "; ") or "") .. useKey() .. " at the door to drive"))
      end
      if shared.parkWhenStill then shared.parkWhenStill(v.id, on, v.memo) end
      if on then
        if khy.time() - since > 0.3 and input.pressed("interact") then getOut(v) end
      elseif shared.interact and not (player.riding and player.riding()) then
        local door = doorOf(v, st, 0.5) + Vec(0, 1, 0)
        local key = "fleet.drive." .. kind
        shared.interact.offer(key, door, 2.4, "Drive the " .. kind:lower())
        if shared.interact.pressed(key) then getIn(v) end
        if v.tray then -- E at its tail: the tray up or down (G305), standing still
          local fwd = st.forward or Vec(0, 0, 1)
          local tkey = "fleet.tip." .. kind
          shared.interact.offer(tkey, st.pos - fwd * v.tail + Vec(0, 1, 0), 2.4, v.tipped and "Lower the tray" or "Tip the tray")
          if shared.interact.pressed(tkey) and math.abs(st.speed or 0) < 0.3 then tip(v, not v.tipped) end
        end
      end
    end
  end
end)
