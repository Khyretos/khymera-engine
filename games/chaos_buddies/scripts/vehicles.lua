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

-- Its "Ride" button (E for player 1, the engine's prompt). The press only asks; this script's Think gets on, so the
-- button is always added and removed here (a button belongs to the script that placed it).
local pending = nil
local function rideButton(v)
  if v.button then button.remove(v.button); v.button = nil end
  if not button then return end
  local s = vehicle.state(v.id)
  v.button = button.add { pos = s.pos + Vec(0, 0.6, 0), label = "Ride " .. items[v.key].label, reach = 2.4,
    press = function() pending = v end }
end
-- Player 1 gets on (what its Ride button does; proofs call it too).
shared.cb.rideVehicle = function(v) pending = v end

shared.cb.dropVehicle = function(team, key, at)
  local it = items[key]
  local base = bases[team]
  -- beside the pad, toward the gate, facing out of the base
  local out = base.gate and base.gate.out or Vec(1, 0, 0)
  local side = Vec(-out.z, 0, out.x)
  local spot = Vec(at.x, 0, at.z) + side * (it.land_beside_m or 4.5)
  local ground = groundUnder(Vec(spot.x, 30, spot.z))
  local d = { key = key, team = team, pos = Vec(spot.x, ground + (it.drop_m or 24), spot.z),
    yaw = math.deg(math.atan(out.x, out.z)), ground = ground }
  local name = modelOf(key)
  local m = name and models.load(name)
  if m then d.inst = models.spawn(m, { pos = d.pos, yaw = d.yaw }) end
  if chute then d.chute = models.spawn(chute, { pos = d.pos + Vec(0, 1.2, 0), scale = CHUTE_SCALE }) end
  drops[#drops + 1] = d
  print(string.format("vehicles.lua: a %s for %s comes down at %.1f %.1f %.1f", key, team, d.pos.x, d.pos.y, d.pos.z))
  return true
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
      local id, why = vehicle.spawn(name, Vec(d.pos.x, d.ground + 0.4, d.pos.z), { yaw = d.yaw })
      if not id then
        print("vehicles.lua: the " .. d.key .. " could not be made: " .. tostring(why))
      else
        local v = { id = id, key = d.key, team = d.team }
        landed[#landed + 1] = v
        rideButton(v)
        print(string.format("vehicles.lua: the %s landed for %s (vehicle %d)", d.key, d.team, id))
        hook.Run("CbVehicleLanded", d.team, d.key, id, d.pos)
      end
    else
      if d.inst then models.move(d.inst, d.pos, d.yaw) end
      if d.chute then models.move(d.chute, d.pos + Vec(0, 1.2, 0), 0, CHUTE_SCALE) end
    end
  end
  if pending and not riding then
    local v = pending
    pending = nil
    local ok, why = player.ride(v.id)
    if not ok then print("vehicles.lua: can't get on: " .. tostring(why))
    else
      riding, v.since = v, khy.time() -- this E got on; the next one gets off
      if v.button then button.remove(v.button); v.button = nil end
      print(string.format("vehicles.lua: p1 rides the %s", v.key))
    end
  end
  -- E on the bike gets off
  if riding and khy.time() - (riding.since or 0) > 0.3 and input.pressed("interact") then
    player.ride()
    print(string.format("vehicles.lua: p1 got off the %s", riding.key))
    local v = riding
    riding = nil
    rideButton(v)
  end
end)
