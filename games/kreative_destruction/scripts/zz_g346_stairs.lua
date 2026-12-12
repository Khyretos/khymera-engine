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
if not console then return end

local G = { startOut = 2.2, upFrames = 360, turnFrames = 60, downFrames = 300 }
local run

local function bone(name)
  local p = player.bone and player.bone(name)
  return p and p.y or nil
end

local function jolt(track)
  local n, sum, worst = 0, 0, 0
  for i = 3, #track do
    local a, b, c = track[i - 2], track[i - 1], track[i]
    if a and b and c then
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
    player.steer(run.toDoor)
  elseif f <= G.upFrames + G.turnFrames then
    phase = "turn"
    player.steer(nil)
  elseif f <= G.upFrames + G.turnFrames + G.downFrames then
    phase = "down"
    player.steer(run.toDoor * -1)
  else
    player.steer(nil)
    local lm, lw = jolt(run.l)
    local rm, rw = jolt(run.r)
    local pm, pw = jolt(run.p)
    local steps, meanCm, worstCm = -1, -1, -1
    if player.footSlide then steps, meanCm, worstCm = player.footSlide() end
    print(("base_steps: done %d frames; jolt cm/f^2 mean/worst: left %.2f/%.2f right %.2f/%.2f pelvis %.2f/%.2f; slide steps %d mean %.1f worst %.1f cm"):format(
      f, lm, lw, rm, rw, pm, pw, steps or -1, meanCm or -1, worstCm or -1))
    run = nil
    return
  end
  local pos = player.position()
  local l, r, p = bone("foot_l"), bone("foot_r"), bone("pelvis")
  run.l[#run.l + 1], run.r[#run.r + 1], run.p[#run.p + 1] = l, r, p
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
  run = { f = 0, toDoor = dir, l = {}, r = {}, p = {} }
  return ("base_steps: %d steps of %.2f m, from %.1f m out"):format(St.count, St.depth, G.startOut)
end)
