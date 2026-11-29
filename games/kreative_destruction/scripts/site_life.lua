-- site_life.lua: the site feels lived in (Kees 2026-11-29: "a lively place", sand "where you walk over it and then you
-- see the steps"): footprints where you walk on soft ground, a little dust off your steps, darker wet mud patches on the
-- dirt, and sound beds that follow the clock (day: the town and birds; night: crickets; wind always).
--
-- A real sand and mud layer that dents under your feet and piles up is an engine feature (asked of ENGINE); this is
-- what the game does with decals, effects and the sound library until then.
--
-- What you can edit, and where: B.life in scripts/00_balance.lua (which ground takes footprints, stride, size, how long
-- they stay; the step dust; the mud patches' count, sizes, colour and shine; the sound beds). Level: "site_spot"
-- entities named "mud" are mud patches too (props size). Tests: shared.life.prints(), shared.life.mud.

local B = shared.balance
local L = B.life or {}
local life = { mud = {}, printCount = 0 }
shared.life = life

local matName = {}
for name, id in pairs(audio and audio.materials() or {}) do matName[id] = name end

-- Mud: patches on the level's dirt ground boxes, at seeded places (the same each game), and the level's "mud" spots.
local M = L.mud
if M and decal and decal.place then
  local dirt = {}
  for _, b in ipairs((shared.level or {}).brushes or {}) do
    if b.material == "dirt" and b.shape == "box" then dirt[#dirt + 1] = b end
  end
  local seed = M.seed or 1
  local function rnd() -- a small LCG: the same patches every game, whatever else used math.random
    seed = (seed * 1103515245 + 12345) % 2147483648
    return seed / 2147483648
  end
  local function patch(pos, size)
    local angle = rnd() * 6.28
    local id = decal.place(M.decal or "puddle", pos, { size = size, angle = angle, color = M.tint or M.color, opacity = M.opacity,
                                             roughness = M.roughness, depth = 0.4 })
    if not id and M.fallback then -- the game's own mud.png isn't there (tools/toon_textures.py makes it): the engine's
      id = decal.place(M.fallback, pos, { size = size, angle = angle, color = M.color, opacity = M.opacity,
                                          roughness = M.roughness, depth = 0.4 })
    end
    if id then life.mud[#life.mud + 1] = { id = id, pos = pos, size = size } end
  end
  for _, b in ipairs(dirt) do
    for _ = 1, M.count or 0 do
      local x = b.pos.x + (rnd() - 0.5) * b.size.x * 0.85
      local z = b.pos.z + (rnd() - 0.5) * b.size.z * 0.85
      patch(Vec(x, b.pos.y + b.size.y / 2, z), M.size[1] + rnd() * (M.size[2] - M.size[1]))
    end
  end
  for _, e in ipairs((shared.level or {}).entities or {}) do
    if e.class == "site_spot" and (e.props or {}).name == "mud" then patch(e.pos, tonumber(e.props.size) or 2) end
  end
end

-- Footprints and step dust: one print a stride, left and right in turn, on soft ground.
local F, D = L.footprints, L.stepDust
local last, left, steps = nil, true, 0
hook.Add("Think", "site_life.steps", function()
  if not F or not player.position then return end
  local at = player.position()
  if not last then last = at return end
  local moved = Vec(at.x - last.x, 0, at.z - last.z)
  if moved:length() < F.stride then return end
  last = at
  local hit = physics.raycast(at + Vec(0, 0.3, 0), Vec(0, -1, 0), 0.8)
  if not hit then return end
  local ground = matName[hit.material]
  if not (ground and F.on[ground]) then return end
  local dir = moved:normalized()
  local side = Vec(-dir.z, 0, dir.x) * (left and -F.side or F.side)
  left = not left
  local id = decal.place("footprint", hit.pos + side, { normal = hit.normal, size = F.size, angle = math.atan(dir.x, dir.z),
                                                       color = F.color, opacity = F.opacity, life = F.life, fade = F.fade })
  if id then life.printCount = life.printCount + 1 end
  steps = steps + 1
  if D and fx and fx.play and steps % (D.every or 1) == 0 then fx.play(D.fx, hit.pos, { scale = D.scale, floor = hit.pos.y }) end
end)
life.prints = function() return life.printCount end

-- The sound beds: day or night by the clock (look.lua's Dawn/Dusk), the wind always.
local A = L.ambience
local playing = {}
local function bed(list)
  for _, v in ipairs(playing) do audio.stop(v) end
  playing = {}
  if not A or not audio or not audio.event then return end
  local function start(e)
    local v = audio.event(e.event, { loop = true, volume = e.volume, category = "ambience", fade = A.fadeIn })
    if v then playing[#playing + 1] = v end
  end
  for _, e in ipairs(list or {}) do start(e) end
  for _, e in ipairs(A.always or {}) do start(e) end
end
local function now() return not (clock and clock.isDay) or clock.isDay() end
if A then
  bed(now() and A.day or A.night)
  hook.Add("Dawn", "site_life.bed", function() bed(A.day) end)
  hook.Add("Dusk", "site_life.bed", function() bed(A.night) end)
end
print(("site_life.lua: %d mud patches, footprints on %s"):format(#life.mud, F and "soft ground" or "nothing"))
