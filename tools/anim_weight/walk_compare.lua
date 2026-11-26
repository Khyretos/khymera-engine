-- walk_compare.lua: task 238's side-by-side scenes. A walk, a run, a walk over a 5 cm kerb and a crouch walk, each from the same
-- start, the verifier on while it runs (player.verifyMotion; the report is logged when it ends). tools/anim_weight/record_walk_smooth.sh
-- plays each scene twice (KKE_WALK_SMOOTH unset / 1) and puts the two side by side.
-- KKE_OPTION_WALK_SCENE=n plays only scene n (1 walk, 2 run, 3 kerb, 4 crouch walk).

local STONE = Vec(0.55, 0.55, 0.52)
physics.box { pos = Vec(10, 0.025, 10.5), size = Vec(6, 0.05, 1.5), static = true, color = STONE } -- the kerb scene's step (x = 10: only that scene walks over it)

local scenes = {
  { name = "walk", start = Vec(0, 0, 14), seconds = 4.5, slow = true },
  { name = "run", start = Vec(0, 0, 18), seconds = 3.5 },
  { name = "kerb", start = Vec(10, 0, 14), seconds = 4.5, slow = true },
  { name = "crouch", start = Vec(0, 0, 14), seconds = 4.5, slow = true, crouch = true },
}
local scene, t = 0, 0
local function begin(i)
  scene, t = i, 0
  local s = scenes[i]
  player.steer(nil)
  player.teleport(s.start)
  player.crouch(s.crouch == true)
  camera.hold(Vec(s.start.x + 5.5, 1.3, s.start.z - 3.0), Vec(s.start.x, 0.9, s.start.z - 3.0), { fov = 50, blend = 0 })
  player.verifyMotion(true)
end
local only = tonumber(kke.option and kke.option("walk_scene") or nil)
hook.Add("Init", "walk_compare.start", function() begin(only or 1) end)
hook.Add("Think", "walk_compare.steps", function(dt)
  if scene == 0 then return end
  local s = scenes[scene]
  t = t + (dt or 0)
  if t < 0.6 then player.steer(nil) return end
  if t >= s.seconds then
    print("[ walk_compare ] end of " .. s.name)
    player.verifyMotion(false)
    player.steer(nil)
    if only or scene >= #scenes then scene = 0 else begin(scene + 1) end
    return
  end
  if s.slow then player.steer(Vec(0, 0, -1), { slow = true }) else player.steer(Vec(0, 0, -1)) end
end)
