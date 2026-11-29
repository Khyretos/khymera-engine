-- luacheck: read globals clock weather terrain light materials
-- look.lua: how the site looks (Kees 2026-11-28, the release): the day and night clock, the clouds, the ground and the
-- land round the site as a textured terrain, and the site's light posts, which switch on at dusk ("a classic night
-- time destruction site with the light posts") and off at dawn.
--
-- What you can edit, and where:
--   scripts/00_balance.lua B.look: the start hour and the day's length, the weather, the terrain (size, hills, layers,
--     their colours or pictures, which ground boxes it draws), and a light post's default lamp.
--   levels/site.level.json: each "light_post" entity is a post (its place and yaw; props model, light_height,
--     color "r g b", intensity, range). The editor's Level panel moves them.
-- Tests and other scripts: shared.look.lightsOn(), shared.look.setHour(h).

local B, SITE = shared.balance, shared.site
local L = B.look or {}
local look = { posts = {}, on = false }
shared.look = look

-- The land: flat under the site, hills beyond, painted where the level's ground boxes are.
-- The picture to use: the cartoony copy when B.look.toon (tools/toon_textures.py makes them).
local function pic(file)
  if not file or not L.toon then return file end
  return (file:gsub("/color%.%a+$", "/color_toon.png"))
end

local T = L.terrain
if T and terrain and terrain.create then
  local layers = {}
  for i, l in ipairs(T.layers or {}) do
    local c = {}
    for k, v in pairs(l) do c[k] = v end
    c.texture = pic(l.texture)
    layers[i] = c
  end
  local ok, why = terrain.create { size = T.size, resolution = T.resolution, pos = Vec(0, 0, 0), height = T.height,
    seed = T.seed, plain = T.plain, plainHeight = 0, rim = T.rim, layers = layers }
  if not ok then
    print("look.lua: no terrain: " .. tostring(why))
  else
    -- Each ground box the terrain draws: its layer painted over its whole top, one dab per metre.
    for _, b in ipairs((shared.level or {}).brushes or {}) do
      local layer = T.paint and T.paint[b.material]
      if layer and b.shape == "box" and not b.cut and layer ~= 1 then
        local hx, hz = b.size.x / 2, b.size.z / 2
        for x = -hx + 0.5, hx, 1 do
          for z = -hz + 0.5, hz, 1 do terrain.paint(Vec(b.pos.x + x, 0, b.pos.z + z), 0.9, layer, 1) end
        end
      end
    end
  end
end

if weather and weather.set and L.weather then weather.set(L.weather) end

-- The materials' pictures (B.look.materials) on what you break.
if materials and materials.define and L.materials then
  local set = {}
  for id, m in pairs(L.materials) do set[id] = { texture = pic(m.texture), texture_size = m.size or 1 } end
  local ok, why = materials.define(set)
  if not ok then print("look.lua: materials: " .. tostring(why)) end
end

-- The light posts: a Synty light tower each (a box without the pack), and a lamp that is off by day.
local P = L.post or {}
local function num(v, d) return tonumber(v) or d end
for _, e in ipairs((shared.level or {}).entities or {}) do
  if e.class == "light_post" then
    local pr = e.props or {}
    local model = pr.model or P.model
    if shared.place and model then shared.place(model, e.pos, e.yaw or 0, { stand = P.stand, color = Vec(0.85, 0.7, 0.15) }) end
    look.posts[#look.posts + 1] = {
      pos = e.pos + Vec(0, num(pr.light_height, P.height or 4), 0),
      color = shared.vecOf and shared.vecOf(pr.color, P.color) or P.color,
      intensity = num(pr.intensity, P.intensity or 10), range = num(pr.range, P.range or 20),
    }
  end
end

local function setLights(on)
  look.on = on
  for _, p in ipairs(look.posts) do
    if on and not p.id and light and light.point then
      p.id = light.point { pos = p.pos, color = p.color, intensity = p.intensity, range = p.range, shadows = P.shadows }
    elseif p.id then
      light.set(p.id, { on = on })
    end
  end
end
look.lightsOn = function() return look.on end

if clock and clock.start and L.clock then
  clock.start { hour = L.clock.hour, dayLength = L.clock.dayLength }
  hook.Add("Dusk", "look.posts", function() setLights(true) end)
  hook.Add("Dawn", "look.posts", function() setLights(false) end)
  setLights(not clock.isDay())
  look.setHour = function(h)
    clock.set(h)
    clock.resume()
    setLights(not clock.isDay())
  end
end
print(("look.lua: %d light posts, clock %s"):format(#look.posts, clock and clock.time and clock.time() or "off"))
