-- zz_g346_stairs.lua: the "base_steps" scenario (G346, Kees n89 2026-12-06: "the stair ... looks like the old stairs
-- animation ... the legs jumble around a lot"). The player walks up the base office's three steps to the door, turns, and
-- walks down again, the same every run; each frame the feet and the pelvis are logged, and at the end how rough their
-- paths were. Developer builds only (console is nil in an exported game).
--
--   KHY_FIXED_DT=60 KHY_SCENARIO=base_steps:20 ./kreative_destruction                       (after: the shared stair gait)
--   KHY_STAIR_GAIT=0 KHY_FIXED_DT=60 KHY_SCENARIO=base_steps:20 ./kreative_destruction      (before: the plain feet)
--
-- Log: "base_steps: f=<frame> phase=<up|turn|down> y=<capsule> l=<left foot y> r=<right foot y> p=<pelvis y> stairs=<0|1>",
-- then "base_steps: done ..." with each foot's and the pelvis's mean and worst jolt (cm per frame per frame: the second
-- difference of its height; the old jumbling legs show as big jolts) and player.footSlide.
-- The film: a camera held at the steps' side (PC 13 Dec: the chase camera was blocked by the office), the feet seen
-- across; KHY_OPTION_G346_CAM=chase keeps the gameplay camera. "base_steps: side camera at ..." says where it stands.
-- G405 (stairs down: the stair gait steps a walk or run down, KD editor_procedural.json "stairs.downHold"):
--   KHY_FIXED_DT=60 KHY_STAIR_TRACE=1 KHY_SCENARIO=base_steps:20 ./kreative_destruction                    (after)
--   KHY_STAIR_DOWN_HOLD=0 KHY_FIXED_DT=60 KHY_STAIR_TRACE=1 KHY_SCENARIO=base_steps:20 ./kreative_destruction (before: the clip's legs down)
if not console then return end

local G = { startOut = 2.2, upFrames = 360, turnFrames = 60, downFrames = 300, sideM = 5.5, sideUpM = 0.8, fov = 60 }
local run

local function bone(name)
  local p = player.bone and player.bone(name)
  return p and p.y or nil
end

local function jolt(track, only)
  local n, sum, worst = 0, 0, 0
  for i = 3, #track do
    local a, b, c = track[i - 2], track[i - 1], track[i]
    -- only: the frames of that phase (G405, BUILD 322e12fe7: "no separate up and down jolt to compare")
    if a and b and c and (not only or (run.ph[i - 2] == only and run.ph[i] == only)) then
      local j = math.abs(c - 2 * b + a) * 100
      n, sum, worst = n + 1, sum + j, math.max(worst, j)
    end
  end
  return n > 0 and sum / n or 0, worst
end

local function drive()
  if not run then return end
  run.f = run.f + 1
  local f = run.f
  local phase
  if f <= G.upFrames then
    phase = "up"
    -- stop on the top step, 0.6 m short of the door (BUILD e9955afe5: walking on into the door for the rest of the 360
    -- frames, the spawn guard said "faces a wall" and the feet's jolt counted the shoving)
    -- The run ends there, so only that far must be free (player.steer upTo: the spawn guard's look ahead stops short of
    -- the office wall it walks to; 8c2c8d126 still logged 950 "faces a wall" lines with the default 8 m)
    local me = player.position()
    local left = Vec(run.door.x - me.x, 0, run.door.z - me.z):length() - 0.6
    if left > 0 then player.steer(run.toDoor, { upTo = left }) else player.steer(nil) end
  elseif f <= G.upFrames + G.turnFrames then
    phase = "turn"
    player.steer(nil)
  elseif f <= G.upFrames + G.turnFrames + G.downFrames then
    phase = "down"
    -- down and back to where the run started, then stand (on past it he walked on toward whatever stands there)
    local me = player.position()
    local left = Vec(run.from.x - me.x, 0, run.from.z - me.z):length()
    if left > 0.3 then player.steer(run.toDoor * -1, { upTo = left }) else player.steer(nil) end
  else
    player.steer(nil)
    local lm, lw = jolt(run.l)
    local rm, rw = jolt(run.r)
    local pm, pw = jolt(run.p)
    local steps, meanCm, worstCm = -1, -1, -1
    if player.footSlide then steps, meanCm, worstCm = player.footSlide() end
    if run.held and camera and camera.release then camera.release() end
    for _, ph in ipairs({ "up", "down" }) do
      local _, ulw = jolt(run.l, ph)
      local _, urw = jolt(run.r, ph)
      local _, upw = jolt(run.p, ph)
      print(("base_steps: %s worst jolt cm/f^2: left %.2f right %.2f pelvis %.2f"):format(ph, ulw, urw, upw))
    end
    print(("base_steps: done %d frames; jolt cm/f^2 mean/worst: left %.2f/%.2f right %.2f/%.2f pelvis %.2f/%.2f; slide steps %d mean %.1f worst %.1f cm"):format(
      f, lm, lw, rm, rw, pm, pw, steps or -1, meanCm or -1, worstCm or -1))
    run = nil
    return
  end
  local pos = player.position()
  local l, r, p = bone("foot_l"), bone("foot_r"), bone("pelvis")
  run.l[#run.l + 1], run.r[#run.r + 1], run.p[#run.p + 1] = l, r, p
  run.ph[#run.l] = phase
  print(("base_steps: f=%d phase=%s y=%.3f l=%.3f r=%.3f p=%.3f"):format(f, phase, pos.y, l or -1, r or -1, p or -1))
end
hook.Add("Think", "zz.g346_stairs", drive)

console.scenario("base_steps", "Up the base office's steps, turn, down again, feet logged: scenario run base_steps 20", function()
  local base, P = shared.base, shared.balance and shared.balance.base
  if not (base and base.toWorld and P and P.steps and P.wall and P.door) then return "base_steps: needs site_base.lua (the base office)" end
  local St, W, D = P.steps, P.wall, P.door
  local z = (D.z0 + D.z1) / 2
  local bottomFront = St.count * St.depth + W.x + 0.15 -- the bottom step's front edge, base-local x
  local from = base.toWorld(Vec(bottomFront + G.startOut, 0, z))
  local door = base.toWorld(Vec(W.x, 0, z))
  local dir = Vec(door.x - from.x, 0, door.z - from.z)
  if dir:length() < 1e-3 then return "base_steps: no way to the door" end
  dir = dir:normalized()
  player.teleport(from, dir)
  run = { f = 0, toDoor = dir, door = door, from = from, l = {}, r = {}, p = {}, ph = {} }
  -- the side camera: square to the way up, level with the knees' middle of the flight, looking at its middle
  if khy.option("g346_cam") ~= "chase" and camera and camera.hold then
    local look = Vec((from.x + door.x) / 2, (from.y + door.y) / 2 + 0.7, (from.z + door.z) / 2)
    -- Either side of the flight, whichever keeps more of its distance clear (G405 film 8352c710c: the left side's eye was cut
    -- to 1.8 m by the fence and the body filled the frame, head and feet cut off).
    local eye, best = nil, -1
    for _, side in ipairs({ 1, -1 }) do
      local want = look + Vec(-dir.z, 0, dir.x) * (G.sideM * side) + Vec(0, G.sideUpM, 0)
      local got = camera.clear and camera.clear(look, want, { radius = 0.3, rays = 6 }) or want
      local kept = (got - look):length()
      print(("base_steps: side %d keeps %.2f of %.2f m"):format(side, kept, G.sideM))
      if kept > best then eye, best = got, kept end
    end
    camera.hold(eye, look, { fov = G.fov, blend = 0 })
    run.held = true
    print(("base_steps: side camera at %.2f %.2f %.2f looking at %.2f %.2f %.2f"):format(eye.x, eye.y, eye.z, look.x, look.y, look.z))
  end
  return ("base_steps: %d steps of %.2f m, from %.1f m out"):format(St.count, St.depth, G.startOut)
end)
