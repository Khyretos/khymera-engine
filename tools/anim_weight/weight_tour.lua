-- weight_tour.lua: the starter player on a fixed walk for task 121's
-- before/after videos (tools/anim_weight/record.sh copies it next to the
-- starter game's own scripts). Same steps every run (KKE_FIXED_DT=60):
--   1. side view, open floor: stand, walk, stop, a quarter turn on the
--      spot, a run, a reversal while running, stop;
--   2. the same from behind and above (the turn order: head, chest, hips);
--   3. the stairs: up and down again (feet on each step);
--   4. a jump down from the platform (the landing dip);
--   5. a side view of the braced ledge: he drops past the edge, catches
--      it, hangs and shimmies both ways (hands and forearms against the
--      corner: KKE_ANIM_STATS logs how far they go into it).
-- KKE_ANIM_STATS=1 makes the player log foot slide and pose pops.

local t = 0
local scene = 0
local function at(s) return t >= s end

-- One scene: where he starts, where the camera sits, and the steps by time.
local scenes = {
  { start = Vec(-7, 0.1, 10), cam = Vec(-1, 1.3, 15.5), look = Vec(-1, 0.8, 10), steps = {
      { 0.0, nil }, { 1.0, Vec(1, 0, 0), true }, { 3.6, nil },
      { 4.6, Vec(0, 0, -0.15), true }, { 4.75, nil },          -- a quarter turn on the spot
      { 5.6, Vec(1, 0, 0), true }, { 5.75, nil },               -- and back
      { 6.6, Vec(1, 0, 0) }, { 8.2, Vec(-1, 0, 0) }, { 9.4, nil }, { 11.0, false } } },
  { start = Vec(-7, 0.1, 10), cam = Vec(-10, 3.2, 12.5), look = Vec(-5, 0.9, 10), steps = {
      { 0.0, nil }, { 0.8, Vec(1, 0, 0) }, { 2.2, Vec(0, 0, -1) }, { 3.0, Vec(-1, 0, 0) }, { 3.9, Vec(0, 0, 1) },
      { 4.7, nil }, { 6.0, false } } },
  { start = Vec(-6, 0.1, 1.2), cam = Vec(-1.5, 2.0, -2.5), look = Vec(-6, 1.2, -3.5), steps = {
      { 0.0, nil }, { 0.8, Vec(0, 0, -1), true }, { 5.0, nil }, { 5.8, Vec(0, 0, 1), true }, { 9.5, nil }, { 10.5, false } } },
  { start = Vec(-6, 2.2, -6.0), cam = Vec(-1.0, 1.6, -1.0), look = Vec(-6, 1.0, -4.0), steps = {
      { 0.0, nil }, { 0.8, Vec(0, 0, 1) }, { 2.0, nil }, { 4.0, false } } },
  -- (Task 121b: the camera stands out from the wall, not on its plane, so
  -- the block's end doesn't hide him; it looks along the edge at the hands.)
  { start = Vec(12, 1.15, -7.5), cam = Vec(15.4, 3.25, -6.2), look = Vec(12.2, 2.55, -8.0), steps = {
      { 0.0, Vec(0, 0, -1) }, { 0.35, nil }, { 2.5, Vec(1, 0, 0) }, { 3.7, nil }, { 4.4, Vec(-1, 0, 0) }, { 5.9, nil }, { 7.0, false } } },
}

local function begin(i)
  scene = i
  t = 0
  local s = scenes[i]
  player.steer(nil)
  player.teleport(s.start)
  camera.hold(s.cam, s.look, { fov = 50, blend = 0 })
end

-- KKE_OPTION_TOUR_SCENE=n plays only scene n (to look at one thing).
local only = tonumber(kke.option and kke.option("tour_scene") or nil)

hook.Add("Init", "weight_tour.start", function() begin(only or 1) end)

hook.Add("Think", "weight_tour.steps", function(dt)
  if scene == 0 or scene > #scenes then return end
  t = t + (dt or 0)
  local s = scenes[scene]
  local now = nil
  for _, step in ipairs(s.steps) do
    if at(step[1]) then now = step end
  end
  if now == nil then return end
  if now[2] == false then
    if scene < #scenes and not only then begin(scene + 1) else player.steer(nil); scene = #scenes + 1 end
    return
  end
  if now[2] == nil then player.steer(nil) else player.steer(now[2], { slow = now[3] == true }) end
end)
