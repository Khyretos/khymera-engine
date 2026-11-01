-- ENG-F06: variable-rate shading, each mode in turn on one scene, with what it saves.
-- Every STEP seconds the next mode; each step logs the share of shading work left, the fps and the slowest GPU passes.
-- MODES = {...} as the first line picks your own list, STRENGTH = 1 saves the most (0.5 is the default), GAZE_X = 0.3 looks left.
-- F1 > Performance > "Show shading tiles" colours the coarse tiles over the picture.
STEP = STEP or 8
STRENGTH = STRENGTH or 0.5
GAZE_X = GAZE_X or 0.5
MODES = MODES or { "off", "foveated", "adaptive", "both" }
Y = 60
terrain.create{size = 400, resolution = 201, flat = true, pos = Vec(0, Y, 0)}
-- Flat things (a plain wall, the sky, the ground far off) and detailed ones (a fence of thin posts, chequers, small boxes).
physics.box{pos = Vec(0, Y + 5, -30), size = Vec(40, 10, 1), static = true, color = Vec(0.75, 0.72, 0.68)}
for i = 0, 39 do
  physics.box{pos = Vec(-20 + i, Y + 1.5, -10), size = Vec(0.2, 3, 0.2), static = true, color = Vec(0.35, 0.22, 0.12)}
end
for x = 0, 7 do for z = 0, 7 do
  local light = (x + z) % 2 == 0
  physics.box{pos = Vec(8 + x, Y + 0.05, z - 2), size = Vec(1, 0.1, 1), static = true, color = light and Vec(0.9, 0.9, 0.9) or Vec(0.08, 0.08, 0.1)}
end end
for i = 0, 11 do
  physics.box{pos = Vec(-14 + (i % 4) * 2, Y + 0.5 + math.floor(i / 4), 2), size = Vec(0.8, 0.8, 0.8), static = true,
              color = Vec(0.3 + 0.05 * i, 0.5, 0.9 - 0.05 * i)}
end
camera.hold(Vec(0, Y + 4, 16), Vec(0, Y + 2, -10), {fov = 65})
clock.start{hour = 14, dayLength = 100000}
clock.pause()
local info = shading.rate{ stats = true }
kke.log(string.format("shading: shading-rate image %s", info.available and "on this GPU" or "not on this GPU (every mode draws at full rate)"))
local step, last, frames = 0, -1, 0
hook.Add("Think", "shading.demo", function(dt)
  frames = frames + 1
  local s = math.floor(kke.time() / STEP)
  if s ~= last and s <= #MODES then
    if last >= 0 then
      local r = shading.rate()
      local passes = {}
      for _, p in ipairs(profile.gpu(6)) do passes[#passes + 1] = string.format("%s %.2f", p.name, p.avg) end
      kke.log(string.format("shading: result %s: %s of the shading left, %.1f fps; GPU ms: %s", MODES[last + 1],
        r.shaded and string.format("%.0f%%", r.shaded * 100) or "all", frames / STEP, table.concat(passes, ", ")))
    end
    if s == #MODES then last = s; return end -- the whole list measured
    local got = shading.rate{ mode = MODES[s + 1], strength = STRENGTH, gaze = { x = GAZE_X, y = 0.5 } }
    kke.log(string.format("shading: step %d %s -> %s (strength %.2f)", s, MODES[s + 1], got.mode, got.strength))
    last, frames = s, 0
  end
end)
