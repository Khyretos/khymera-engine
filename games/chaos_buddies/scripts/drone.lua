-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- drone.lua: the crate drone (Kees 2026-11-23, D13, docs/SPEC.md "Right
-- after the MVP", TASKS 2.0). Built at the computer like an item; use it
-- (fire) and it takes off. By itself it flies to the nearest loose crate,
-- lifts it, carries it over the walls to its team's pad and lets it down,
-- one crate at a time, until it is brought down: 3 shots, slaps or swings
-- (tune drone.hits, Kees 9 Dec "die in 3 shots ... not difficult to take
-- down") or one blast, and it drops what it carries. One drone a team.
-- It hums as it flies: a looped 3D sound ("cb.drone.fly") that follows it,
-- so you hear how far away it is (Kees 9 Dec).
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
local LIFT = D.lift_m or 2.2          -- above a crate when it hooks it (the rope's length + the crate)
local HIT_R = D.hit_m or 0.9          -- how near a hit must be to count
local GRAVITY = 9.81
local T = tune.table("drone", { -- Inspector > Game settings > Drone (Kees 9 Dec)
  hits = 3,         -- shots, slaps or swings to bring it down (a blast always does)
  hum_volume = 0.7, -- its flying sound
  hum_range = 35,   -- m: heard up to this far
  follow_up = 3.2,  -- m over your feet while it follows you (Kees 10 Dec: drone commands, "come to me")
}, "Drone")
local DEBUG = khy.option and khy.option("proof") == "drone" -- a line a second while filming

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then return end

local drones = {}
shared.cb.drones = drones
shared.cb.droneHits = function() return math.max(1, math.floor(T.hits + 0.5)) end -- (ally_hud.lua: the drone card's bar)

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
-- the flying hum: one looped voice per drone that moves with it (pitched up a little while it carries)
local function hum(d, on)
  if not (audio and audio.event) then return end
  if not on then
    if d.voice then pcall(audio.stop, d.voice, 0.3); d.voice = nil end
    return
  end
  if not d.voice then
    d.voice = audio.event("cb.drone.fly", { pos = d.pos, loop = true, volume = T.hum_volume, fade = 0.3, range = T.hum_range })
  elseif d.voice then
    pcall(audio.move, d.voice, d.pos)
  end
end
local function hide(d)
  hum(d, false)
  if d.inst then models.remove(d.inst); d.inst = nil end
  if d.links then models.remove(d.links); d.links = nil end
  if d.box then physics.remove(d.box); d.box = nil end
end

local puppets = {} -- online, a joiner: team -> the host's drone as it shows here ({pos, yaw, state, inst|box, voice})
shared.cb.launchDrone = function(team, from, who)
  if shared.cb.hostDecides then -- a joiner online: the host flies every drone (end of this file); this PC asks it to
    local p = puppets[team]
    if p and p.state ~= "fall" then return false, "flying" end
    if not shared.cb.netDroneAsk then return false, "offline" end
    shared.cb.netDroneAsk("launch", team, from, who)
    print(string.format("drone: asked the host to launch the %s drone", team))
    return true
  end
  local had = drones[team]
  if had and had.state ~= "fall" then return false, "flying" end
  if had then hide(had); drones[team] = nil end -- (still tumbling down: the new one goes up, the wreck goes)
  if not bases[team] then return false, "no base for team " .. tostring(team) end
  drones[team] = { team = team, pos = from, yaw = 0, state = "seek", who = who, wait = 0, hits = 0 }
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

-- Orders (Kees 10 Dec: "drone commands ... point at it and it goes and recollects the crate"; ally.lua gives them from
-- the D-pad): "crates" (the default: the nearest loose crate), "this" (the crate you pointed at, then back to crates),
-- "home" (it waits over its pad), "follow" (it hovers over you).
--   shared.cb.droneOrder(team, order, who, crate) -> true when that team has a drone to tell
shared.cb.droneOrder = function(team, order, who, crate)
  if shared.cb.hostDecides then -- a joiner online: the order goes to the host's drone (the crate by where it lies)
    local p = puppets[team]
    if not p or p.state == "fall" or not shared.cb.netDroneAsk then return false end
    shared.cb.netDroneAsk("order", team, crate and crate.pos or nil, who, order)
    print(string.format("drone: asked the host to tell the %s drone to %s", team, order))
    return true
  end
  local d = drones[team]
  if not d or d.state == "fall" then return false end
  d.order, d.leader = order, who
  if order == "this" and crate and crate.state == "rest" then
    if d.target and d.target ~= crate then d.target.claimed = nil end
    d.target = crate
    crate.claimed = team
  elseif order ~= "crates" and order ~= "this" and d.target and d.state == "seek" then
    d.target.claimed = nil; d.target = nil
  end
  print(string.format("drone: the %s drone told to %s", team, order))
  return true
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

-- where the carried crate hangs under the drone. (Kees 9 Dec 19:42 "the crates that the drone delivers are
-- disappearing"): it was let go at crate.pos, which is where it was picked up (a carried crate's pos is not moved,
-- only its model: crates.lua showCarried), so it vanished from under the pad and lay back at its old spot.
local function hangAt(d)
  if d.crate and d.ropeTop and d.ropeUp then return d.ropeTop - d.ropeUp * ((select(2, shared.cb.crateSize())) / 2) end
  return d.pos - Vec(0, LIFT, 0) + Vec(0, (select(2, shared.cb.crateSize())) / 2, 0)
end
-- The rope (Kees 15 Dec 23:36: "the drones carry the crates on a short rope or chain so the crate dangles"): a chain
-- from the drone's belly to the crate's top, the crate a pendulum that lags and swings as the drone moves.
-- Inspector > Game settings > Drone rope.
local ROPE = tune.table("droneRope", {
  on = 1,       -- 0: the crate hangs stiff under the drone (before 15 Dec)
  damp = 1.4,   -- how fast a swing dies down (per second)
  belly = 0.15, -- m under the drone's middle where the chain starts
}, "Drone rope")
local ROPE_PITCH = 0.05
local linkModel = models and models.aim and models.load("models/chain_link.obj") or nil
local function ropeDraw(d, a, b)
  d.links = d.links or {}
  local n = 0
  if linkModel and a and b then
    local dv = b - a
    local len = dv:length()
    n = math.max(0, math.min(80, math.floor(len / ROPE_PITCH)))
    local fwd = len > 1e-4 and dv * (1 / len) or Vec(0, -1, 0)
    local side = fwd:cross(Vec(1, 0, 0))
    if side:length() < 1e-3 then side = Vec(0, 0, 1) end
    side = side:normalized()
    local up = side:cross(fwd)
    for i = 1, n do
      local l = d.links[i]
      if not l then
        l = models.spawn(linkModel, { pos = a })
        if l and models.seeThrough then pcall(models.seeThrough, l, false) end
        d.links[i] = l
      end
      if l then
        models.visible(l, true)
        models.aim(l, a + fwd * ((i - 0.5) * ROPE_PITCH), fwd, i % 2 == 0 and up or side)
      end
    end
  end
  for i = n + 1, #d.links do models.visible(d.links[i], false) end
end
-- one step of the hanging crate; sets d.ropeTop (the crate's top) and d.ropeUp (crate's up, along the rope)
local function ropeStep(d, dt)
  if ROPE.on ~= 1 or not d.crate or dt <= 0 then
    d.ropeTop, d.ropeUp, d.ropeVel = nil, nil, nil
    ropeDraw(d)
    return
  end
  local h = select(2, shared.cb.crateSize())
  local anchor = d.pos - Vec(0, ROPE.belly, 0)
  local L = math.max(0.3, LIFT - ROPE.belly - h)
  local top = d.ropeTop or (anchor - Vec(0, L, 0))
  local v = (d.ropeVel or Vec(0, 0, 0)) + Vec(0, -GRAVITY * dt, 0)
  v = v * math.max(0, 1 - ROPE.damp * dt)
  local p = top + v * dt
  local off = p - anchor
  local len = off:length()
  p = len > 1e-4 and anchor + off * (L / len) or anchor - Vec(0, L, 0)
  d.ropeVel = (p - top) * (1 / dt)
  d.ropeTop = p
  d.ropeUp = (anchor - p):normalized()
  ropeDraw(d, anchor, p)
end
local function down(d, why)
  if d.state == "fall" then return end
  print(string.format("drone: the %s drone is down (%s)", d.team, why))
  if d.crate then
    d.crate.claimed = nil
    shared.cb.release(d.crate, hangAt(d), d.yaw, Vec(0, -1, 0))
    d.crate = nil
  end
  if d.target then d.target.claimed = nil; d.target = nil end
  d.state, d.vel = "fall", Vec(0, 0, 0)
  hum(d, false)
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
      -- up to cruise height, then over the nearest loose crate (or the one it was sent for; or none: told to wait)
      local waits = d.order == "home" or d.order == "follow"
      if (not d.target or d.target.state ~= "rest") and not waits then
        if d.target then d.target.claimed = nil end
        if d.order == "this" then d.order = "crates" end -- (that one was taken: back to any)
        d.target = nearestCrate(d)
        if d.target then d.target.claimed = team end
      end
      if waits then
        local lead = d.order == "follow" and d.leader and shared.cb.people and shared.cb.people[d.leader]
        -- (PC check 10 Dec: right over you it was out of view) a few metres ahead of you, where your camera looks
        -- (and low: 6.5 m up it was still over the top of the picture) at FOLLOW_UP over your feet; over the pad at cruise
        local over = (lead and lead.playing()) and (lead.pos() + lead.facing() * 5) or nil
        if not lead and d.order == "follow" and d.leader and shared.cb.netLead then -- (online: a friend on another PC)
          local at, facing = shared.cb.netLead(d.leader)
          if at then over = at + (facing or Vec(0, 0, 1)) * 5 end
        end
        if over then flyTo(d, Vec(over.x, math.max(over.y + T.follow_up, 1.5), over.z), dt)
        else flyTo(d, Vec(base.pad.centre.x, CRUISE, base.pad.centre.z), dt) end
      end
      local c = not waits and d.target or nil
      if c then
        local above = Vec(c.pos.x, CRUISE, c.pos.z)
        if d.pos.y < CRUISE - 0.3 and (Vec(d.pos.x, 0, d.pos.z) - Vec(c.pos.x, 0, c.pos.z)):length() > 1 then
          flyTo(d, Vec(d.pos.x, CRUISE, d.pos.z), dt)
        elseif flyTo(d, above, dt) then
          d.state = "lower"
        end
      elseif not waits then
        flyTo(d, Vec(d.pos.x, CRUISE, d.pos.z), dt) -- hover and wait for a drop
      end
    elseif d.state == "lower" then
      local c = d.target
      if not c or c.state ~= "rest" then d.state = "seek"
      elseif flyTo(d, c.pos + Vec(0, LIFT, 0), dt * 0.6) then
        shared.cb.grab(c, "drone")
        d.crate, d.target = c, nil
        d.ropeTop, d.ropeVel = nil, nil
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
        shared.cb.release(d.crate, hangAt(d), d.yaw, Vec(0, -0.5, 0))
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
      hum(d, true)
      ropeStep(d, dt)
      if d.crate then shared.cb.showCarried(d.crate, hangAt(d), d.yaw, d.ropeUp) end
      look(d)
    end
  end
end)

-- Fragile (D13; Kees 9 Dec: "die in 3 shots"): T.hits hits bring it down, a blast at once.
local function near(d, at, r) return (d.pos - at):length() < (r or 0) + HIT_R end
local function hit(d, why)
  if d.state == "fall" then return end
  d.hits = (d.hits or 0) + 1
  if d.hits >= math.max(1, math.floor(T.hits + 0.5)) then down(d, why) return end
  if fx then fx.play("sparks", d.pos, { scale = 0.5 }) end
  shared.cb.sfx("metal_hit", d.pos, 0.5, "Metal")
  print(string.format("drone: the %s drone took %s (%d of %d)", d.team, why, d.hits, math.floor(T.hits + 0.5)))
end
hook.Add("CbSlap", "cb.drone", function(from, dir, _, _, reach)
  for _, d in pairs(drones) do
    if near(d, from + dir * (reach * 0.6), reach * 0.6) then hit(d, "a slap") end
  end
end)
hook.Add("CbShot", "cb.drone", function(at, dir)
  -- anywhere along the shot's line, up to where it hit
  for _, d in pairs(drones) do
    local back = dir and (d.pos - at):dot(dir * -1) or 0
    local closest = (dir and back > 0) and (at - dir * back) or at
    if near(d, closest, 0.2) then hit(d, "a shot") end
  end
end)
hook.Add("CbMelee", "cb.drone", function(from, dir, reach)
  for _, d in pairs(drones) do
    if near(d, from + dir * (reach * 0.6), reach * 0.6) then hit(d, "a swing") end
  end
end)
hook.Add("CbBlast", "cb.drone", function(at, radius)
  for _, d in pairs(drones) do if near(d, at, radius) then down(d, "a blast") end end
end)

-- Online (Kees 13 Dec card: the drone synced before the demo). The host flies every drone; its list goes to the joiners
-- twenty times a second (online.lua "cb.drones"): where each is, which way it faces, what it does. A joiner draws them
-- with the same model and hum, smoothed between lines; its launches and orders go to the host (shared.cb.netDroneAsk,
-- online.lua "cb.dask"). Hits need nothing new: a joiner's slaps, swings, shots and blasts already run on the host.
local function nearCrate(at)
  local best, bestD
  for c in pairs(shared.cb.crates or {}) do
    local dist = c.state == "rest" and (c.pos - at):length() or nil
    if dist and dist < 1.5 and (not bestD or dist < bestD) then best, bestD = c, dist end
  end
  return best
end
-- Online puppets (Kees 13 Dec: every element in sync): the host's lines come twenty times a second. A puppet aims at where
-- the host's one is now, not where the last line had it: that line's place plus its speed (from the last two lines)
-- times the line's age and the trip (LEAD_S), capped so a stop overshoots little. A jump of more than SNAP_M (a
-- teleport: the win's cheer in the centre, a respawn) is taken at once, not slid across the field. (2-PC run on
-- 5ae27d2d5: gaps of 1.5 to 2.9 m while moving, and 30 m at match over from the cheer's teleport sliding.)
local NET_LEAD_S, NET_AGE_MAX, NET_SNAP_M, NET_K = 0.06, 0.25, 4, 20
local function netWant(p, x, y, z)
  local now, new = khy.time(), Vec(x, y, z)
  if p.want and (new - p.want):length() > NET_SNAP_M then
    p.pos, p.vel = new, nil
  elseif p.want and p.wantAt and now - p.wantAt > 0.02 and now - p.wantAt < 0.5 then
    p.vel = (new - p.want) * (1 / (now - p.wantAt))
  end
  p.want, p.wantAt = new, now
end
local function netAim(p)
  if not (p.vel and p.wantAt) then return p.want end
  return p.want + p.vel * math.min(NET_AGE_MAX, khy.time() - p.wantAt + NET_LEAD_S)
end
shared.cb.netDrones = {
  -- host: one line per drone (team x y z yaw state order)
  list = function()
    local out = {}
    for team, d in pairs(drones) do
      out[#out + 1] = string.format("%s %.2f %.2f %.2f %.0f %s %s", team, d.pos.x, d.pos.y, d.pos.z, d.yaw or 0, d.state, d.order or "crates")
    end
    return out
  end,
  -- host: a joiner's launch or order (who: the joiner's player as this PC names it, "net<id>")
  ask = function(kind, team, at, who, order)
    if not bases[team] then return end
    if kind == "launch" and at then
      shared.cb.launchDrone(team, at, who)
    elseif kind == "order" and type(order) == "string" then
      shared.cb.droneOrder(team, order, who, at and nearCrate(at) or nil)
    end
  end,
  -- what this PC shows (the real ones on the host, the drawn ones on a joiner): team -> {x, z} (zz_netcheck.lua)
  shown = function()
    local out = {}
    for team, d in pairs(drones) do out[team] = { d.pos.x, d.pos.z } end
    for team, p in pairs(puppets) do out[team] = { p.pos.x, p.pos.z } end
    return out
  end,
  -- a joiner: the host's drone of that team as drawn here (ally.lua myDrone: the rings' drone orders), nil while down
  puppet = function(team)
    local p = puppets[team]
    return p and p.state ~= "fall" and p or nil
  end,
  -- a joiner: its own drones go (once, when it joins)
  dropLocal = function()
    for team, d in pairs(drones) do
      if d.crate then d.crate.claimed = nil end
      if d.target then d.target.claimed = nil end
      hide(d)
      drones[team] = nil
    end
  end,
  -- a joiner: the host's list
  follow = function(lines)
    local seen = {}
    for _, line in ipairs(lines) do
      local team, x, y, z, yaw, state, order = line:match("^(%S+) (%S+) (%S+) (%S+) (%S+) (%S+) (%S+)$")
      x, y, z, yaw = tonumber(x), tonumber(y), tonumber(z), tonumber(yaw)
      if team and x and y and z and yaw and bases[team] then
        seen[team] = true
        local p = puppets[team]
        if not p then
          p = { team = team, pos = Vec(x, y, z), yaw = yaw }
          puppets[team] = p
          print(string.format("drone: the host's %s drone shows here", team))
        end
        if p.state ~= "fall" and state == "fall" then
          if fx then fx.play("sparks", p.pos) end
          shared.cb.sfx("metal_hit", p.pos, 0.7, "Metal")
        end
        netWant(p, x, y, z)
        p.wantYaw, p.state, p.order = yaw, state, order
      end
    end
    for team, p in pairs(puppets) do
      if not seen[team] then
        if fx and p.state == "fall" then fx.play("dust", p.pos, { scale = 0.6 }) end
        hide(p)
        puppets[team] = nil
      end
    end
  end,
}
hook.Add("Think", "cb.drone.puppets", function(dt)
  local k = math.min(1, (dt or 0.016) * NET_K)
  for _, p in pairs(puppets) do
    if p.want then
      p.pos = p.pos + (netAim(p) - p.pos) * k
      p.yaw = p.yaw + (((p.wantYaw - p.yaw + 540) % 360) - 180) * k
      look(p)
      hum(p, p.state ~= "fall")
    end
  end
end)

print("drone: crate drones ready (one a team)")
