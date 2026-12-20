-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- vehicles.lua: vehicles ordered at the computer (Kees 2026-11-28: "do the boxes, break them, and then you see
-- the vehicle coming in with the parachutes"). An item of class VEHICLE (data/items.json "motorbike") is not held:
-- when its crates are broken it falls by parachute from drop_m, lands land_beside_m beside the pad and becomes a
-- real vehicle (vehicle.spawn, docs/VEHICLES.md "From Lua"). E next to it gets on (player.ride), E again gets off.
--
--   shared.cb.dropVehicle(team, key, at) -> true, where it lands   (items.lua calls it for an ordered vehicle)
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
-- (Kees 15 Dec 22:19: "a vehicle launches with the regular white parachute": data/crates.json parachute_vehicle_model and
-- parachute_vehicle_texture; the crates have the small one now)
local chute = models.load(crates.parachute_vehicle_model or "POLYGON_BattleRoyale/SM_Prop_Parachute_01", { twoSided = true })
local CHUTE_TEX = crates.parachute_vehicle_texture or ""
local CHUTE_SCALE = chute and shared.cb.fitScale and shared.cb.fitScale(chute, Vec(4, 3.5, 4), "parachute model") or 1

-- Its kind in data/vehicles.json (G942, the engine's vehicle.kind): the model, the stand-in and the handling.
-- items.json's "vehicle" names it (the item's own key when it says nothing more).
local function kindName(key)
  local it = items[key] or {}
  return type(it.vehicle) == "string" and it.vehicle or key
end
local function kindOf(key)
  return vehicle.kind and vehicle.kind(kindName(key)) or nil
end

-- The model a vehicle is made from: the pack's when installed, else the stand-in (said once).
local chosen = {} -- its kind's model -> the model drawn
local function modelOf(key)
  local k = kindOf(key)
  local want = k and (k.model or k.standin)
  if not want then
    if chosen["none:" .. key] == nil then chosen["none:" .. key] = false; print("vehicles.lua: no vehicle kind " .. kindName(key) .. " in data/vehicles.json") end
    return nil
  end
  if chosen[want] == nil then
    if k.model and models.load(k.model) then chosen[want] = k.model
    else
      chosen[want] = k.standin or false
      print(string.format("vehicles.lua: %s is not installed; the stand-in %s shows", tostring(k.model), tostring(k.standin)))
    end
  end
  return chosen[want] or nil
end

local function groundUnder(pos)
  local hit = physics.raycast(pos + Vec(0, 1, 0), Vec(0, -1, 0), 80)
  return hit and hit.pos and hit.pos.y or 0
end

local drops = {}    -- falling: {key, team, pos, yaw, ground, inst, chute}
local landed = {}   -- on the ground: {id, key, team, button}
shared.cb.vehicles = landed
local riding = nil  -- the landed record player 1 sits on
local netSeq = 0    -- each drop's number, the same on every PC online (the host's)
local startDrop, wreck -- (below)
local sound, engineSound -- (below) the vehicles' sounds

