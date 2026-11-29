-- ledge_fingers_tour.lua: task 121c's close look at the hands on the
-- braced ledge (tools/anim_weight/record_121c.sh copies it next to the
-- starter game's own scripts). The same moves as weight_tour.lua's scene 5
-- (drop past the edge, catch, hang, shimmy both ways), with the camera
-- close to the hands, above and in front of the wall, so the fingers on
-- the lip fill the frame. KHY_OPTION_FINGERS_CAM=side looks along the edge
-- from the end instead; KHY_OPTION_FINGERS_CAM=wall shows the whole
-- hanging body against the wall from the side (task 122c's hang stills).

local t = 0
local done = false
local start = Vec(12, 1.15, -7.5)
local steps = { { 0.0, Vec(0, 0, -1) }, { 0.35, nil }, { 2.5, Vec(1, 0, 0) }, { 3.7, nil }, { 4.4, Vec(-1, 0, 0) }, { 5.9, nil }, { 7.0, false } }
local cams = {
  front = { cam = Vec(12.45, 3.6, -7.25), look = Vec(12.1, 3.0, -8.0) },
  side = { cam = Vec(13.1, 3.15, -7.55), look = Vec(12.15, 2.98, -8.0) },
  -- task 122c: the whole hanging body against the wall, from the side. Task 122d
  -- (the 122c stills were at an angle with the hands cut off): straight along
  -- the wall, just in front of its face, far enough that hands to feet fit.
  wall = { cam = Vec(16.6, 2.05, -7.55), look = Vec(12.1, 2.05, -7.75) },
}
local which = (khy.option and khy.option("fingers_cam")) or "front"
local view = cams[which] or cams.front

hook.Add("Init", "ledge_fingers.start", function()
  player.steer(nil)
  player.teleport(start)
  camera.hold(view.cam, view.look, { fov = 40, blend = 0 })
end)

hook.Add("Think", "ledge_fingers.steps", function(dt)
  if done then return end
  t = t + (dt or 0)
  local now = nil
  for _, step in ipairs(steps) do
    if t >= step[1] then now = step end
  end
  if now == nil then return end
  if now[2] == false then player.steer(nil); done = true; return end
  if now[2] == nil then player.steer(nil) else player.steer(now[2]) end
end)
