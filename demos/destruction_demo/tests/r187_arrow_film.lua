-- r187_arrow_film.lua (QW row 187, bow arrows): a side-on film of four arrows, from the real bullet.fire answers.
-- Copy to demos/destruction_demo/scripts/zz_r187_arrow_film.lua (every .lua in scripts/ is loaded; delete it after), then run
--   KHY_FIXED_DT=60 KHY_SKIP_INTRO=1 KHY_QUIT_AT_FRAME=900 destruction_demo   (film frames 60-900 at real speed)
-- Up in the air 30 m over the field (nothing else in sight), a steel plate (0.6 x 0.6 m, 2 mm by the library) and a wood
-- block stand 6 m from where the arrows start. Every 3 s one arrow is fired with bullet.fire{kind = "arrow"}; what it
-- hit comes back at once, and the script then draws the arrow's flight at a tenth of its speed (an orange ball, with a
-- dotted trail) along that answer: in to the hit, then back off (ricochet), on through (through) or in to its depth
-- (stopped). A sign over the lane says which shot it is; every answer is logged as "TEST r187 ...".
--   1. 45 m/s straight at the steel: glances off.   2. 80 m/s at the steel: goes through.
--   3. 45 m/s from above at 45 degrees: glances off.   4. 55 m/s at the wood: sticks, about 4 cm in.
local B = Vec(0, 30, 60)                     -- the lane's start, high over the field
local SLOW = 0.1                             -- the film shows the flight at a tenth of real speed
local plate = physics.box { pos = B + Vec(0, 1.5, -6), size = Vec(0.6, 0.6, 0.02), static = true, color = Vec(0.55, 0.6, 0.65) }
bullet.made(plate, "steel")
local wood = physics.box { pos = B + Vec(1.5, 1.5, -6.2), size = Vec(0.4, 0.4, 0.4), static = true, color = Vec(0.6, 0.42, 0.25) }
bullet.made(wood, "wood")
local SHOTS = {
  { "45 m/s at steel", B + Vec(0, 1.5, 0), Vec(0, 0, -45) },
  { "80 m/s at steel", B + Vec(0, 1.5, 0), Vec(0, 0, -80) },
  { "45 m/s at steel, 45 deg from above", B + Vec(0, 7.5, 0), Vec(0, -45 * 0.7071, -45 * 0.7071) },
  { "55 m/s at wood", B + Vec(1.5, 1.5, 0), Vec(0, 0, -55) },
}
-- Held 1.5 s in, after the demo has set its own camera (held at load, the demo's camera won: Windows 21 Dec). The camera
-- stands level with the lane (2 m lower than the first take), looking a little up, so the first glance is clear of the
-- HUD at the bottom; shot 3 comes in from above the top edge.
timer.Simple(1.5, function() camera.hold(B + Vec(9, 2, -3), B + Vec(0, 3, -3), { fov = 50, blend = 0 }) end)
local label = sign.add { pos = B + Vec(0, 9, -3), title = "Row 187: bow arrows", text = "flight shown at a tenth of its speed", reach = 60 }
local ball, trail, legs, legAt, legT = nil, {}, nil, 1, 0
local t0, shot = nil, 0

local function reflect(d, n) return d - n * (2 * d:dot(n)) end

-- The flight as straight legs {from, to, speed}, from bullet.fire's first hit.
local function legsOf(from, v, h)
  local speed, dir = v:length(), v:normalized()
  if not h then return { { from, from + dir * 12, speed } } end
  local first = { from, h.pos, speed }
  if h.ricochet then
    local out = reflect(h.dir or dir, h.normal):normalized()
    return { first, { h.pos, h.pos + out * 4, math.max(h.out or speed * 0.5, 1) } }
  elseif h.through then
    return { first, { h.exit or h.pos, (h.exit or h.pos) + dir * 6, math.max(h.out or 1, 1) } }
  end
  return { first, { h.pos, h.pos + dir * (h.depth or 0), 2 } }  -- stuck: in to its depth, slowly
end

local function fire(k)
  local s = SHOTS[k]
  for _, d in ipairs(trail) do physics.remove(d) end  -- the last shot's dots go first, or this shot hits them
  trail = {}
  local hits = bullet.fire(s[2], s[3], { kind = "arrow", ignore = ball })
  local h = hits[1]
  if h then
    print(string.format("TEST r187 %d %s: material %s ricochet %s through %s stopped %s speed %.1f out %.1f depth %.3f",
      k, s[1], tostring(h.material), tostring(h.ricochet), tostring(h.through), tostring(h.stopped), h.speed or -1, h.out or -1, h.depth or 0))
  else
    print(string.format("TEST r187 %d %s: no hit", k, s[1]))
  end
  sign.text(label, "Row 187: " .. s[1], h and (h.ricochet and "glances off" or h.through and "goes through" or h.stopped and
    string.format("sticks, %.0f mm in", (h.depth or 0) * 1000) or "hit") or "missed")
  legs, legAt, legT = legsOf(s[2], s[3], h), 1, 0
  if not ball then ball = physics.sphere { pos = s[2], radius = 0.04, static = true, color = Vec(1, 0.5, 0.1) } end
  physics.setPosition(ball, s[2])
end

local lastDot = 0
hook.Add("Think", "r187.film", function()
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  if shot < #SHOTS and t >= 1 + 3 * shot then shot = shot + 1; fire(shot); lastDot = 0 end
  if not legs or not legs[legAt] then return end
  local leg = legs[legAt]
  local len = (leg[2] - leg[1]):length()
  legT = legT + (1 / 60) * SLOW * leg[3]
  if legT >= len then
    legT, legAt = 0, legAt + 1
    physics.setPosition(ball, leg[2])
    return
  end
  local at = leg[1] + (leg[2] - leg[1]) * (legT / math.max(len, 1e-4))
  physics.setPosition(ball, at)
  if t - lastDot > 0.05 and #trail < 120 then
    lastDot = t
    trail[#trail + 1] = physics.sphere { pos = at, radius = 0.012, static = true, color = Vec(1, 0.8, 0.4) }
  end
end)