-- Its "Ride" button (E for player 1, the engine's prompt). The press only asks; this script's Think gets on, so the
-- button is always added and removed here (a button belongs to the script that placed it).
local pending = nil
-- (Kees 16 Dec 00:33: "being close to the vehicle makes me able to interact and mount it"; still only the right side
-- worked): no look needed now (ENTRY_DEG 180), ENTRY_M 1.0 from the body. The box is the vehicle's own half sizes from
-- items.json (half_width_m, half_length_m) on its world axes: vehicle.state bodyMin/bodyMax are in MODEL space with the
-- engine's turn of the model (G305), not along s.right/s.forward, so the old box could lie turned [theory: why one side].
local ENTRY = tune.table("vehicle_entry", { ENTRY_M = 1.0, ENTRY_DEG = 180 }, "Vehicles: getting in")
local function rideButton(v)
  if v.button then
    if shared.cb.outlineShapes then shared.cb.outlineShapes[v.button] = nil end
    button.remove(v.button); v.button = nil
  end
  if not button then return end
  local s = vehicle.state(v.id)
  -- (Kees 16 Dec 00:33: get in from anywhere close): the button in its middle, reaching past its longest side by
  -- ENTRY_M (it was at a truck's driver's door, 1.5 m: only that side showed "Get in")
  local it = items[v.key]
  local at = s.pos
  local reach = math.max(it.half_length_m or (it.bed_crates and 2.6 or 1.1), it.half_width_m or 0.5) + ENTRY.ENTRY_M
  v.button = button.add { pos = at + Vec(0, 0.6, 0), label = "Ride " .. items[v.key].label, reach = reach,
    press = function()
      -- at a loaded truck's tailgate E takes a crate out (below), not a ride
      local bc = v.bed and #v.bed > 0 and items[v.key].bed_crates
      if bc and player.position then
        local st = vehicle.state(v.id)
        local off = player.position() - (st.pos + (st.forward or Vec(0, 0, 1)) * (bc.rear_m or -2.4))
        if Vec(off.x, 0, off.z):length() <= (bc.reach_m or 2.2) then return end
      end
      pending = v
    end }
  -- one prompt (Kees 9 Dec 21:59 "the double interface again"): the standard pickup callout (outline.lua) points at the
  -- vehicle and says "Y  Get in" with its health; the engine's own "E Ride" prompt stays off
  if callout and button.prompt then button.prompt(v.button, false) end
  shared.cb.outlineShapes = shared.cb.outlineShapes or {}
  shared.cb.outlineShapes[v.button] = function()
    local ok, st = pcall(vehicle.state, v.id)
    if not (ok and st and st.pos) then return nil end
    local it = items[v.key]
    local cond = v.hp and string.format("%d%%", math.floor(100 * v.hp / (it.health or 1) + 0.5)) or nil
    return st.pos + Vec(0, 0.9, 0), Vec(it.half_width_m or 0.5, 0.8, it.half_length_m or 1.1), st.yaw or 0,
      it.label, "Get in", cond, "cb_ride"
  end
end
-- Player 1 gets on (what its Ride button does; proofs call it too).
shared.cb.rideVehicle = function(v) pending = v end
local offAsked = false
shared.cb.getOffAs = function() offAsked = true end -- (zz_proof's vehicle: what Y does, in this script's frame)

-- A spot inside the base, behind the garage door, where the vehicle's whole footprint is bare floor with nothing
-- standing in it (rays down from high, and across at knee and roof height); nearest the door first, then to the sides.
local function insideGarage(base, it)
  local gar = base.garage
  if not (gar and base.gate) then return nil end
  local out = base.gate.out
  local into = out * -1
  local side = Vec(-out.z, 0, out.x)
  local halfLen = it.half_length_m or 1.1
  local halfW = it.half_width_m or 0.5
  local floor = gar.pos.y - gar.size.y / 2
  local door = Vec(gar.pos.x, floor, gar.pos.z)
  local function bare(c)
    for _, f in ipairs({ -halfLen, 0, halfLen }) do
      for _, w in ipairs({ -halfW, halfW }) do
        local p = c + out * f + side * w
        local hit = physics.raycast(Vec(p.x, floor + 30, p.z), Vec(0, -1, 0), 40)
        if not (hit and hit.pos and math.abs(hit.pos.y - floor) < 0.35) then return false end
      end
    end
    for _, y in ipairs({ 0.5, 1.6 }) do
      local back = c + into * (halfLen + 0.3) + Vec(0, y, 0)
      for _, w in ipairs({ -halfW, 0, halfW }) do
        if physics.raycast(back + side * w, out, 2 * halfLen + 0.6) then return false end
      end
    end
    return true
  end
  for _, d in ipairs({ halfLen + 1.0, halfLen + 2.0, halfLen + 3.2 }) do
    for _, w in ipairs({ 0, -1.5, 1.5, -3, 3 }) do
      local c = door + into * d + side * w
      if bare(c) then return Vec(c.x, 0, c.z) end
    end
  end
  print("vehicles.lua: no bare floor behind the garage door; it lands beside the pad")
  return nil
end

-- The real vehicle, in its team's colour (made as the drop starts, or where it lands)
-- Dents (Kees 16 Dec 00:33: hitting trees and lamps "should deform the vehicle"): the engine's vehicle damage is on for
-- CB's vehicles, so a crash or a knocked-over lamp or tree dents the body (and takes some engine power off as it wears;
-- CB's own health, hurt() below, still decides when it is wrecked). KHY_OPTION_VEHICLE_DENTS=0: no dents (before).
local DENTS = khy.option("vehicle_dents") ~= "0"
local function makeVehicle(d, at, aloft)
  local opts = { yaw = d.yaw, mayFall = aloft == true } -- (aloft: the air drop, made up in the air: the test-run guards let it fall)
  -- the windows see-through (vehicle.spawn alpha; a material that is not there is skipped). Window: the pickup's painted
  -- windows, cut into their own material as it loads (model_cuts.json, Kees 9 Dec "a cutout in this one")
  opts.alpha = { Glass = 0.3, Window = 0.3 }
  opts.seeThrough = false -- (never faded by the camera: Kees 9 Dec 21:59 "he is semi-transparent")
  -- (G942: the model, its stand-in and the handling (the pickup's bed, mass, one gear, arcade grip) are its kind's in
  -- data/vehicles.json; these options go over them)
  local id, why = vehicle.spawnKind(kindName(d.key), at, opts)
  if not id then return nil, why end
  if DENTS and vehicle.damage then pcall(vehicle.damage, id, { on = true }) end
  -- in its team's colour (Kees 10 Dec 16:49): the body's paint, cut plain in model_cuts.json ("Paint"), painted
  -- like the buddies and drones; a model without that cut keeps its own look
  -- through the engine's paint slots (G448: materials Paint, Paint2, Paint3, Decal; model_cuts.json cuts the
  -- body's "Paint"): main = the team's main colour, secondary = its trim where a model has a Paint2 part
  local okC, main, trim = false, nil, nil
  if shared.cb.teamColour then okC, main, trim = pcall(shared.cb.teamColour, d.team) end
  if vehicle.paint and okC and main then
    local ok, p = pcall(vehicle.paint, id, { main = main, secondary = trim or false })
    if not ok or not p or #(p.slots or {}) == 0 then print("vehicles.lua: the " .. d.key .. " has no Paint part to colour") end
  end
  return id
end
-- Kees 15 Dec 21:35: "when the vehicle drops, it drops like 90 degrees off ... it shouldn't like suddenly reappear at a
-- rotated 90 degrees and with the color. It should already drop with the color" and "fall into place": the real
-- vehicle comes down under the chute from the start (vehicle.follow holds it on the way, upright, facing as it will
-- stand), painted; let go just over the ground, it drops and settles on its wheels. The old way (a plain model of it
-- falling, swapped for the vehicle on landing) is KHY_OPTION_VEHICLE_DROP=model.
local REAL_DROP = khy.option("vehicle_drop") ~= "model" and vehicle.follow ~= nil
local LET_GO_M = 0.6 -- m over the ground it is let go to fall into place

-- a drop's falling model and parachute (bought here, or the host's online)
startDrop = function(d)
  local name = modelOf(d.key)
  local m = name and models.load(name)
  if REAL_DROP then
    local id, why = makeVehicle(d, d.pos, true)
    if id then d.id = id else print("vehicles.lua: the falling " .. d.key .. " could not be made (" .. tostring(why) .. "): a model falls") end
  end
  if m and not d.id then d.inst = models.spawn(m, { pos = d.pos, yaw = d.yaw }) end
  if chute then d.chute = models.spawn(chute, { pos = d.pos + Vec(0, 1.2, 0), scale = CHUTE_SCALE }) end
  if d.chute and CHUTE_TEX ~= "" and models.texture then
    local ok, why = pcall(models.texture, d.chute, CHUTE_TEX)
    if ok and why ~= false and CHUTE_TEX:find("chute_white", 1, true) and models.color then pcall(models.color, d.chute, nil, Vec(1, 1, 1)) end
    if not ok or why == false then print("vehicles: parachute texture " .. CHUTE_TEX .. " not used: " .. tostring(why)); CHUTE_TEX = "" end
  end
  if d.chute and models.seeThrough then models.seeThrough(d.chute, false) end -- (G117: the see-through never hides a parachute)
  drops[#drops + 1] = d
end

shared.cb.dropVehicle = function(team, key, at)
  if shared.cb.hostDecides then print("vehicles.lua: online, the host drops the vehicles"); return end
  local it = items[key]
  if not it then print('vehicles.lua: no item ' .. tostring(key)); return end
  local base = bases[team]
  -- inside the base, in front of the garage door and facing it, so it drives out when the door rolls up (Kees 9 Dec
  -- 21:59: "the truck should land inside the base ... go from inside outside of the base"); else beside the pad
  local out = base.gate and base.gate.out or Vec(1, 0, 0)
  local side = Vec(-out.z, 0, out.x)
  local spot = nil
  -- a free parking bay first (base_parking.lua, Kees 10 Dec): none of the team's vehicles or drops on it
  for _, bay in ipairs(shared.cb.parkingBays and shared.cb.parkingBays(team) or {}) do
    local taken = false
    for _, rec in ipairs(landed) do
      local ok, st = pcall(vehicle.state, rec.id)
      if ok and st and st.pos and Vec(st.pos.x - bay.pos.x, 0, st.pos.z - bay.pos.z):length() < 1.6 then taken = true break end
    end
    for _, dd in ipairs(drops) do
      if Vec(dd.pos.x - bay.pos.x, 0, dd.pos.z - bay.pos.z):length() < 1.6 then taken = true break end
    end
    if not taken then spot = bay.pos break end
  end
  spot = spot or insideGarage(base, it) or (Vec(at.x, 0, at.z) + side * (it.land_beside_m or 4.5))
  local ground = groundUnder(Vec(spot.x, 30, spot.z))
  -- (bought, it comes down in about 3 s like any order, Kees 2026-12-09: drop_m at the crates' fall speed)
  netSeq = netSeq + 1
  local d = { key = key, team = team, pos = Vec(spot.x, ground + math.min(it.drop_m or 24, FALL * 3), spot.z),
    yaw = math.deg(math.atan(out.x, out.z)), ground = ground, seed = math.random() * 6, nid = netSeq }
  startDrop(d)
  print(string.format("vehicles.lua: a %s for %s comes down at %.1f %.1f %.1f", key, team, d.pos.x, d.pos.y, d.pos.z))
  hook.Run("CbVehicleDrop", d.nid, team, key, d.pos, d.yaw, d.ground) -- (online.lua: the host's drop on every PC)
  return true, Vec(spot.x, ground, spot.z) -- (where it lands: zz_proof.lua's vehicle proof stands clear of it, G748)
end
-- Online (Kees 13 Dec, the friends demo: vehicles on every PC): the host's drop comes down here too, with the host's
-- number for it (nid); it lands as this PC's own copy, which follows whoever drives it (online.lua "cb.vst")
shared.cb.netVehicles = {
  drop = function(nid, team, key, pos, yaw, ground)
    if not items[key] then return end
    for _, d in ipairs(drops) do if d.nid == nid then return end end
    for _, v in ipairs(landed) do if v.nid == nid then return end end
    startDrop({ key = key, team = team, pos = pos, yaw = yaw or 0, ground = ground or 0, seed = math.random() * 6, nid = nid })
    print(string.format("vehicles.lua: the host's %s for %s comes down here too (net %d)", key, team, nid))
  end,
  byNid = function(nid) for _, v in ipairs(landed) do if v.nid == nid then return v end end end,
  landed = function() return landed end,
  driving = function() return riding end, -- the one player 1 drives here
  wreck = function(nid) for _, v in ipairs(landed) do if v.nid == nid and not v.dead then v.dead = true; wreck(v, "the host") return end end end,
}

-- a pedal: how far the controller trigger bound to `a` is pushed, on its own (0 under a small dead zone); the keyboard
-- drives with W / S (the move axis)
local function pedal(a)
  local ok, v = pcall(input.value, a, "pad")
  v = ok and tonumber(v) or 0
  return v >= 0.06 and v or 0
end

-- pad Y gets in and out (pad X stays interact; keyboard E does both, as before)
input.define("cb_ride", "Get in / out of a vehicle", nil, "y")
-- Passengers (players 2 to 4, G607): person id -> {v = the landed record they sit in, slot, since}. Slot 1 beside the
-- driver (items.json seat2), slots 2 and 3 in a truck's open bed (bed_crates: left and right, a metre in from the
-- tailgate, on its floor) [theory: where the feet go in the bed, a PC picture decides].
local passengers = {}
-- proofs (G607, KHY_OPTION_PROOF=ride4): what player N's Y next to a vehicle does, on the next frame
local boardNow = {}
shared.cb.boardAs = function(pid) boardNow[pid] = true end
local function passengerIn(v)
  for _, r in pairs(passengers) do if r.v == v then return true end end
  return false
end
local function freeSlot(v)
  local it = items[v.key] or {}
  local taken = {}
  for _, r in pairs(passengers) do if r.v == v then taken[r.slot] = true end end
  if it.seats ~= 1 and not taken[1] then return 1 end
  if it.bed_crates then
    for slot = 2, 3 do if not taken[slot] then return slot end end
  end
  return nil
end
local function seatOf(v, slot)
  local s = vehicle.state(v.id)
  local it = items[v.key] or {}
  local up = s.up or Vec(0, 1, 0)
  local fwd = s.forward or Vec(math.sin(math.rad(s.yaw or 0)), 0, math.cos(math.rad(s.yaw or 0)))
  local right = s.right or Vec(fwd.z, 0, -fwd.x)
  if slot == 1 then
    local bc = it.seat2 or {}
    return (s.seat or s.pos) + right * (bc.side_m or 0.75) - up * (bc.down_m or 0.45)
  end
  local bc = it.bed_crates or {}
  local tail = s.pos + fwd * (bc.rear_m or -2.4)
  return tail + fwd * 1.0 + right * (slot == 2 and -0.45 or 0.45) + up * (bc.floor_m or 0.95)
end

-- The motorbike (G541, Kees 10 Dec 21:53-21:56: no balancing wobble, it leans into curves, you only fall on a very deep
-- curve or a hit, "a button ... put it back straight"). The engine's arcade bike does the riding (items.json motorbike
-- "vehicle": lean 45 + arcade; HARD's G541, fallOnlyOver/leanRate left at the engine defaults); here only Y next to a fallen bike stands it back up
-- (vehicle.state(id).fallen, vehicle.upright(id)) instead of getting on. Without those (an older engine) Y gets on as before.
local function standUpIfFallen(v)
  if not (vehicle.upright and v) then return false end
  local ok, st = pcall(vehicle.state, v.id)
  if not (ok and st and st.fallen) then return false end
  vehicle.upright(v.id)
  print(string.format("vehicles.lua: the %s stood back up (Y beside it)", v.key))
  return true
end

local function nearest(pos, reach)
  local best, bestD = nil, reach
  for _, v in ipairs(landed) do
    local s = vehicle.state(v.id)
    local d = Vec(s.pos.x - pos.x, 0, s.pos.z - pos.z):length()
    if d < bestD then best, bestD = v, d end
  end
  return best
end
-- Kees 15 Dec 21:35: "I can only get in the car from the right side ... when you're in range ... very close to it ... and
-- you're looking at it, that you can actually mount it. It should not be dependent on the location": the vehicle whose
-- body box (vehicle.state bodyMin/bodyMax, its own axes) is within ENTRY_M of you and in front of where you look
-- (within ENTRY_DEG of the look, flat), from any side. KHY_OPTION_ENTRY_ANY_SIDE=0: the old 3 m round its middle (pad Y)
-- and the driver's door button (E) only.
local ANY_SIDE = khy.option("entry_any_side") ~= "0"
local function touching(pos, look)
  local best, bestD = nil, ENTRY.ENTRY_M
  for _, v in ipairs(landed) do
    local ok, s = pcall(vehicle.state, v.id)
    if ok and s and s.pos and s.right and s.forward and s.up then
      local it = items[v.key] or {}
      local hw, hl = it.half_width_m or (it.bed_crates and 1.0 or 0.4), it.half_length_m or (it.bed_crates and 2.6 or 1.1)
      local function closest(p)
        local d = p - s.pos
        local l = Vec(d:dot(s.right), d:dot(s.up), d:dot(s.forward))
        local c = Vec(math.max(-hw, math.min(hw, l.x)), math.max(0, math.min(1.8, l.y)), math.max(-hl, math.min(hl, l.z)))
        return s.pos + s.right * c.x + s.up * c.y + s.forward * c.z
      end
      local waist = pos + Vec(0, 0.9, 0)
      local near = closest(waist)
      local d = (near - waist):length()
      local flat = Vec(near.x - waist.x, 0, near.z - waist.z)
      local lookFlat = look and Vec(look.x, 0, look.z) or nil
      local facing = d < 0.05 or not (lookFlat and lookFlat:length() > 1e-3 and flat:length() > 1e-3)
        or math.deg(math.acos(math.max(-1, math.min(1, flat:normalized():dot(lookFlat:normalized()))))) <= ENTRY.ENTRY_DEG
      if d <= bestD and facing then best, bestD = v, d end
    end
  end
  return best
end
shared.cb.touchingVehicle = function(pos, look) return touching(pos, look) end -- (zz_truckcheck.lua: what E and Y find)
shared.cb.entryTune = ENTRY
local function lookOf()
  local p1 = shared.cb.people and shared.cb.people.p1
  if p1 and p1.eye then local _, dir = p1.eye(); return dir end
  return nil
end

shared.cb.inVehicle = function(pid)
  if pid == "p1" or pid == nil then if riding then return true end end
  return pid ~= nil and passengers[pid] ~= nil
end
-- the vehicle someone sits in (p1 drives, players 2 to 4 ride along), for its card (ally_hud.lua): {key, team, hp, bed, hurtAt} or nil
shared.cb.myVehicle = function(pid)
  if pid == "p1" or pid == nil then return riding end
  local r = pid and passengers[pid]
  return r and r.v or nil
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
  -- (G541, BUILD b302d76a4: in a wall corner all four were blocked and you were put 2.2 m over the side, standing in the
  -- air) then the corners between them and further out, before the drop from above
  for _, k in ipairs({ 1.5, 2.2 }) do
    for _, a in ipairs({ right * side + fwd * -1, right * -side + fwd * -1, right * side + fwd, right * -side + fwd }) do
      tries[#tries + 1] = Vec(a.x, 0, a.z):normalized() * ((half + halfLen) * 0.5 + out * k)
    end
    tries[#tries + 1] = right * side * (half + out * k)
    tries[#tries + 1] = right * -side * (half + out * k)
  end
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
  print(string.format("vehicles.lua: no clear ground round the %s to get off onto: over its side, dropping clear", tostring(v.key)))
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

-- Health (Kees 9 Dec 21:59: "the truck would have health as well ... next to your health, like maybe with a car
-- icon"): items.json "health" points; shots, blasts and swings that reach it take them off, so do crashes; at 0 it
-- blows up and whoever sits in it is put out beside it. hud.lua shows it by your health while your team has one.
local VK = tune.table("vehicleHealth", {
  SHOT = 0.6,    -- x a shot's person damage
  BLAST = 3.0,   -- x a blast's person damage (C4, rockets, grenades), full at its middle
  MELEE = 1.0,   -- x a swing's person damage
  CRASH = 12,    -- points per m/s of speed lost in one step past CRASH_FROM
  CRASH_FROM = 6, -- m/s lost at once before a crash costs anything
}, "Vehicle health")
wreck = function(v, who)
  local st = vehicle.state(v.id)
  local at = st and st.pos or Vec(0, 0, 0)
  print(string.format("vehicles.lua: the %s of %s is wrecked (%s)", v.key, v.team, tostring(who)))
  if riding == v then
    player.ride()
    local spot, face = exitSpot(v, -1)
    if spot then player.teleport(spot, face) end
    riding = nil
  end
  local people = shared.cb.people or {}
  for pid, r in pairs(passengers) do
    if r.v == v then
      passengers[pid] = nil
      local q = people[pid]
      if q then
        q.still(false)
        local spot, face = exitSpot(v, 1)
        if spot then q.teleport(spot, face) end
      end
    end
  end
  if fx then fx.play("explosion", at + Vec(0, 0.8, 0), { scale = 1.6 }) end
  shared.cb.sfx("blast_thump", at, 1, "Metal")
  shared.cb.sfx("metal_hit", at, 1, "Metal")
  if camera and camera.shake then camera.shake(0.5, 0.4) end
  for _, c in ipairs(v.bed or {}) do
    shared.cb.release(c, at + Vec(math.random() - 0.5, 1.6, math.random() - 0.5), 0, Vec(math.random() * 4 - 2, 4, math.random() * 4 - 2))
  end
  v.bed = nil
  if v.button then
    if shared.cb.outlineShapes then shared.cb.outlineShapes[v.button] = nil end
    button.remove(v.button); v.button = nil
  end
  if v.voices then for _, h in pairs(v.voices) do pcall(audio.stop, h, 0.2) end end
  pcall(vehicle.remove, v.id)
  for i, w in ipairs(landed) do if w == v then table.remove(landed, i) break end end
  hook.Run("CbVehicleWrecked", v.team, v.key, at, v.nid)
end
local function hurt(v, amount, who)
  if not v.hp or amount <= 0 or v.dead then return end
  if shared.cb.hostDecides then return end -- a joiner: the host's vehicle takes the damage and says when it is wrecked
  v.hp = math.max(0, v.hp - amount)
  v.hurtAt = khy.time()
  if v.hp <= 0 then v.dead = true; wreck(v, who) end
end
-- what reaches a vehicle: within `reach` of its body (a box round its middle, half_length/half_width)
local function each(at, reach, fn)
  for i = #landed, 1, -1 do
    local v = landed[i]
    local ok, st = pcall(vehicle.state, v.id)
    if ok and st and st.pos then
      local it = items[v.key]
      local off = at - (st.pos + Vec(0, 0.8, 0))
      local fwd = st.forward and Vec(st.forward.x, 0, st.forward.z):normalized() or Vec(0, 0, 1)
      local right = Vec(fwd.z, 0, -fwd.x)
      local dx = math.max(0, math.abs(off:dot(right)) - (it.half_width_m or 0.5))
      local dz = math.max(0, math.abs(off:dot(fwd)) - (it.half_length_m or 1.1))
      local dy = math.max(0, math.abs(off.y) - 0.9)
      local d = math.sqrt(dx * dx + dy * dy + dz * dz)
      if d <= reach then fn(v, d) end
    end
  end
end
hook.Add("CbShot", "cb.vehicles.hurt", function(at, _, dmg, who)
  if at then each(at, 0.25, function(v) hurt(v, (dmg or 10) * VK.SHOT, who) end) end
end)
hook.Add("CbBlast", "cb.vehicles.hurt", function(at, reach, _, dmg, who)
  if not at then return end
  reach = reach or 2
  each(at, reach, function(v, d) hurt(v, (dmg or 20) * VK.BLAST * (1 - 0.6 * d / math.max(0.1, reach)), who) end)
end)
hook.Add("CbMelee", "cb.vehicles.hurt", function(from, dir, reach, dmg, _, who)
  if not (from and dir) then return end
  each(from + dir * ((reach or 2) * 0.5), (reach or 2) * 0.5, function(v) hurt(v, (dmg or 10) * VK.MELEE, who) end)
end)
-- for hud.lua: your team's vehicle health, 0..1, and its kind ("truck" / "bike"); nil without one
shared.cb.vehicleHealth = function(team)
  for _, v in ipairs(landed) do
    local it = items[v.key]
    if v.team == team and v.hp and it.health then return v.hp / it.health, it.bed_crates and "truck" or "bike", v.hurtAt end
  end
  return nil
end

-- Lamp posts and trees in a moving vehicle's way bend or fall (Kees 16 Dec 00:33, _knock.lua): its box grown by the way
-- it will go in the next 0.15 s, so the trunk is gone before the bumper gets there (the hit's dent comes from the
-- engine's vehicle damage as the bumper meets it)
local function knockAhead()
  local list = shared.cb.knockables
  if not list or #list == 0 then return end
  local K = shared.cb.knockTune or { MIN_MPS = 3 }
  for _, v in ipairs(landed) do
    local ok, st = pcall(vehicle.state, v.id)
    if ok and st and st.pos and st.forward and st.right and math.abs(st.speed or 0) >= K.MIN_MPS then
      local it = items[v.key] or {}
      local hw, hl = it.half_width_m or 0.5, it.half_length_m or 1.1
      local ahead = math.abs(st.speed) * 0.15 + 0.3
      local sign = st.speed >= 0 and 1 or -1
      for _, e in ipairs(list) do
        if not e.down and e.foot then
          local d = e.foot - st.pos
          local x, z = d:dot(st.right), d:dot(st.forward) * sign
          local r = e.radius or 0.3
          if math.abs(x) <= hw + r and z >= -hl - r and z <= hl + r + ahead and math.abs(d.y) < 3 then
            e.hit(st.forward * sign, math.abs(st.speed))
            -- the bumper dents where it meets the trunk (the trunk is gone before the bumper touches it, so the engine's
            -- own crash dent never comes): a hit at DENT_SHARE of the speed (BUILD 16 Dec: "truck dents 0" after a tree)
            if e.down and DENTS and vehicle.hit then -- (knocked over now; KHY_OPTION_KNOCK=0 leaves it up: the crash dents it)
              local cx = math.max(-hw * 0.8, math.min(hw * 0.8, x))
              local at = st.pos + st.forward * (sign * hl) + st.right * cx + (st.up or Vec(0, 1, 0)) * 0.7
              pcall(vehicle.hit, v.id, math.abs(st.speed) * (K.DENT_SHARE or 0.6), at, st.forward * -sign)
            end
          end
        end
      end
    end
  end
end

hook.Add("Think", "cb.vehicles", function(dt)
  knockAhead()
  -- crashes: speed lost at once
  for i = #landed, 1, -1 do
    local v = landed[i]
    local ok, st = pcall(vehicle.state, v.id)
    if ok and st and st.speed then
      local sp = math.abs(st.speed)
      if v.lastSpeed and v.lastSpeed - sp > VK.CRASH_FROM then hurt(v, (v.lastSpeed - sp - VK.CRASH_FROM) * VK.CRASH, "crash") end
      v.lastSpeed = sp
    end
  end
  for i = #drops, 1, -1 do
    local d = drops[i]
    d.pos = d.pos - Vec(0, FALL * dt, 0)
    if d.pos.y <= d.ground + (d.id and LET_GO_M or 0.05) then
      if d.inst then models.remove(d.inst) end
      if d.chute then models.remove(d.chute) end
      table.remove(drops, i)
      local id, why = d.id, nil
      if not id then id, why = makeVehicle(d, Vec(d.pos.x, d.ground + 0.4, d.pos.z)) end
      if not id then
        print("vehicles.lua: the " .. d.key .. " could not be made: " .. tostring(why))
      else
        local v = { id = id, key = d.key, team = d.team, bed = items[d.key].bed_crates and {} or nil, hp = items[d.key].health, nid = d.nid }
        landed[#landed + 1] = v
        if d.id then print(string.format("vehicles.lua: the %s let go %.1f m up, upright and painted: it drops onto its wheels", d.key, LET_GO_M)) end
        rideButton(v)
        print(string.format("vehicles.lua: the %s landed for %s (vehicle %d)", d.key, d.team, id))
        hook.Run("CbVehicleLanded", d.team, d.key, id, d.pos)
      end
    else
      if d.id then
        local r = math.rad(d.yaw or 0)
        pcall(vehicle.follow, d.id, d.pos, Vec(math.sin(r), 0, math.cos(r)), Vec(0, 1, 0), Vec(0, -FALL, 0))
      end
      if d.inst then models.move(d.inst, d.pos, d.yaw) end
      if d.chute then
        if shared.cb.swayChute then shared.cb.swayChute(d.chute, d.pos + Vec(0, 1.2, 0), d.seed or 0, CHUTE_SCALE, d.yaw)
        else models.move(d.chute, d.pos + Vec(0, 1.2, 0), 0, CHUTE_SCALE) end
      end
    end
  end
  -- pad Y (cb_ride) next to a vehicle gets in (its Ride button's press does the same)
  if not riding and not pending and input.pressed("cb_ride") and not (shared.cb.inShop and shared.cb.inShop("p1"))
     and not (shared.cb.ringOpen and shared.cb.ringOpen("p1")) then
    local v = player.position and (ANY_SIDE and touching(player.position(), lookOf()) or (not ANY_SIDE and nearest(player.position(), 3.0)))
    if v then pending = v end
  end
  -- E (interact) touching a vehicle and looking at it gets in from any side, as Y (not with a crate in your arms: E at a
  -- truck's tailgate loads it, below)
  if ANY_SIDE and not riding and not pending and input.pressed("interact") and player.position
     and not (shared.cb.carriedCrate and shared.cb.carriedCrate("p1"))
     and not (shared.cb.inShop and shared.cb.inShop("p1")) and not (shared.cb.ringOpen and shared.cb.ringOpen("p1")) then
    local v = touching(player.position(), lookOf())
    local bc = v and v.bed and #v.bed > 0 and items[v.key].bed_crates
    if bc then -- (at the tailgate of a loaded truck E takes a crate out, below: not also a ride)
      local st = vehicle.state(v.id)
      local fwd = st.forward or Vec(0, 0, 1)
      local off = player.position() - (st.pos + fwd * (bc.rear_m or -2.4))
      if Vec(off.x, 0, off.z):length() <= (bc.reach_m or 2.2) then v = nil end
    end
    if v then pending = v; print(string.format("vehicles.lua: p1 gets in the %s from where it stands (touching, looking at it)", v.key)) end
  end
  if pending and not riding and standUpIfFallen(pending) then pending = nil end -- (a fallen bike: this press rights it)
  if pending and not riding then
    local v = pending
    pending = nil
    local ok, why = player.ride(v.id, { drive = false }) -- (this script drives: RT / LT, below)
    if not ok then print("vehicles.lua: can't get on: " .. tostring(why))
    else
      riding, v.since = v, khy.time() -- this press got on; the next one gets off
      if v.button then
        if shared.cb.outlineShapes then shared.cb.outlineShapes[v.button] = nil end
        button.remove(v.button); v.button = nil
      end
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
          if not person.pressed("interact") or (shared.cb.inShop and shared.cb.inShop(person.id))
             or (shared.cb.ringOpen and shared.cb.ringOpen(person.id)) then return end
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
    -- the triggers read on their own (input.value(a, "pad")): the plain value is any binding's, and one still reading
    -- down kept the truck accelerating after RT was let go (Kees 9 Dec 21:59, the same as R2 never letting go)
    local gas = math.max(pedal("fire"), math.max(0, my or 0))
    local back = math.max(pedal("aim"), math.max(0, -(my or 0)))
    local auto = shared.cb.autoDrive -- (zz_netcheck.lua's unattended 2-PC run: a few seconds of gas and steer, no pad)
    if auto and khy.time() < (auto.till or 0) then gas, back, mx = auto.throttle or 0, 0, auto.steer or 0 end
    local speed = s.speed or 0
    local throttle, brake = gas, 0
    if back > 0.05 then
      if speed > 0.8 then throttle, brake = 0, back else throttle = -back end -- moving on: brake; stopped: reverse
    end
    vehicle.drive(riding.id, { throttle = throttle, brake = brake, steer = mx or 0, handBrake = input.held("jump") and 1 or 0 })
    riding.braking = (brake > 0.3 or input.held("jump")) and math.abs(speed) > 3
  end
  -- Y (or E) gets off: clear of the vehicle, a unit out from its side
  local offNow = offAsked
  offAsked = false
  if riding and khy.time() - (riding.since or 0) > 0.3 and (offNow or input.pressed("cb_ride") or input.pressed("interact")) then
    local v = riding
    vehicle.drive(v.id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 })
    player.ride()
    local spot, face = exitSpot(v, -1)
    if spot then player.teleport(spot, face) end
    print(string.format("vehicles.lua: p1 got off the %s", v.key))
    riding = nil
    rideButton(v)
  end
  -- players 2 to 4 ride along (G607): Y next to a vehicle takes the next free seat (beside the driver, then the bed),
  -- Y again gets out on the passenger's side
  local people = shared.cb.people or {}
  for i = 2, 4 do
    local pid = "p" .. i
    local q = people[pid]
    local r = passengers[pid]
    if not (q and q.playing and q.playing()) then
      passengers[pid] = nil
    elseif r and not vehicle.state(r.v.id) then
      passengers[pid] = nil -- (the vehicle is gone)
      q.still(false)
    elseif r then
      -- (no facing: their camera stays theirs; seated: the seat is inside the vehicle, not a spawn for the test-run
      -- guard, BUILD 1bad4bd02 ride4)
      q.teleport((seatOf(r.v, r.slot)), nil, { seated = true })
      if q.pressed("cb_ride") and khy.time() - r.since > 0.3 then
        passengers[pid] = nil
        q.still(false)
        local spot, out = exitSpot(r.v, 1)
        if spot then q.teleport(spot, out) end
        print(string.format("vehicles.lua: %s got out of the %s", pid, r.v.key))
      end
    elseif q.pressed("cb_ride") or boardNow[pid] then
      boardNow[pid] = nil
      local v = nearest(q.pos(), 3.0)
      local slot = v and freeSlot(v)
      if slot then
        passengers[pid] = { v = v, slot = slot, since = khy.time() }
        q.still(true)
        print(string.format("vehicles.lua: %s rides in the %s (%s)", pid, v.key, slot == 1 and "beside the driver" or "in the bed"))
      end
    end
  end
  -- the engines' sounds
  for _, v in ipairs(landed) do engineSound(v, riding == v or passengerIn(v)) end
end)
