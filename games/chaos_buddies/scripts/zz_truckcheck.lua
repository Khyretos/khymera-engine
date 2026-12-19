-- zz_truckcheck.lua: KHY_OPTION_PROOF=truck, the check of the final round (Kees 16 Dec 00:33). Not part of the game.
-- A pickup is dropped for red and put on a flat test floor 40 m over the map (nothing in the way), then:
--   +2 s   mount: player 1 stands 0.5 m out from its front, back, left and right, facing AWAY from it; logs what E/Y
--          find there (vehicles.lua touching), the Ride button's reach, and the head's height against open ground
--          (the old automatic duck bent you down beside the truck)
--   +6.5 s a crate: picked up, sprinted with 3 s (stamina must stay), dropped, sprinted 2 s (it must go down)
--   +13.5  the D-pad plate under the minimap is on screen ("shot dpad")
--   +15 s  in the truck: 5 s full gas straight, 2.5 s full gas and full right lock, 2.5 s brake; again from the start:
--          4 s full gas, 2.5 s full gas and full LEFT lock, 2.5 s brake
--          a "truck f" line every frame: frame time, drawn position, the step since the last frame against speed x
--          frame time (1.00 = even; 0 then 2 = the stutter), yaw rate, sideways slip and the slide angle
--   +37 s  15 m run at full gas into a lamp post, +44 s into a tree (both placed on the floor; the lamp is the town's
--          model, else models/lamp_post_standin.obj where that pack is not installed); it brakes once it is down
-- Summary lines start "truck check:". For the 144 Hz screen: KHY_FIXED_DT=144 KHY_VIDEO_RECORD_FPS=144 (frames
-- step 1/144 s, physics stays 60 Hz: frames with 0 ticks and frames with 1). Before switches: KHY_VEHICLE_LERP=0 (drawn
-- at the last tick, the old stutter), KHY_OPTION_TRUCK_GRIP=0 (no arcade grip: the tyres alone), KHY_OPTION_KNOCK=0.
if khy.option("proof") ~= "truck" then return end
shared.cb = shared.cb or {}
local KEY = khy.option("truck_key") or "pickup_truck"
local items = shared.cb.file and shared.cb.file("items")
local it = items and items[KEY]
if not (it and shared.cb.dropVehicle and vehicle) then print("zz_truckcheck.lua: needs vehicles.lua and items." .. KEY); return end
local gripOff = khy.option("truck_grip") == "0"
if gripOff and it.vehicle then it.vehicle.arcadeGrip = nil end
local addKnock = shared.cb.makeKnocker and shared.cb.makeKnocker("truckcheck") or nil

