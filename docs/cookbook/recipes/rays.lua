-- ENG-F86: sun and moon shadows, shadow map against ray query against our software rays, on one scene.
-- Every STEP seconds the next mode; the whole list by day (sun), then by night (moon).
-- MODES = {...} as the first line picks your own list; STEP = 6 for longer looks.
STEP = STEP or 12
MODES = MODES or { "off", "classic", "classic_software", "kke", "kke_software" }
Y = 60
terrain.create{size = 400, resolution = 201, flat = true, pos = Vec(0, Y, 0)}
-- A pale yard on the grass, so shadows read clearly.
physics.box{pos = Vec(0, Y + 0.05, -20), size = Vec(90, 0.1, 90), static = true, color = Vec(0.85, 0.83, 0.78)}
-- Towers near and far (KKE traces past 75 m only), a pergola of thin beams (hard edges), a leaning slab.
for i = 0, 5 do
  physics.box{pos = Vec(-30 + i * 12, Y + 6, -10 - i * 18), size = Vec(3, 12, 3), static = true, color = Vec(0.8, 0.75, 0.7)}
end
for i = 0, 7 do
  physics.box{pos = Vec(-6 + i * 1.5, Y + 4, 6), size = Vec(0.25, 0.25, 6), static = true, color = Vec(0.5, 0.35, 0.2)}
end
for _, x in ipairs({-6.5, 5}) do for _, z in ipairs({3.5, 8.5}) do
  physics.box{pos = Vec(x, Y + 2, z), size = Vec(0.3, 4, 0.3), static = true, color = Vec(0.5, 0.35, 0.2)}
end end
physics.box{pos = Vec(14, Y + 3, 2), size = Vec(8, 0.4, 5), static = true, color = Vec(0.6, 0.62, 0.66)}
for i = 0, 3 do
  physics.box{pos = Vec(40 + i * 25, Y + 15, -90 - i * 30), size = Vec(6, 30, 6), static = true, color = Vec(0.7, 0.7, 0.75)}
end
-- Walkers: skinned, so their shadows come from refitted BVHs in software.
-- Copy assets/animations/UAL1_Standard.fbx into the game's models/ folder for them; without it the demo runs with no walkers.
local man = models.load("UAL1_Standard")
walkers = {}
if man then
  local walk
  for _, n in ipairs(models.clips(man)) do if n:lower():find("|walk_loop") then walk = n end end
  for i = 1, 8 do
    local m = models.spawn(man, { pos = Vec(-8 + i * 2, Y, 14), tint = Vec(0.4 + i * 0.07, 0.6, 0.8) })
    if walk then models.play(m, walk, { loop = true }) end
    walkers[i] = m
  end
end
camera.hold(Vec(4, Y + 9, 30), Vec(4, Y + 1, -10), {fov = 65})
clock.start{hour = 15.5, dayLength = 100000}
clock.pause()
local info = rays.info()
kke.log(string.format("rays: ray query %s, software now %s", tostring(info.rayQuery), tostring(info.software)))
local step, last, frames = 0, -1, 0
hook.Add("Think", "rays.demo", function(dt)
  frames = frames + 1
  local t = kke.time()
  for i, m in ipairs(walkers) do models.move(m, Vec(-8 + i * 2 + math.sin(t * 0.4 + i) * 2, Y, 14)) end
  local s = math.floor(t / STEP)
  if s ~= last and s <= 2 * #MODES then
    if last >= 0 then
      local i = rays.info()
      kke.log(string.format("rays: result %s %s: shadow pass %.3f ms on the GPU, %.1f fps", last >= #MODES and "moon" or "sun",
        MODES[last % #MODES + 1], i.ms, frames / STEP))
    end
    if s == 2 * #MODES then last = s; return end -- the whole list measured
    local night = s >= #MODES
    if night then clock.set(1.5) else clock.set(15.5) end
    local want = MODES[s % #MODES + 1]
    local got = rays.shadows(want)
    kke.log(string.format("rays: step %d %s %s -> %s", s, night and "moon" or "sun", want, got))
    last, frames = s, 0
  end
end)
