-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- vehicles.lua: vehicles ordered at the computer (Kees 2026-11-28: "do the boxes, break them, and then you see
-- the vehicle coming in with the parachutes"). An item of class VEHICLE (data/items.json "motorbike") is not held:
-- when its crates are broken it falls by parachute from drop_m, lands land_beside_m beside the pad and becomes a
-- real vehicle (vehicle.spawn, docs/VEHICLES.md "From Lua"). E next to it gets on (player.ride), E again gets off.
--
--   shared.cb.dropVehicle(team, key, at) -> true   (items.lua calls it for an ordered vehicle)
--   shared.cb.vehicles                     the landed ones: {id, key, team, button}
--   shared.cb.rideVehicle(v)               player 1 gets on (its Ride button's E)
--   hook "CbVehicleLanded" (team, key, id, pos)
--
-- The Synty model when the pack is installed, else our stand-in (models/motorbike_standin.obj, CC0). Player 1
-- rides (player.ride); player 2's split-screen body has no ride yet.
-- The pickup truck (Kees 2026-12-09: "the pickup truck, where you can put in 4 crates as well if we're gonna do bigger
-- maps ... take that [from Kreative Destruction] and put it in"): KD's Synty SK_Veh_Pickup_01 on the same vehicle
-- physics, with its open bed (items.json pickup_truck "vehicle": bed, bedFloor, bedWall, mass). Crates ride in the bed
-- ("bed_crates": capacity, rear_m, floor_m, reach_m): carrying a crate, interact at the tailgate puts it in; empty
-- handed, interact there takes the top one out. They follow the truck as it drives.
-- Driving (Kees 2026-12-09: "in the truck, RT to accelerate, LT to brake, and then basically Y to interact, basically mount
-- and unmount. And also we need truck sounds"; "dismounting ... on the side of the truck ... always like a unit next to
-- the truck. And also, two people should be able to drive it"):
--   - pad Y (cb_ride) or E next to a vehicle gets in, again gets out; the script drives (player.ride drive = false):
--     RT / W throttle, LT / S brakes and once stopped reverses, the left stick / A D steers, jump the handbrake
--   - out: about a unit clear of its side (driver's door, then the other side, the back, the front; never on or in it)
--   - a second seat: player 2 next to a vehicle player 1 drives (or any) gets in beside, Y again gets out
--   - sounds (tools/sounds/sound_rules.json cb.vehicle.*): engine idle and a drive loop that rises with the rpm, a
--     brake / skid, the engine starting; silent where the PC's library has no recording
--   shared.cb.inVehicle(pid), shared.cb.nearVehicle(person): the other scripts keep RT, LT and Y off while driving
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local items = assert(shared.cb.file("items"))
local crates = shared.cb.file("crates") or {}

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not (bases and vehicle and models) then return end

local FALL = crates.fall_speed or 2.5
local chute = models.load(crates.parachute_model or "POLYGON_BattleRoyale/SM_Prop_Parachute_01", { twoSided = true })
local CHUTE_SCALE = chute and shared.cb.fitScale and shared.cb.fitScale(chute, Vec(4, 3.5, 4), "parachute model") or 1

-- The model a vehicle is made from: the pack's when installed, else the stand-in (said once).
local chosen = {}
local function modelOf(key)
  if chosen[key] == nil then
    local it = items[key]
    if it.model and models.load(it.model) then chosen[key] = it.model
    else
      chosen[key] = it.standin or false
      print(string.format("vehicles.lua: %s is not installed; the stand-in %s shows", tostring(it.model), tostring(it.standin)))
    end
  end
  return chosen[key] or nil
end

local function groundUnder(pos)
  local hit = physics.raycast(pos + Vec(0, 1, 0), Vec(0, -1, 0), 80)
  return hit and hit.pos and hit.pos.y or 0
end

local drops = {}    -- falling: {key, team, pos, yaw, ground, inst, chute}
local landed = {}   -- on the ground: {id, key, team, button}
shared.cb.vehicles = landed
local riding = nil  -- the landed record player 1 sits on
local sound, engineSound -- (below) the vehicles' sounds

-- Its "Ride" button (E for player 1, the engine's prompt). The press only asks; this script's Think gets on, so the
-- button is always added and removed here (a button belongs to the script that placed it).
local pending = nil
local function rideButton(v)
  if v.button then button.remove(v.button); v.button = nil end
  if not button then return end
  local s = vehicle.state(v.id)
  local at, reach = s.pos, 2.4
  if items[v.key].bed_crates and s.right then at, reach = s.pos - s.right * 1.2, 1.5 end -- (a truck: at the driver's door, clear of the tailgate)
  v.button = button.add { pos = at + Vec(0, 0.6, 0), label = "Ride " .. items[v.key].label, reach = reach,
    press = function() pending = v end }
end
-- Player 1 gets on (what its Ride button does; proofs call it too).
shared.cb.rideVehicle = function(v) pending = v end

shared.cb.dropVehicle = function(team, key, at)
  local it = items[key]
  if not it then print('vehicles.lua: no item ' .. tostring(key)); return end
  local base = bases[team]
  -- beside the pad, toward the gate, facing out of the base
  local out = base.gate and base.gate.out or Vec(1, 0, 0)
  local side = Vec(-out.z, 0, out.x)
  local spot = Vec(at.x, 0, at.z) + side * (it.land_beside_m or 4.5)
  local ground = groundUnder(Vec(spot.x, 30, spot.z))
  -- (bought, it comes down in about 3 s like any order, Kees 2026-12-09: drop_m at the crates' fall speed)
  local d = { key = key, team = team, pos = Vec(spot.x, ground + math.min(it.drop_m or 24, FALL * 3), spot.z),
    yaw = math.deg(math.atan(out.x, out.z)), ground = ground, seed = math.random() * 6 }
  local name = modelOf(key)
  local m = name and models.load(name)
  if m then d.inst = models.spawn(m, { pos = d.pos, yaw = d.yaw }) end
  if chute then d.chute = models.spawn(chute, { pos = d.pos + Vec(0, 1.2, 0), scale = CHUTE_SCALE }) end
  drops[#drops + 1] = d
  print(string.format("vehicles.lua: a %s for %s comes down at %.1f %.1f %.1f", key, team, d.pos.x, d.pos.y, d.pos.z))
  return true
end

-- pad Y gets in and out (pad X stays interact; keyboard E does both, as before)
input.define("cb_ride", "Get in / out of a vehicle", nil, "y")
local passengerOf = nil -- the landed record player 2 sits in beside the driver

local function nearest(pos, reach)
  local best, bestD = nil, reach
  for _, v in ipairs(landed) do
    local s = vehicle.state(v.id)
    local d = Vec(s.pos.x - pos.x, 0, s.pos.z - pos.z):length()
    if d < bestD then best, bestD = v, d end
  end
  return best
end
shared.cb.inVehicle = function(pid)
  if pid == "p1" or pid == nil then if riding then return true end end
  return pid == "p2" and passengerOf ~= nil
end
shared.cb.nearVehicle = function(person)
  if shared.cb.inVehicle(person.id) then return true end
  return nearest(person.pos(), 3.0) ~= nil
end

-- Where someone getting out stands: a unit clear of the side (side -1: the driver's, +1: the other), else the other
-- side, the back, the front; a spot is clear when nothing solid is between the vehicle's middle and it, nor over it.
local function exitSpot(v, side)
  local s = vehicle.state(v.id)
  local it = items[v.key]
  local half = it.half_width_m or (it.bed_crates and 1.0 or 0.4)
  local halfLen = it.half_length_m or (it.bed_crates and 2.6 or 1.1)
  local out = (it.exit_m or 1.0)
  local right = s.right or Vec(1, 0, 0)
  right = Vec(right.x, 0, right.z):normalized()
  local fwd = Vec(-right.z, 0, right.x)
  if s.forward then fwd = Vec(s.forward.x, 0, s.forward.z):normalized() end
  local mid = Vec(s.pos.x, s.pos.y + 0.9, s.pos.z)
  local tries = { right * side * (half + out), right * -side * (half + out), fwd * -(halfLen + out), fwd * (halfLen + out) }
  for _, off in ipairs(tries) do
    local d = off:length()
    local dir = off * (1 / d)
    local blocked = physics.raycast(mid + dir * (d - 0.4), dir, 0.8) -- (from just outside its body: never itself)
    local up = physics.raycast(mid + off + Vec(0, 1.2, 0), Vec(0, -1, 0), 4)
    if not blocked and up and up.pos then
      local face = Vec(-dir.x, 0, -dir.z) -- looking back at the vehicle
      return Vec(mid.x + off.x, up.pos.y + 0.05, mid.z + off.z), face
    end
  end
  return Vec(mid.x, mid.y + 2.2, mid.z) + right * side * (half + out), nil -- (boxed in: over the side, dropping clear)
end

-- Sounds: an idle loop and a drive loop. The drive loop plays at a pitch for the rpm, picked from a few steps (a voice's
-- pitch is set when it starts): crossfaded to the next step as the engine climbs; volumes follow the throttle.
local PITCH = { 0.8, 0.95, 1.1, 1.25, 1.4 }
sound = function(v, slot, event, loop, volume, pitch)
  if not (audio and audio.event) then return nil end
  v.voices = v.voices or {}
  if v.voices[slot] then pcall(audio.stop, v.voices[slot], 0.15) end
  local s = vehicle.state(v.id)
  v.voices[slot] = audio.event(event, { pos = s.pos, loop = loop, volume = volume or 1, pitch = pitch or 1, fade = loop and 0.15 or 0, range = 45 })
  return v.voices[slot]
end
engineSound = function(v, on)
  v.voices = v.voices or {}
  if not on then
    if v.engineOn then
      for slot, h in pairs(v.voices) do if slot ~= "start" then pcall(audio.stop, h, 0.4) end end
      for slot in pairs(v.voices) do if slot ~= "start" then v.voices[slot] = nil end end
      v.engineOn, v.step = nil, nil
    end
    return
  end
  local s = vehicle.state(v.id)
  local speed = math.abs(s.speed or 0)
  local rpmK = s.rpm and math.min(1, s.rpm / 6000) or math.min(1, speed / 14)
  if not v.engineOn then
    v.engineOn = true
    sound(v, "idle", "cb.vehicle.idle", true, 0.6)
  end
  local step = math.max(1, math.min(#PITCH, 1 + math.floor(rpmK * #PITCH)))
  if step ~= v.step then
    v.step = step
    sound(v, "drive", "cb.vehicle.rev", true, 0.2 + 0.6 * rpmK, PITCH[step])
  end
  if v.voices.idle then pcall(audio.volume, v.voices.idle, 0.6 * (1 - 0.7 * rpmK), 0.1); pcall(audio.move, v.voices.idle, s.pos) end
  if v.voices.drive then pcall(audio.volume, v.voices.drive, 0.15 + 0.7 * rpmK, 0.1); pcall(audio.move, v.voices.drive, s.pos) end
  if v.braking and not v.skidding then
    v.skidding = true
    sound(v, "brake", "cb.vehicle.brake", false, math.min(1.2, 0.4 + speed / 15))
  elseif not v.braking then v.skidding = nil end
end

hook.Add("Think", "cb.vehicles", function(dt)
  for i = #drops, 1, -1 do
    local d = drops[i]
    d.pos = d.pos - Vec(0, FALL * dt, 0)
    if d.pos.y <= d.ground + 0.05 then
      if d.inst then models.remove(d.inst) end
      if d.chute then models.remove(d.chute) end
      table.remove(drops, i)
      local name = modelOf(d.key)
      local opts = { yaw = d.yaw }
      for k, v in pairs(items[d.key].vehicle or {}) do opts[k] = v end -- (the pickup's bed: bed, bedFloor, bedWall, mass)
      -- the windows see-through (vehicle.spawn alpha; a material that is not there is skipped). Window: the pickup's painted
      -- windows, cut into their own material as it loads (model_cuts.json, Kees 9 Dec "a cutout in this one")
      opts.alpha = { Glass = 0.3, Window = 0.3 }
      local id, why = vehicle.spawn(name, Vec(d.pos.x, d.ground + 0.4, d.pos.z), opts)
      if not id then
        print("vehicles.lua: the " .. d.key .. " could not be made: " .. tostring(why))
      else
        local v = { id = id, key = d.key, team = d.team, bed = items[d.key].bed_crates and {} or nil }
        landed[#landed + 1] = v
        rideButton(v)
        print(string.format("vehicles.lua: the %s landed for %s (vehicle %d)", d.key, d.team, id))
        hook.Run("CbVehicleLanded", d.team, d.key, id, d.pos)
      end
    else
      if d.inst then models.move(d.inst, d.pos, d.yaw) end
      if d.chute then
        if shared.cb.swayChute then shared.cb.swayChute(d.chute, d.pos + Vec(0, 1.2, 0), d.seed or 0, CHUTE_SCALE, d.yaw)
        else models.move(d.chute, d.pos + Vec(0, 1.2, 0), 0, CHUTE_SCALE) end
      end
    end
  end
  -- pad Y (cb_ride) next to a vehicle gets in (its Ride button's press does the same)
  if not riding and not pending and input.pressed("cb_ride") and not (shared.cb.inShop and shared.cb.inShop("p1")) then
    local v = player.position and nearest(player.position(), 3.0)
    if v and passengerOf ~= v then pending = v end
  end
  if pending and not riding then
    local v = pending
    pending = nil
    local ok, why = player.ride(v.id, { drive = false }) -- (this script drives: RT / LT, below)
    if not ok then print("vehicles.lua: can't get on: " .. tostring(why))
    else
      riding, v.since = v, khy.time() -- this press got on; the next one gets off
      if v.button then button.remove(v.button); v.button = nil end
      sound(v, "start", "cb.vehicle.start", false, 0.8)
      print(string.format("vehicles.lua: p1 rides the %s", v.key))
    end
  end
  -- crates in a truck's bed: in and out at the tailgate, and riding along
  for _, v in ipairs(landed) do
    local bc = v.bed and items[v.key].bed_crates
    if bc then
      local s = vehicle.state(v.id)
      local fwd = s.forward or Vec(math.sin(math.rad(s.yaw or 0)), 0, math.cos(math.rad(s.yaw or 0)))
      local right = s.right or Vec(fwd.z, 0, -fwd.x)
      local tail = s.pos + fwd * (bc.rear_m or -2.4)
      if not (riding and riding == v) then
        shared.cb.each(function(person)
          if not person.pressed("interact") or (shared.cb.inShop and shared.cb.inShop(person.id)) then return end
          local off = person.pos() - tail
          if Vec(off.x, 0, off.z):length() > (bc.reach_m or 2.2) then return end
          local carried = shared.cb.carriedCrate and shared.cb.carriedCrate(person.id)
          if carried and #v.bed < (bc.capacity or 4) then
            shared.cb.dropCarried(person.id)
            shared.cb.grab(carried, "bed" .. v.id)
            v.bed[#v.bed + 1] = carried
          elseif not carried and #v.bed > 0 then
            local c = table.remove(v.bed)
            shared.cb.release(c, tail - fwd * 0.6 + Vec(0, 0.8, 0), s.yaw or 0, Vec(0, 0, 0))
          end
        end)
      end
      local size, height = 0.7, 0.7
      if shared.cb.crateSize then size, height = shared.cb.crateSize() end
      for i, c in ipairs(v.bed) do -- two by two from the tailgate forward, then a second layer
        local k, layer = (i - 1) % 4, (i - 1) // 4
        local at = tail + fwd * (0.45 * size + (k // 2) * size * 1.05) + right * (((k % 2) - 0.5) * size * 1.05)
          + Vec(0, (bc.floor_m or 0.95) + height * (layer + 0.5), 0)
        shared.cb.showCarried(c, at, s.yaw or 0)
      end
    end
  end
  -- p1 at the wheel: RT / W throttle, LT / S brake then reverse, the stick steers, jump the handbrake
  if riding and player.riding and not player.riding() then -- (off by itself: the vehicle went)
    riding = nil
  end
  if riding then
    local s = vehicle.state(riding.id)
    local mx, my = input.axis("move")
    local gas = math.max(input.value("fire") or 0, math.max(0, my or 0))
    local back = math.max(input.value("aim") or 0, math.max(0, -(my or 0)))
    local speed = s.speed or 0
    local throttle, brake = gas, 0
    if back > 0.05 then
      if speed > 0.8 then throttle, brake = 0, back else throttle = -back end -- moving on: brake; stopped: reverse
    end
    vehicle.drive(riding.id, { throttle = throttle, brake = brake, steer = mx or 0, handBrake = input.held("jump") and 1 or 0 })
    riding.braking = (brake > 0.3 or input.held("jump")) and math.abs(speed) > 3
  end
  -- Y (or E) gets off: clear of the vehicle, a unit out from its side
  if riding and khy.time() - (riding.since or 0) > 0.3 and (input.pressed("cb_ride") or input.pressed("interact")) then
    local v = riding
    vehicle.drive(v.id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 })
    player.ride()
    local spot, face = exitSpot(v, -1)
    if spot then player.teleport(spot, face) end
    print(string.format("vehicles.lua: p1 got off the %s", v.key))
    riding = nil
    rideButton(v)
  end
  -- player 2 in the second seat: in beside the driver, Y again out on the other side
  local p2 = shared.cb.people and shared.cb.people.p2
  if p2 and p2.playing and p2.playing() then
    if passengerOf then
      local v = passengerOf
      local s = vehicle.state(v.id)
      local bc = items[v.key].seat2 or {}
      local seat = (s.seat or s.pos) + (s.right or Vec(1, 0, 0)) * (bc.side_m or 0.75) - (s.up or Vec(0, 1, 0)) * (bc.down_m or 0.45)
      p2.teleport(seat)
      if p2.pressed("cb_ride") and khy.time() - (v.since2 or 0) > 0.3 then
        passengerOf = nil
        p2.still(false)
        local spot, face = exitSpot(v, 1)
        if spot then p2.teleport(spot, face) end
        print(string.format("vehicles.lua: p2 got out of the %s", v.key))
      end
    elseif p2.pressed("cb_ride") then
      local v = nearest(p2.pos(), 3.0)
      if v and items[v.key].seats ~= 1 then
        passengerOf, v.since2 = v, khy.time()
        p2.still(true)
        print(string.format("vehicles.lua: p2 sits beside in the %s", v.key))
      end
    end
  elseif passengerOf then passengerOf = nil end
  -- the engines' sounds
  for _, v in ipairs(landed) do engineSound(v, riding == v or passengerOf == v) end
end)
