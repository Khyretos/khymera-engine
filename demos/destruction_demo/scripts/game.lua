-- game.lua: the destruction demo's level: a big flat yard. The scenes
-- (walls, the shooting range, ...) are built by DestructionDemoModule in
-- C++; this only lays the ground. It reloads while the game runs.

local M = audio and audio.materials() or {}

local function block(pos, size, color, material)
  return physics.box { pos = pos, size = size, color = color, material = material or M.Stone or 0, static = true }
end

-- The yard: 120 m of packed earth, a low kerb round it.
block(Vec(0, -0.25, 0), Vec(120, 0.5, 120), Vec(0.42, 0.40, 0.36))
local kerb = Vec(0.55, 0.52, 0.48)
block(Vec(0, 0.25, -60), Vec(120, 0.5, 0.5), kerb)
block(Vec(0, 0.25, 60), Vec(120, 0.5, 0.5), kerb)
block(Vec(-60, 0.25, 0), Vec(0.5, 0.5, 120), kerb)
block(Vec(60, 0.25, 0), Vec(0.5, 0.5, 120), kerb)

hook.Add("Init", "destruction.sky", function()
  -- Real clouds drifting over the yard, a clear day.
  if weather and weather.set then weather.set("clear", 0) end
  if sky and sky.cloudVolume then sky.cloudVolume(1) end
  if sky and sky.cloudShadows then sky.cloudShadows(1) end
end)

hook.Add("Init", "destruction.hello", function()
  print("Destruction demo: WASD to walk, mouse to look, left click uses the tool in your hands, right click aims, 1-8 or Q/Z picks a tool. The bar at the bottom shows every button. F3: scenes and settings.")
end)