local frame, T0, v, id, dropped = 0, nil, nil, nil, false
local floorTop, C, out, side = nil, nil, nil, nil
local steps, nextStep = {}, 1
local function at(t, what, fn) steps[#steps + 1] = { t = t, what = what, fn = fn } end
local function say(fmt, ...) print("truck check: " .. string.format(fmt, ...)) end
local function shot(name) say("shot %s at %.2f s, frame %d", name, khy.time() - (T0 or 0), frame) end
local function yawOf(dir) return math.deg(math.atan(dir.x, dir.z)) end
local function headUp()
  if not (player.bone and player.position) then return nil end
  local ok, h = pcall(player.bone, "head")
  if not (ok and h) then return nil end
  return h.y - player.position().y
end

-- ------------------------------------------------------------------ the floor and the truck
local base = shared.cb.bases and shared.cb.bases.red
hook.Add("CbVehicleLanded", "cb.truckcheck", function(team, key, vid)
  if T0 or team ~= "red" or key ~= KEY then return end
  for _, rec in ipairs(shared.cb.vehicles or {}) do if rec.id == vid then v = rec end end
  id = vid
  T0 = khy.time()
  out = Vec(base.gate.out.x, 0, base.gate.out.z):normalized()
  side = Vec(-out.z, 0, out.x)
  local g = Vec(base.gate.pos.x, 0, base.gate.pos.z) + out * 80
  local hit = physics.raycast(Vec(g.x, 80, g.z), Vec(0, -1, 0), 160)
  floorTop = (hit and hit.pos and hit.pos.y or 0) + 40
  C = Vec(g.x, floorTop, g.z)
  physics.box { pos = C - Vec(0, 0.5, 0), size = Vec(320, 1, 320), static = true, color = Vec(0.42, 0.44, 0.4) }
  vehicle.reset(id, C + Vec(0, 0.6, 0), yawOf(out))
  player.teleport(C - side * 5, side)
  say("the %s (vehicle %d) on the test floor %.1f m up; arcade grip %s", KEY, id, floorTop,
    gripOff and "OFF (before)" or tostring(it.vehicle and it.vehicle.arcadeGrip))
end)

-- ------------------------------------------------------------------ mount from every side
local openHead = nil
at(1.0, "head height on open ground", function()
  player.teleport(C - side * 12, side)
end)
at(1.6, nil, function() openHead = headUp(); say("head %.2f m over the feet on open ground", openHead or -1) end)
local SIDES = { "front", "back", "left", "right" }
for i, name in ipairs(SIDES) do
  local t = 2 + (i - 1) * 1.1
  at(t, "stand at the " .. name, function()
    local s = vehicle.state(id)
    local hw, hl = it.half_width_m or 1, it.half_length_m or 2.7
    local dir = (name == "front" and s.forward) or (name == "back" and -s.forward) or (name == "left" and -s.right) or s.right
    dir = Vec(dir.x, 0, dir.z):normalized()
    local reachOut = (name == "front" or name == "back") and hl or hw
    local p = s.pos + dir * (reachOut + 0.5)
    player.teleport(Vec(p.x, floorTop + 0.05, p.z), dir) -- facing away from the truck: no look needed
    player.view("third", -12, yawOf(-dir) + 180)
  end)
  at(t + 0.7, nil, function()
    local s = vehicle.state(id)
    local pos = player.position()
    local f = shared.cb.people and shared.cb.people.p1 and shared.cb.people.p1.facing and shared.cb.people.p1.facing() or nil
    local found = shared.cb.touchingVehicle and shared.cb.touchingVehicle(pos, f)
    local E = shared.cb.entryTune or { ENTRY_M = 1.0 }
    local reach = math.max(it.half_length_m or 2.7, it.half_width_m or 1) + (E.ENTRY_M or 1)
    local toButton = (pos - (s.pos + Vec(0, 0.6, 0))):length()
    local h = headUp()
    say("mount %s: E/Y finds %s; Ride button %.2f m away, reach %.2f (%s); head %.2f m (open %.2f, %s)", name,
      found and ("the " .. found.key) or "NOTHING", toButton, reach, toButton <= reach and "in" or "OUT",
      h or -1, openHead or -1, (h and openHead and h > openHead - 0.08) and "upright" or "BENT")
    shot("mount_" .. name)
  end)
end

-- ------------------------------------------------------------------ a crate and the sprint
local crate, staminaAt, fromPos = nil, nil, nil
local function stamina() return shared.cb.stamina and shared.cb.stamina("p1") or -1 end
at(6.5, "a crate beside player 1", function()
  player.teleport(C - side * 20, -out)
  local p = player.position() + (-out) * 1.2 + Vec(0, 0.6, 0)
  crate = shared.cb.spawnCrate and shared.cb.spawnCrate(p)
end)
at(8.5, "pick it up", function()
  local ok = crate and shared.cb.pickUpAs and shared.cb.pickUpAs("p1", crate)
  say("crate picked up: %s (state %s)", tostring(ok), crate and tostring(crate.state) or "none")
end)
at(9.0, "sprint holding it, 3 s", function()
  staminaAt, fromPos = stamina(), player.position()
  shared.cb.scriptSprint = shared.cb.scriptSprint or {}
  shared.cb.scriptSprint.p1 = true
  player.steer(-out, { fast = true })
end)
at(12.0, "drop it", function()
  local now = stamina()
  local moved = fromPos and Vec(player.position().x - fromPos.x, 0, player.position().z - fromPos.z):length() or 0
  say("sprint with a crate: stamina %.2f -> %.2f (%s), %.1f m/s (a sprint counts from 6.4)", staminaAt or -1, now,
    now >= (staminaAt or 0) - 0.01 and "kept" or "DRAINED", moved / 3)
  player.steer(nil)
  if shared.cb.dropCarried then shared.cb.dropCarried("p1") end
end)
at(12.3, "sprint empty-handed, 1.2 s", function() staminaAt, fromPos = stamina(), player.position(); player.steer(side, { fast = true }) end)
at(13.5, nil, function()
  local now = stamina()
  local moved = fromPos and Vec(player.position().x - fromPos.x, 0, player.position().z - fromPos.z):length() or 0
  say("sprint without a crate: stamina %.2f -> %.2f (%s), %.1f m/s", staminaAt or -1, now,
    now < (staminaAt or 0) - 0.05 and "drains, as it should" or "DID NOT DRAIN", moved / 1.2)
  player.steer(nil)
  if shared.cb.scriptSprint then shared.cb.scriptSprint.p1 = nil end
  shot("dpad")
end)

-- ------------------------------------------------------------------ the drive
local phase, stats = nil, nil
local brakeTill = nil
local function begin(name)
  phase = name
  stats = { n = 0, r = 0, rr = 0, still = 0, rMax = 0, yawMax = 0, slipMax = 0, slideMax = 0, vMax = 0, turned = 0 }
end
local function finish()
  if not (phase and stats) then return end
  local s = stats
  if s.n > 0 then
    local mean = s.r / s.n
    local sd = math.sqrt(math.max(0, s.rr / s.n - mean * mean))
    say("%s: %d frames, step/expected %.2f +-%.2f (max %.2f), %d frames that did not move, top speed %.1f m/s, yaw rate up to %.0f deg/s, sideways slip up to %.2f m/s, slide angle up to %.0f deg, turned %.0f deg",
      phase, s.n, mean, sd, s.rMax, s.still, s.vMax, s.yawMax, s.slipMax, s.slideMax, s.turned)
  end
  phase, stats = nil, nil
end
at(15.0, "into the truck", function()
  vehicle.reset(id, C - out * 120 + Vec(0, 0.6, 0), yawOf(out))
  if shared.cb.rideVehicle then shared.cb.rideVehicle(v) end
end)
at(16.0, "full gas, straight, 5 s", function()
  shared.cb.autoDrive = { till = khy.time() + 5, throttle = 1, steer = 0 }
  begin("straight full gas")
  shot("drive_start")
end)
at(21.0, "full gas, full right lock, 2.5 s", function()
  finish()
  shared.cb.autoDrive = { till = khy.time() + 2.5, throttle = 1, steer = 1 }
  begin("sharp turn at full speed")
end)
at(23.5, "brake, 2.5 s", function()
  finish()
  shared.cb.autoDrive = nil
  brakeTill = khy.time() + 2.5
  begin("brake")
end)
at(26.0, nil, function() finish(); brakeTill = nil end)
at(26.5, "back to the start", function() vehicle.reset(id, C - out * 120 + Vec(0, 0.6, 0), yawOf(out)) end)
at(27.0, "full gas, straight, 4 s", function()
  shared.cb.autoDrive = { till = khy.time() + 4, throttle = 1, steer = 0 }
  begin("straight full gas, second run")
end)
at(31.0, "full gas, full left lock, 2.5 s", function()
  finish()
  shared.cb.autoDrive = { till = khy.time() + 2.5, throttle = 1, steer = -1 }
  begin("sharp LEFT turn at full speed")
end)
at(33.5, "brake, 2.5 s", function()
  finish()
  shared.cb.autoDrive = nil
  brakeTill = khy.time() + 2.5
  begin("brake, second run")
end)
at(36.0, nil, function() finish(); brakeTill = nil end)

-- ------------------------------------------------------------------ a lamp post and a tree in the way
local targets = {}
local function place(kind, p)
  local name = kind == "lamp" and "POLYGON_Office/SM_Prop_LampPost_01" or "POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Birch_01"
  local m = models.load(name)
  if not m and kind == "lamp" then -- (BUILD 16 Dec: the PC has no POLYGON_Office lamp post, the map 0 lamp posts)
    say("no %s model (%s): the stand-in models/lamp_post_standin.obj", kind, name)
    name = "models/lamp_post_standin.obj"
    m = models.load(name)
  end
  if not m then say("no %s model (%s): left out", kind, name); return end
  local lo = models.bounds(m)
  local foot = Vec(p.x, floorTop, p.z)
  local spawn = kind == "lamp" and (foot - Vec(0, lo.y, 0)) or foot
  local inst = models.spawn(m, { pos = spawn, yaw = 0 })
  local body = kind == "lamp" and physics.box { pos = foot + Vec(0, 2, 0), size = Vec(0.2, 4, 0.2), static = true, visible = false }
    or physics.capsule { pos = foot + Vec(0, 2, 0), radius = 0.3, height = 4, static = true, visible = false }
  local e = { inst = inst, body = body, spawn = spawn, foot = foot, yaw = 0, scale = 1, kind = kind, radius = kind == "lamp" and 0.25 or 0.3 }
  if addKnock then addKnock(e) end
  targets[kind] = e
end
local running = nil -- the kind of the run going now: it brakes once that one is down
local function runAt(kind, t)
  at(t, "15 m at full gas into a " .. kind, function()
    running = kind
    local start = C + side * (kind == "lamp" and 60 or 90) - out * 60
    vehicle.reset(id, start + Vec(0, 0.6, 0), yawOf(out))
    place(kind, start + out * 15)
    if v and shared.cb.myVehicle and not shared.cb.myVehicle("p1") and shared.cb.rideVehicle then shared.cb.rideVehicle(v) end
    shared.cb.autoDrive = { till = khy.time() + 4, throttle = 1, steer = 0 }
  end)
  at(t + 5.5, nil, function()
    running = nil
    shared.cb.autoDrive = nil
    local e = targets[kind]
    local d = vehicle.damage and vehicle.damage(id) or nil
    say("%s: %s; truck dents %s, health %s", kind, e and (e.down and "knocked over" or "STILL STANDING") or "not placed",
      d and tostring(d.dents) or "?", d and string.format("%.2f", d.health or -1) or "?")
  end)
end
runAt("lamp", 37)
runAt("tree", 44)
at(50, nil, function()
  local n = { lamp = 0, tree = 0 }
  for _, e in ipairs(shared.cb.knockables or {}) do if n[e.kind] then n[e.kind] = n[e.kind] + 1 end end
  say("the map has %d lamp posts and %d trees that knock over (the town's and the field's)", n.lamp - (targets.lamp and 1 or 0), n.tree - (targets.tree and 1 or 0))
  say("done")
end)

-- ------------------------------------------------------------------ every frame
local hist = {}
local lastPos, lastYaw = nil, nil
hook.Add("Think", "cb.truckcheck", function(dt)
  frame = frame + 1
  if not (base and base.gate) then base = shared.cb.bases and shared.cb.bases.red end
  if not T0 then
    if not dropped and frame >= 30 and base and base.pad and base.gate then
      dropped = true
      shared.cb.dropVehicle("red", KEY, base.pad.centre)
      say("dropping a %s for red", KEY)
    end
    return
  end
  local now = khy.time() - T0
  while steps[nextStep] and now >= steps[nextStep].t do
    local s = steps[nextStep]
    s.fn()
    if s.what then say("%.1f s %s", now, s.what) end
    nextStep = nextStep + 1
  end
  local e = running and targets[running]
  if e and e.down and not e.seenDown then -- (BUILD 16 Dec: driving on, the camera ended inside the fallen crown)
    e.seenDown = khy.time()
    shared.cb.autoDrive = nil
    brakeTill = khy.time() + 2
    shot(running .. "_hit")
  end
  if e and e.seenDown and not e.shotAfter and khy.time() - e.seenDown >= 1.2 then
    e.shotAfter = true
    shot(running .. "_after")
  end
  if brakeTill and khy.time() < brakeTill then vehicle.drive(id, { throttle = 0, brake = 1, steer = 0 }) end
  local ok, s = pcall(vehicle.state, id)
  if not (ok and s and s.pos) then return end
  local t = khy.time()
  hist[#hist + 1] = { p = s.pos, t = t }
  if #hist > 7 then table.remove(hist, 1) end
  local vel = Vec(0, 0, 0)
  if #hist >= 2 and hist[#hist].t > hist[1].t then vel = (hist[#hist].p - hist[1].p) / (hist[#hist].t - hist[1].t) end
  local flat = Vec(vel.x, 0, vel.z)
  local spd = flat:length()
  local step = lastPos and Vec(s.pos.x - lastPos.x, 0, s.pos.z - lastPos.z):length() or 0
  local yawRate = 0
  if lastYaw and dt and dt > 0 then
    local dy = ((s.yaw or 0) - lastYaw + 540) % 360 - 180
    yawRate = dy / dt
    if stats then stats.turned = stats.turned + dy end
  end
  local slip = flat:dot(Vec(s.right.x, 0, s.right.z))
  local fwd = Vec(s.forward.x, 0, s.forward.z)
  local slide = 0
  if spd > 2 and fwd:length() > 1e-3 then
    slide = math.deg(math.acos(math.max(-1, math.min(1, flat:normalized():dot(fwd:normalized())))))
  end
  local r = (spd > 0.5 and dt and dt > 0) and step / (spd * dt) or 1
  if phase and stats and spd > 1 then
    stats.n = stats.n + 1
    stats.r, stats.rr = stats.r + r, stats.rr + r * r
    stats.rMax = math.max(stats.rMax, r)
    if r < 0.2 then stats.still = stats.still + 1 end
    stats.yawMax = math.max(stats.yawMax, math.abs(yawRate))
    stats.slipMax = math.max(stats.slipMax, math.abs(slip))
    stats.slideMax = math.max(stats.slideMax, slide)
    stats.vMax = math.max(stats.vMax, spd)
  end
  if phase then
    print(string.format("truck f %d %s dt %.4f pos %.3f %.3f %.3f step %.4f exp %.2f v %.2f yawr %.1f slip %.2f slide %.1f",
      frame, phase, dt or 0, s.pos.x, s.pos.y, s.pos.z, step, r, spd, yawRate, slip, slide))
  end
  lastPos, lastYaw = s.pos, s.yaw
end)
print("zz_truckcheck.lua: the final-round truck check (KHY_OPTION_PROOF=truck)" .. (gripOff and ", arcade grip off" or ""))
