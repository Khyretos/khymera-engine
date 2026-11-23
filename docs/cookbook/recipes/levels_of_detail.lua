-- levels_of_detail.lua: a line of mannequins walking away from the camera, each farther than the one before. The engine
-- draws the far ones with simpler meshes by itself (docs/LOD.md); this prints which level each one gets and what that
-- saved. Nothing has to be authored: levels are made the first time an instance is small enough to want one.
--   F: cross-fade between levels on or off (graphics.lodFade, off by default: the switch is at once)
--   B: detail distance 1 / 2 / 4 (models.lodBias: higher keeps full detail farther away)
-- The mannequin is Quaternius' Universal Animation Library (CC0), shipped with the engine.

input.define("lod.fade", "Cross-fade levels on or off", "F")
input.define("lod.bias", "Detail distance 1, 2 or 4", "B")

local man = models.load("assets/animations/UAL1_Standard.fbx")
local front = models.front(man)                     -- the yaw that turns its face along a heading (UAL faces -Z)
local line = {}
for i = 0, 7 do
  local inst = models.spawn(man, { pos = Vec(i % 2 == 0 and -0.8 or 0.8, 0, 4 - i * i * 1.6), yaw = front + 180 })
  anim.play(inst, "Walk_Loop")
  line[#line + 1] = inst
end

models.autoLod(true)
local biases, b = { 1, 2, 4 }, 2
models.lodBias(biases[b])

local t = 0
local function report()
  local levels = {}
  for _, inst in ipairs(line) do levels[#levels + 1] = tostring(models.lod(inst)) end
  local below, saved = models.lodStats()
  print(string.format("levels near to far: %s | bias %.0f, fade %.2f s | %d below full detail, %d triangles saved",
    table.concat(levels, " "), models.lodBias(), models.lodFade(), below, saved))
end

hook.Add("Think", "lod.recipe", function(dt)
  if input.pressed("lod.fade") then models.lodFade(models.lodFade() > 0 and 0 or 0.3) end
  if input.pressed("lod.bias") then
    b = b % #biases + 1
    models.lodBias(biases[b])
  end
  t = t + dt
  if t >= 2 then
    t = 0
    report()
  end
end)
