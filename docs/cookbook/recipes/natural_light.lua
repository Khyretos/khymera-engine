-- Natural light, every way the engine lights a scene, on one courtyard under a living sky:
-- the sun by day and the moon by night, with volumetric clouds drifting over (their shadows
-- dim the direct light and, through each probe's sun share, the bounce light too).
-- Every STEP seconds the next mode, the whole list by day, then by night:
--   sky       shadow map, ambient from the sky alone
--   probes    shadow map, baked light probes (sky and sun bounced off the walls)
--   rays      probes, shadows by hardware ray query (khy)
--   software  probes, shadows by our compute rays (khy_software, no ray-tracing hardware needed)
-- Each step logs the shadow pass's GPU time and the frame rate ("natural light: result ..."). The GPU time needs
-- KHY_SHADOW_RAY_TIMING=1 (timer queries are off otherwise) and is 0 in the modes without ray shadows.
-- MODES = {...}, STEP = 6, WEATHER = "overcast", VOLUME = 0 (the flat cloud layer) as first lines change it.
-- KHY_GI=1 adds screen-space GI on top of all of them.
STEP = STEP or 12
START = START or 3 -- seconds for the probes to bake first
MODES = MODES or { "sky", "probes", "rays", "software" }
WEATHER = WEATHER or "partly_cloudy"
Y = 0
terrain.create{size = 600, resolution = 151, flat = true, pos = Vec(0, Y, 0)}
physics.box{pos = Vec(0, Y + 0.05, 0), size = Vec(80, 0.1, 80), static = true, color = Vec(0.82, 0.8, 0.75)}
-- A courtyard: an orange wall and a white wall that bounce the sun, a roofed walk with open sides.
physics.box{pos = Vec(-12, Y + 5, -6), size = Vec(1, 10, 24), static = true, color = Vec(0.9, 0.45, 0.15)}
physics.box{pos = Vec(0, Y + 5, -18), size = Vec(24, 10, 1), static = true, color = Vec(0.9, 0.9, 0.88)}
physics.box{pos = Vec(4, Y + 4.2, -8), size = Vec(14, 0.4, 6), static = true, color = Vec(0.6, 0.6, 0.62)}
for _, x in ipairs({-2.5, 10.5}) do for _, z in ipairs({-10.5, -5.5}) do
  physics.box{pos = Vec(x, Y + 2, z), size = Vec(0.4, 4, 0.4), static = true, color = Vec(0.55, 0.4, 0.25)}
end end
for i = 0, 4 do
  physics.box{pos = Vec(-6 + i * 3, Y + 0.6, 2 + (i % 2) * 2), size = Vec(1.2, 1.2, 1.2), static = true, color = Vec(0.3 + i * 0.12, 0.5, 0.7 - i * 0.1)}
end
-- Towers further off, so the drifting cloud shadows read on the ground.
for i = 0, 5 do
  physics.box{pos = Vec(-50 + i * 20, Y + 8, -60 - (i % 2) * 30), size = Vec(6, 16, 6), static = true, color = Vec(0.75, 0.72, 0.68)}
end
camera.hold(Vec(14, Y + 7, 16), Vec(-2, Y + 3, -8), {fov = 70})
clock.start{hour = 15.5, dayLength = 100000}
clock.pause()
weather.set(WEATHER, 0)
sky.cloudVolume(VOLUME or 1)
-- Bake once around the courtyard, live so they follow the sun to the moon and the cloud light; kept to switch back.
local baked = probes.bake{min = Vec(-14, Y, -20), max = Vec(14, Y + 10, 6), spacing = 2, rays = 256, bounces = 2, live = true}
khy.log("natural light: probes " .. tostring(baked))
local step, last, frames = 0, -1, 0
hook.Add("Think", "natural_light.demo", function()
  frames = frames + 1
  local s = math.floor((khy.time() - START) / STEP)
  if s >= 0 and s ~= last and s <= 2 * #MODES then
    if last >= 0 then
      local i = rays.info()
      local p = probes.info()
      local mode = MODES[last % #MODES + 1]
      local ms = (mode == "rays" or mode == "software") and (i.ms > 0 and string.format("%.3f ms", i.ms) or "not timed (KHY_SHADOW_RAY_TIMING=1)") or "none"
      khy.log(string.format("natural light: result %s %s: shadow pass %s on the GPU, %.1f fps, probe sweeps %d", last >= #MODES and "moon" or "sun",
        mode, ms, frames / STEP, p and p.sweeps or 0))
    end
    if s == 2 * #MODES then last = s; return end
    if s >= #MODES then clock.set(1.5) else clock.set(15.5) end
    local mode = MODES[s % #MODES + 1]
    rays.shadows(mode == "rays" and "khy" or mode == "software" and "khy_software" or "off")
    probes.show(mode ~= "sky")
    khy.log(string.format("natural light: step %d %s %s", s, s >= #MODES and "moon" or "sun", mode))
    last, frames = s, 0
  end
end)
