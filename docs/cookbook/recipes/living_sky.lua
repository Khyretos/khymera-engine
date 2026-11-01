-- A living sky: twinkling stars, the Milky Way, shooting stars, and clouds that change shape,
-- take the sun's and the moon's light and drop shadows that drift over the ground.
-- Every STEP seconds the next scene. SCENES = {...} as the first line picks your own list;
-- the sky.* numbers (0 = off) and the player's Settings > SKY rows turn each part down.
-- VOLUME = 1 as the first line draws the same skies with volumetric clouds instead of the flat layer.
STEP = STEP or 15
sky.cloudVolume(VOLUME or 0)
SCENES = SCENES or {
  { name = "fair day, cloud shadows", hour = 11, weather = "partly_cloudy" },
  { name = "broken cloud at sunset", hour = 18.6, weather = "partly_cloudy" },
  { name = "clear night: stars and Milky Way", hour = 0.5, weather = "clear" },
  { name = "moonlit clouds", hour = 23, weather = "partly_cloudy" },
  { name = "storm with lightning", hour = 15, weather = "storm" },
}
Y = 0
terrain.create{size = 600, resolution = 151, flat = true, pos = Vec(0, Y, 0)}
-- Pale blocks and a yard, so the cloud shadows read as they pass.
physics.box{pos = Vec(0, Y + 0.05, -60), size = Vec(160, 0.1, 160), static = true, color = Vec(0.8, 0.78, 0.72)}
for i = 0, 9 do
  physics.box{pos = Vec(-60 + i * 14, Y + 3, -40 - (i % 3) * 25), size = Vec(5, 6, 5), static = true, color = Vec(0.75, 0.72, 0.68)}
end
camera.hold(Vec(0, Y + 14, 40), Vec(0, Y + 40, -120), {fov = 75})
clock.start{hour = SCENES[1].hour, dayLength = 100000}
clock.pause()
local last = -1
hook.Add("Think", "living_sky.demo", function()
  local s = math.floor(kke.time() / STEP) % #SCENES + 1
  if s ~= last then
    last = s
    local scene = SCENES[s]
    clock.set(scene.hour)
    weather.set(scene.weather, 0)
    local life = sky.life()
    kke.log(string.format("living sky: %s (twinkle %.2f, meteors %.2f, cloud motion %.2f, light %.2f, shadows %.2f, volume %.2f)",
      scene.name, life.twinkle, life.meteors, life.cloudMotion, life.cloudLight, life.cloudShadows, life.cloudVolume))
  end
end)
