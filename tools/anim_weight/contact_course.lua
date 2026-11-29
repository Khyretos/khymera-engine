-- contact_course.lua: task 46b's course. A vault, a mantle, a climb and a jump over a gap, each run by
-- itself from the same start, with the motion verifier on while it runs (player.verifyMotion): the
-- verifier's reach check measures how far the hands and feet are from where the move has them on
-- something (PlayerBody::contactTargets: the clip's contact windows, the surface found again by rays).
-- Each scene ends by turning the verifier off, which logs its report ("[ course ] <name>: PASS/FAIL ...,
-- reach hand_r to top 0.012 m past 0.04 ..."), so the log holds one report per move.
-- tools/anim_weight/record_46b.sh copies it next to the starter game's scripts and runs it, filming or not.
--
-- KHY_OPTION_COURSE_SCENE=n plays only scene n; KHY_OPTION_COURSE_CAM=side|front picks the camera
-- (side: along the move from its side, the way the before/after films are made).

local STONE = Vec(0.55, 0.55, 0.52)
local function block(pos, size) physics.box { pos = pos, size = size, static = true, color = STONE } end

-- The pieces (inside the starter game's 40 m floor), 8 m apart along x, all run toward -z from z = 13.
block(Vec(-14, 0.5, 8), Vec(6, 1.0, 0.2))      -- 1: a fence, 1.0 m, thin: a vault
block(Vec(-6, 0.65, 8), Vec(6, 1.3, 3.0))      -- 2: a 1.3 m block: a mantle
block(Vec(2, 0.85, 8), Vec(6, 1.7, 3.0))       -- 3: a 1.7 m block: a climb
block(Vec(10, 0.25, 16), Vec(6, 0.5, 6.0))     -- 4: a platform, a gap of 1.2 m, a second platform
block(Vec(10, 0.25, 8.8), Vec(6, 0.5, 6.0))

local scenes = {
  { name = "vault", start = Vec(-14, 0, 13), jumpAt = 8.7, seconds = 4.5 },
  { name = "mantle", start = Vec(-6, 0, 13), jumpAt = 10.1, seconds = 5.0 },
  { name = "climb", start = Vec(2, 0, 13), jumpAt = 10.1, seconds = 5.5 },
  { name = "jump", start = Vec(10, 0.5, 18), jumpAt = 13.3, seconds = 4.0 },
}

local scene, t, jumped = 0, 0, false
local function camFor(s)
  local which = (khy.option and khy.option("course_cam")) or "side"
  local x, z = s.start.x, s.start.z
  if which == "front" then return Vec(x, 1.4, z - 9), Vec(x, 1.0, z - 3) end
  return Vec(x + 5.5, 1.5, z - 3.2), Vec(x, 1.0, z - 3.2)
end

local function begin(i)
  scene, t, jumped = i, 0, false
  local s = scenes[i]
  player.steer(nil)
  player.teleport(s.start)
  local cam, look = camFor(s)
  camera.hold(cam, look, { fov = 50, blend = 0 })
  player.verifyMotion(true)
end

local only = tonumber(khy.option and khy.option("course_scene") or nil)

hook.Add("Init", "contact_course.start", function() begin(only or 1) end)

hook.Add("Think", "contact_course.steps", function(dt)
  if scene == 0 then return end
  local s = scenes[scene]
  t = t + (dt or 0)
  if t < 0.6 then player.steer(nil) return end
  if t >= s.seconds then
    print("[ course ] end of " .. s.name)
    player.verifyMotion(false) -- logs the report
    player.steer(nil)
    if only or scene >= #scenes then scene = 0 else begin(scene + 1) end
    return
  end
  player.steer(Vec(0, 0, -1))
  if not jumped and player.position().z < s.jumpAt then
    jumped = true
    player.jump()
  end
end)
