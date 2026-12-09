-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- drone.lua: the crate drone (Kees 2026-11-23, D13, docs/SPEC.md "Right
-- after the MVP", TASKS 2.0). Built at the computer like an item; use it
-- (fire) and it takes off. By itself it flies to the nearest loose crate,
-- lifts it, carries it over the walls to its team's pad and lets it down,
-- one crate at a time, until something hits it: one slap, shot, hammer or
-- blast brings it down and it drops what it carries. One drone a team.
--
--   shared.cb.launchDrone(team, from, who) -> true when it took off
--   shared.cb.drones                       team -> the drone record ({pos, state, crate})
--   hook "CbDroneDown" (team, pos, why)
--
-- Model POLYGON_Spy_Kit SK_Prop_Drone_01 (a dark box stands in without the
-- pack). Numbers: data/items.json "drone".
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local items = assert(shared.cb.file("items"))
local D = items.drone or {}
local SPEED = D.speed_mps or 4.5      -- flying
local CRUISE = D.cruise_m or 6.5      -- over the 4.5 m walls
local LIFT = D.lift_m or 1.1          -- above a crate when it hooks it
local HIT_R = D.hit_m or 0.9          -- how near a hit must be to count
local GRAVITY = 9.81
local DEBUG = khy.option and khy.option("proof") == "drone" -- a line a second while filming

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then return end

local drones = {}
shared.cb.drones = drones

local droneModel, droneScale = nil, 1
local function look(d)
  if droneModel == nil then
    droneModel = models and models.load(D.model or "POLYGON_Spy_Kit/SK_Prop_Drone_01") or false
    -- (D.scale or 1) per axis, then no bigger than a drone (_fit.lua: some pack models import far too big)
    local s = D.scale or 1
    local fit = droneModel and shared.cb.fitScale and shared.cb.fitScale(droneModel, Vec(1.2 / s, 0.6 / s, 1.2 / s), "drone model") or 1
    droneScale = type(fit) == "number" and s * fit or fit * s
  end
  if droneModel then
    if not d.inst then d.inst = models.spawn(droneModel, { pos = d.pos, scale = droneScale }) end
    if d.inst then models.move(d.inst, d.pos, d.yaw, droneScale) return end
  end
  -- the stand-in box is made again only after it moved 0.25 m: one made and
  -- removed in the same frame is never drawn (cloud frames 2026-11-25)
  if d.box and d.boxAt and (d.boxAt - d.pos):length() < 0.25 then return end
  if d.box then physics.remove(d.box) end
  d.boxAt = d.pos
  d.box = physics.box { pos = d.pos, size = Vec(0.7, 0.2, 0.7), static = true, yaw = d.yaw,
    color = d.team == "red" and Vec(0.95, 0.85, 0.2) or Vec(0.2, 0.85, 0.95) }
end
local function hide(d)
  if d.inst then models.remove(d.inst); d.inst = nil end
  if d.box then physics.remove(d.box); d.box = nil end
end

shared.cb.launchDrone = function(team, from, who)
  if drones[team] then return false end
  drones[team] = { team = team, pos = from, yaw = 0, state = "seek", who = who, wait = 0 }
  look(drones[team])
  print(string.format("drone: the %s drone takes off", team))
  return true
end

-- The nearest crate lying loose (not on a pad, not carried, not under a chute).
local function nearestCrate(d)
  local best, bestD
  for c in pairs(shared.cb.crates or {}) do
    if c.state == "rest" and not c.claimed then
      local dist = (c.pos - d.pos):length()
      if not bestD or dist < bestD then best, bestD = c, dist end
    end
  end
  return best
end

-- One step toward a point at our speed; true when there.
local function flyTo(d, to, dt)
  local off = to - d.pos
  local len = off:length()
  if len < 0.15 then d.pos = to return true end
  local flat = Vec(off.x, 0, off.z)
  if flat:length() > 0.2 then d.yaw = math.deg(math.atan(flat.x, flat.z)) end
  d.pos = d.pos + off / len * math.min(len, SPEED * dt)
  return false
end

local function down(d, why)
  if d.state == "fall" then return end
  print(string.format("drone: the %s drone is down (%s)", d.team, why))
  if d.crate then
    d.crate.claimed = nil
    shared.cb.release(d.crate, d.crate.pos, nil, Vec(0, -1, 0))
    d.crate = nil
  end
  if d.target then d.target.claimed = nil; d.target = nil end
  d.state, d.vel = "fall", Vec(0, 0, 0)
  if fx then fx.play("sparks", d.pos) end
  shared.cb.sfx("metal_hit", d.pos, 0.7, "Metal")
  hook.Run("CbDroneDown", d.team, d.pos, why)
end

hook.Add("Tick", "cb.drone", function(dt)
  for team, d in pairs(drones) do
    local base = bases[team]
    if d.state == "fall" then
      d.vel = d.vel + Vec(0, -GRAVITY * dt, 0)
      d.pos = d.pos + d.vel * dt
      d.yaw = d.yaw + 400 * dt
      local ground = physics.raycast(d.pos + Vec(0, 0.3, 0), Vec(0, -1, 0), 0.4)
      if ground or d.pos.y < 0.1 then
        if fx then fx.play("dust", d.pos, { scale = 0.6 }) end
        hide(d)
        drones[team] = nil
        print("drone: wrecked on the ground")
      end
    elseif d.state == "seek" then
      -- up to cruise height, then over the nearest loose crate
      if not d.target or d.target.state ~= "rest" then
        if d.target then d.target.claimed = nil end
        d.target = nearestCrate(d)
        if d.target then d.target.claimed = team end
      end
      local c = d.target
      if c then
        local above = Vec(c.pos.x, CRUISE, c.pos.z)
        if d.pos.y < CRUISE - 0.3 and (Vec(d.pos.x, 0, d.pos.z) - Vec(c.pos.x, 0, c.pos.z)):length() > 1 then
          flyTo(d, Vec(d.pos.x, CRUISE, d.pos.z), dt)
        elseif flyTo(d, above, dt) then
          d.state = "lower"
        end
      else
        flyTo(d, Vec(d.pos.x, CRUISE, d.pos.z), dt) -- hover and wait for a drop
      end
    elseif d.state == "lower" then
      local c = d.target
      if not c or c.state ~= "rest" then d.state = "seek"
      elseif flyTo(d, c.pos + Vec(0, LIFT, 0), dt * 0.6) then
        shared.cb.grab(c, "drone")
        d.crate, d.target = c, nil
        d.state = "carry"
        print(string.format("drone: the %s drone lifts a crate", team))
      end
    elseif d.state == "carry" then
      local pad = base.pad.centre
      if d.pos.y < CRUISE - 0.3 and (Vec(d.pos.x, 0, d.pos.z) - Vec(pad.x, 0, pad.z)):length() > 1 then
        flyTo(d, Vec(d.pos.x, CRUISE, d.pos.z), dt)
      elseif flyTo(d, Vec(pad.x, CRUISE, pad.z), dt) then
        d.state = "drop"
      end
    elseif d.state == "drop" then
      local pad = base.pad.centre
      local stackTop = #(shared.cb.padCrates(team)) / 4 * (select(2, shared.cb.crateSize()))
      if flyTo(d, Vec(pad.x, pad.y + stackTop + LIFT + 0.9, pad.z), dt * 0.7) then
        shared.cb.release(d.crate, d.crate.pos, nil, Vec(0, -0.5, 0))
        d.crate.claimed = nil
        d.crate = nil
        d.state = "seek"
        timer.Simple(1.5, function()
          print(string.format("drone: the %s drone set a crate on its pad (%d on the pad now)", team, #shared.cb.padCrates(team)))
        end)
      end
    end
    if DEBUG and drones[team] and khy.time() >= (d.log or 0) then
      d.log = khy.time() + 1
      local pad = base.pad.centre
      print(string.format("drone debug: %s %s at %.1f %.1f %.1f, pad %.1f %.1f", team, d.state, d.pos.x, d.pos.y, d.pos.z, pad.x, pad.z))
    end
    if drones[team] then
      if d.crate then shared.cb.showCarried(d.crate, d.pos - Vec(0, LIFT, 0) + Vec(0, (select(2, shared.cb.crateSize())) / 2, 0), d.yaw) end
      look(d)
    end
  end
end)

-- Very fragile (D13): any hit near it brings it down.
local function near(d, at, r) return (d.pos - at):length() < (r or 0) + HIT_R end
hook.Add("CbSlap", "cb.drone", function(from, dir, _, _, reach)
  for _, d in pairs(drones) do
    if near(d, from + dir * (reach * 0.6), reach * 0.6) then down(d, "a slap") end
  end
end)
hook.Add("CbShot", "cb.drone", function(at, dir)
  -- anywhere along the shot's line, up to where it hit
  for _, d in pairs(drones) do
    local back = dir and (d.pos - at):dot(dir * -1) or 0
    local closest = (dir and back > 0) and (at - dir * back) or at
    if near(d, closest, 0.2) then down(d, "a shot") end
  end
end)
hook.Add("CbMelee", "cb.drone", function(from, dir, reach)
  for _, d in pairs(drones) do
    if near(d, from + dir * (reach * 0.6), reach * 0.6) then down(d, "a swing") end
  end
end)
hook.Add("CbBlast", "cb.drone", function(at, radius)
  for _, d in pairs(drones) do if near(d, at, radius) then down(d, "a blast") end end
end)

print("drone: crate drones ready (one a team)")
