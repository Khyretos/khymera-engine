-- fleet.lua: the yard's trucks you buy, driven for real, while the pickup stays where you parked it (G437, Kees
-- 2026-12-08 11:17: "several vehicles at once ... the pickup parked at the job while you fetch the container truck").
-- yard.lua's bringOut asks here first: the kind's model from B.certificates.vehicles (the Synty truck) goes on the
-- engine's vehicle physics in its bay; a model that doesn't drive yet gets the pickup's body as a stand-in (as the
-- certificate run does), named for the truck. Each one: E at its driver's door gets in (the move keys drive, jump is the
-- handbrake), E again gets out by the door; it parks (asleep) when it stands still (shared.parkWhenStill, G451); its sign
-- says what it is and how to drive it. Only one is driven at a time (player.ride); every other one stays in the world.
-- What you can edit: B.fleet (door, halfWidth, camera, standIn) in 00_balance.lua, the models in B.certificates.vehicles.
-- KHY_OPTION_FLEET=0: the yard's old stand-in boxes instead (the before).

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
  -- (G305, BUILD 5d4b9a34d: at 90 degrees the drawn tray floated over the chassis: it turned about the balance file's
  -- estimate, tail 3.2 m behind and 1.2 m up, while the engine's tray (the one the load slides off) turns about its own
  -- floor's back bottom edge. One hinge for both now: the engine's tray floor goes where the drawn tray's bottom is
  -- (bedFloor = its model's lowest point + the engine's 0.08 m floor), and the drawn tray is put so its rear bottom edge
  -- lies on the engine's hinge: the engine's bed starts 3% of the truck's length in from its back (VehicleModel.cpp,
  -- describeVehicle's truck bed; makeVehicleTray: the hinge is that floor's back bottom edge).)
  local fit
  if lookModel and d.lookTips and tray then
    local tlo = models.bounds(lookModel)
    local truck = models.load(pathOf(d.model))
    local mlo, mhi = nil, nil
    if truck then mlo, mhi = models.bounds(truck) end
    if tlo and mlo and mhi then
      local rear = mlo.z + 0.03 * (mhi.z - mlo.z)
      fit = { back = -rear, up = tlo.y, edge = -tlo.z, shift = rear - tlo.z, floor = tlo.y + 0.08 }
      print(("fleet.lua: the %s's tray hinge: %.2f m behind the truck's origin, %.2f m up (bed floor %.2f); its drawn tray moved %.2f m to sit on it")
        :format(kind, -rear, tlo.y, fit.floor, fit.shift))
    else
      print(("fleet.lua: the %s: no bounds for %s or %s: the drawn tray keeps the balance file's hinge"):format(kind, d.look, d.model))
    end
  end
  local id, why = vehicle.spawn(pathOf(d.model), at + Vec(0, 0.4, 0), { yaw = yaw or 0, bed = d.bed, bedFloor = fit and fit.floor or d.bedFloor,
                                                                        bedWall = d.bedWall, bedWidth = d.bedWidth,
                                                                        bedColor = not lookModel and d.bedColor or nil, mass = d.mass,
                                                                        tracks = d.tracks, steer = d.steer, torque = d.torque, -- (G445: a digger's tracks)
                                                                        tray = tray })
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
               off = Vec(d0.x * math.cos(r) - d0.z * math.sin(r), d0.y, d0.x * math.sin(r) + d0.z * math.cos(r)),
               tips = tray and d.lookTips and { back = d.tail or 3.2, up = d.bedFloor or 1.2 } or nil }
    if v.look.tips and fit then
      v.look.tips.back, v.look.tips.up, v.look.tips.edge, v.look.shift = fit.back, fit.up, fit.edge, fit.shift
    elseif v.look.tips then
      v.look.tips.edge = v.look.tips.back
    end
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
      local a = L.tips and vehicle.tip and vehicle.tip(v.id) or 0
      if a > 0.05 then
        -- (G305) the tray up `a` degrees about its hinge: the hinge stays, the look's forward turns up by a
        local fw = Vec(math.sin(math.rad(y)), 0, math.cos(math.rad(y)))
        local c, s = math.cos(math.rad(a)), math.sin(math.rad(a))
        local fw2, up2 = fw * c + Vec(0, s, 0), Vec(0, c, 0) - fw * s
        local hinge = pos - fw * L.tips.back + Vec(0, L.tips.up, 0)
        -- the model's origin from its rear bottom edge (edge m ahead of it, up m under it), turned with the tray
        models.aim(L.inst, hinge + fw2 * L.tips.edge - up2 * L.tips.up, fw2, up2)
        L.hinge = hinge
      else
        local fw = Vec(math.sin(math.rad(y)), 0, math.cos(math.rad(y)))
        models.move(L.inst, pos + fw * (L.shift or 0), y)
        if L.tips then L.hinge = pos - fw * L.tips.back + Vec(0, L.tips.up, 0) end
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
        sign.text(v.sign, kind, on and "" or ((note and (note(v, st) .. "; ") or "") .. "E at the door to drive"))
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
