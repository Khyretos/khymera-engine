-- Instant bounce: a room lit only by light bouncing in through its door and off its walls, with a
-- lamp that switches on and off and walks along the room, and the sun going round fast.
-- MODE = "instant" (the default): the probes relight in full every frame from what their rays
-- saw once (kke/ProbeTransfer.h), so the walls follow the lamp at once. MODE = "live": the
-- probes relight a slice a frame and catch up in a second or two. Set MODE as the first line
-- to compare the two. Every two seconds it logs what the probes cost
-- ("instant bounce: ..."). (docs/RENDERING_PRINCIPLES.md "Instant bounce")
MODE = MODE or "instant"
SWITCH = SWITCH or 3 -- seconds between the lamp going on and off
-- The room: 12 x 4 x 10 m, light walls and a red one, a door in the front wall towards the sun.
local function box(pos, size, color) physics.box{pos = pos, size = size, static = true, color = color} end
local wall, red = Vec(0.8, 0.78, 0.74), Vec(0.85, 0.2, 0.15)
box(Vec(0, -0.25, 0), Vec(40, 0.5, 40), Vec(0.55, 0.55, 0.5))   -- the ground
box(Vec(0, 4.25, 0), Vec(12.6, 0.5, 10.6), wall)                -- roof
box(Vec(0, 2, -5.15), Vec(12.6, 4, 0.3), wall)                  -- back
box(Vec(-6.15, 2, 0), Vec(0.3, 4, 10.6), red)                   -- left: red
box(Vec(6.15, 2, 0), Vec(0.3, 4, 10.6), wall)                   -- right
box(Vec(-3.75, 2, 5.15), Vec(4.5, 4, 0.3), wall)                -- front, left of the door
box(Vec(3.75, 2, 5.15), Vec(4.5, 4, 0.3), wall)                 -- front, right of the door
box(Vec(0, 3.25, 5.15), Vec(3, 1.5, 0.3), wall)                 -- over the door
box(Vec(-2, 0.5, -2), Vec(1, 1, 1), Vec(0.3, 0.5, 0.8))         -- a blue crate
camera.hold(Vec(4.5, 2.2, 3.5), Vec(-3, 1.2, -3), {fov = 75})
clock.start{hour = 10, dayLength = 120} -- a day in two minutes: the sun goes round
local lamp, why = light.point{pos = Vec(-4, 2.5, -3), color = Vec(1, 0.75, 0.45), intensity = 6, range = 9}
if not lamp then kke.log("instant bounce: lamp: " .. tostring(why)) end
local ok, err = probes.bake{min = Vec(-5.5, 0.4, -4.5), max = Vec(5.5, 3.6, 4.5), spacing = 1, rays = 256, bounces = 2,
                            live = true, instant = MODE == "instant"}
kke.log("instant bounce: " .. MODE .. ", baked " .. tostring(ok or err))
local on, last, nextLog = true, 0, 2
hook.Add("Think", "instant_bounce.demo", function()
  local t = kke.time()
  if lamp then
    light.move(lamp, Vec(-4 + 8 * (0.5 + 0.5 * math.sin(t * 0.4)), 2.5, -3))
    if t - last >= SWITCH then
      on, last = not on, t
      light.set(lamp, {on = on})
    end
  end
  if t >= nextLog then
    nextLog = t + 2
    local p = probes.info()
    if p then
      kke.log(string.format("instant bounce: %s, %s, %.2f ms, %d patches, build %.0f%%, sweeps %d", MODE, p.instant and "instant" or "slices",
        p.instantMs, p.patches, p.build * 100, p.sweeps))
    end
  end
end)
