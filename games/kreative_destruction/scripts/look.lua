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
-- The cartoony look (Kees 2026-11-29: "flatter", "fit in with the Synty assets"): the engine flattens the photo
-- textures as they load (materials.stylize: smoothed detail, a few brightness steps, a pull toward each material's
-- Synty colour), and the light falls in soft bands (shading.toon). Without them (an older engine): the flattened
-- copies tools/toon_textures.py makes (color_toon.png).
local engineStyle = L.toon and materials and materials.stylize
if engineStyle then
  for pattern, style in pairs(L.stylize or {}) do materials.stylize(pattern, style) end
end
if L.toonLight and shading and shading.toon then shading.toon(L.toonLight) end
local function pic(file)
  if not file or not L.toon or engineStyle then return file end
  return (file:gsub("/color%.%a+$", "/color_toon.png"))
end

local T = L.terrain
-- Kees 16 Dec 00:22: CB's mountain backdrop round KD: the land past the town's plain rises in ridged mountains
-- (B.look.terrain.mountains: as CB's scenery.lua, ridged, higher), and the camera draws out to them on a PC.
-- KHY_OPTION_KD_MOUNTAINS=0: the low rolling rim and the old range (before).
local MTN = T and T.mountains and khy.option("kd_mountains") ~= "0" and T.mountains or nil
-- how far the camera draws (G492): to the hills round the land, less on a phone
if camera and camera.range and L.viewRange then
  local phone = input and input.style and input.style() == "touch"
  local range = phone and (L.viewRangePhone or L.viewRange) or ((MTN and MTN.viewRange) or L.viewRange)
  -- KHY_OPTION_VIEWRANGE=<m>: another range, for a before picture (G492: 100 = the old cut)
  camera.range(tonumber(khy.option and khy.option("viewrange")) or range)
end
if T and terrain and terrain.create then
  local layers = {}
  for i, l in ipairs(T.layers or {}) do
    local c = {}
    for k, v in pairs(l) do c[k] = v end
    c.texture = pic(l.texture)
    layers[i] = c
  end
  -- Kees 15 Dec 11:00 ("the grass is just a green colour"): with town 1 the land lies round town 1, flat over all of it,
  -- and draws its grass (town1.lua then hides its green ground box). B.look.terrain.town1; KHY_OPTION_TOWN1_LAND=0: as before.
  local U = T.town1
  local round1 = U and khy.option("town_layout") ~= "old" and khy.option("town1_land") ~= "0"
  local ok, why = terrain.create { size = round1 and U.size or T.size, resolution = round1 and U.resolution or T.resolution,
    pos = round1 and U.pos or Vec(0, 0, 0), height = MTN and MTN.height or T.height, seed = T.seed, plain = round1 and U.plain or T.plain, plainHeight = 0,
    rim = MTN and MTN.rim or T.rim, ridged = MTN and true or nil, feature = MTN and MTN.feature or nil,
    roughness = MTN and MTN.roughness or nil, layers = layers,
    -- KHY_OPTION_LAND_EDITS=ignore: the land as this script makes it, without the editor's saved work (G960: its cut
    -- showed as a grey patch over the grass box that was laid to walk on)
    edits = khy.option("land_edits") ~= "ignore" }
  look.town1Land = (ok and round1) and true or false
  -- Kees 19 Dec ("I could not remove part of the terrain"): once the land was edited in the editor (Terrain panel, Save:
  -- terrain_editor.kkterrain, heights, paint and holes), that work is the land: this script and town1.lua no longer
  -- paint, sink or cut it again on every run. KHY_OPTION_LAND_EDITS=ignore: the scripts' own work again (before).
  local handEdited = ok and terrain.info and terrain.info().edited and khy.option("land_edits") ~= "ignore" or false
  look.landEdited = handEdited
  if handEdited then print("look.lua: the land has the editor's saved work on it: no script paint, sinks or holes over it") end
  if ok then
    -- A hole in the land (town1.lua's pond): the land is this script's, so others ask with hook "HoleLand"
    hook.Add("HoleLand", "look.holeLand", function(pos, radius) if terrain.hole and not handEdited then terrain.hole(pos, radius) end end)
  end
  if not ok then
    print("look.lua: no terrain: " .. tostring(why))
  else
    -- Each ground box the terrain draws: its layer painted over its whole top, one dab per metre.
    local groundBoxes = {}
    for _, b in ipairs((shared.level or {}).brushes or {}) do
      local layer = T.paint and T.paint[b.material]
      -- A box that draws itself on the ground (paving, a kerb) hides the land under it: dirt there, so no grass
      -- blades (terrain.blades grows on the grass layer) stick up through it.
      if not layer and T.blades and b.shape == "box" and not b.cut and b.pos.y - b.size.y / 2 < 0.25 then layer = T.paint.dirt or 3 end
      if layer and b.shape == "box" and not b.cut and layer ~= 1 and b.pos.y - b.size.y / 2 < 0.25 then
        -- and no blades on it at all: the paint's soft edges left a quarter of the grass under a road (cloud frame 5 Dec)
        groundBoxes[#groundBoxes + 1] = { lo = b.pos - b.size * 0.5, hi = b.pos + b.size * 0.5 }
      end
      if layer and b.shape == "box" and not b.cut and layer ~= 1 and not handEdited then
        local hx, hz = b.size.x / 2, b.size.z / 2
        for x = -hx + 0.5, hx, 1 do
          for z = -hz + 0.5, hz, 1 do terrain.paint(Vec(b.pos.x + x, 0, b.pos.z + z), 0.9, layer, 1) end
        end
      end
    end
    -- Grass blade by blade on the grass layer (engine terrain.blades, Ghost of Tsushima's way), pressed down where
    -- you walk. B.look.terrain.blades = false keeps the bare ground.
    -- Density is editable (Inspector, game row: "Grass density", 0 = no blades) and KHY_OPTION_GRASS_DENSITY=<n> overrides it for a test run
    -- (the phone's scene pass: Scripts-drawn content is 46 ms of 130 in the 7 Dec capture; this is how it is A/B tested).
    -- A phone (touch) starts with 30 blades per m2 out to 20 m (7 Dec Xiaomi: 90 blades = 107.8 ms GPU, 30 @ 20 m = 98.5): the same
    -- sliders, only lighter defaults; a player or the editor can raise them.
    local phone = input and input.style and input.style() == "touch"
    local density = tonumber(khy.option("grass_density"))
    if T.blades and tune and tune.number then
      density = density or tune.number("grass.density", phone and 30 or T.blades.density or 90, 0, 300, "Grass density (blades per m2)",
        "How thick the grass blades are. 0 leaves the bare ground. Costs GPU time, most on a phone. Applies when the level loads.")
    end
    if T.blades and tune and tune.number then
      T.blades.radius = tonumber(khy.option("grass_radius")) or tune.number("grass.radius", phone and 20 or T.blades.radius or 40, 8, 120, "Grass draw distance (m)",
        "How far from the camera grass is drawn. Shorter is cheaper, most on a phone. Applies when the level loads.")
      T.blades.near = tune.number("grass.near", T.blades.near or 12, 2, 60, "Grass full-density distance (m)",
        "Out to here every blade is drawn; from there to the draw distance fewer and wider ones. Applies when the level loads.")
    elseif T.blades and tonumber(khy.option("grass_radius")) then T.blades.radius = tonumber(khy.option("grass_radius")) end
    if T.blades and density then T.blades.density = density end
    if T.blades and (density or 1) > 0 and terrain.blades then
      local okB, whyB = pcall(terrain.blades, T.blades)
      if not okB then print("look.lua: no grass blades: " .. tostring(whyB)) end
      -- No blades under what stands on the land: every breakable structure (the hut, its slab, the houses), the skip,
      -- and the static bodies scripts put down (the ramp), once everything is built (the first frames).
      if okB and terrain.bladesKeepOut then
        local frames = 0
        local function rect(lo, hi, list) list[#list + 1] = { lo = lo - Vec(0.15, 0, 0.15), hi = hi + Vec(0.15, 0, 0.15) } end
        shared.bladesKeepOutExtra = shared.bladesKeepOutExtra or {} -- other scripts add { lo = Vec, hi = Vec }
        local apply
        hook.Add("Think", "look.bladesKeepOut", function()
          frames = frames + 1
          if frames == 1 then apply() end -- the first frame too: behind the main menu there may be no third (below)
          if frames ~= 3 then return end
          hook.Remove("Think", "look.bladesKeepOut")
          apply()
        end)
        -- again when a script lays something on the land later (the pickup's road and parking: pickup.lua)
        shared.bladesKeepOutRefresh = function() if frames >= 3 then apply() end end
        -- Sinks the land under a ground box (lo..hi on the ground, top at height) by `sink` m, so it can't come up
        -- through it in patches (town.lua: the land ends mid-town). The terrain is this script's (the engine lets only
        -- it change the land), so others ask with hook "SinkLand".
        hook.Add("SinkLand", "look.sinkLand", function(lo, hi, height, sink)
          if handEdited then return end -- the editor's saved land already has it (see look.landEdited)
          for x = lo.x, hi.x + 10, 20 do
            for z = lo.z, hi.z + 10, 20 do terrain.flatten(Vec(math.min(x, hi.x), 0, math.min(z, hi.z)), 25, height - sink, 1) end
          end
        end)
        apply = function()
          local list = {}
          for _, st in pairs(shared.structures or {}) do
            for _, p in ipairs(st.parts or {}) do
              local c = (st.origin or Vec(0, 0, 0)) + p.pos
              local r = math.max(p.size.x, p.size.z) / 2 -- turned parts: their widest half all round
              if c.y - p.size.y / 2 < (st.origin or Vec(0, 0, 0)).y + 0.6 then rect(c - Vec(r, 0, r), c + Vec(r, 0, r), list) end
            end
          end
          local E = shared.economy
          if E and E.skipMin then rect(E.skipMin, E.skipMax, list) end
          if shared.cartRamp then
            local R = shared.cartRamp()
            if R and R.deck and R.foot then -- the slope and its deck lie between these, about 2 m wide
              local a, b = R.deck, R.foot
              rect(Vec(math.min(a.x, b.x) - 1.2, 0, math.min(a.z, b.z) - 1.2), Vec(math.max(a.x, b.x) + 1.2, 0, math.max(a.z, b.z) + 1.2), list)
            end
          end
          for _, r in ipairs(groundBoxes) do list[#list + 1] = r end
          for _, r in ipairs(shared.bladesKeepOutExtra) do list[#list + 1] = r end
          print(("look.lua: grass blades kept out of %d places"):format(terrain.bladesKeepOut(list)))
        end
        -- Also at Init (the first update, once every script has run) and on the first frame: behind the main menu the game
        -- stops after 0.75 s (GameShellModule kTitleSettle) and its Think with it; on the phone the first frames are slow, so
        -- frame 3 came after that and the menu's backdrop showed blades on the road (phone n105, 7 Dec; after Play it was clean).
        hook.Add("Init", "look.bladesKeepOut", function() apply() end)
      end
      if okB and terrain.bladesPush and hook and player and player.position then
        hook.Add("Think", "look.blades", function()
          terrain.bladesPush({ pos = player.position(), radius = T.blades.pushRadius or 0.6 })
        end)
      end
    end
  end
end

if weather and weather.set and L.weather then weather.set(L.weather) end

-- The materials' pictures (B.look.materials) on what you break.
if materials and materials.define and L.materials then
  local set = {}
  for id, m in pairs(L.materials) do set[id] = { texture = pic(m.texture), texture_size = m.size or 1, texture_tint = m.tint } end
  local ok, why = materials.define(set)
  if not ok then print("look.lua: materials: " .. tostring(why)) end
end

-- The light posts (Kees 2026-11-29: "the light should come from the lamps themselves"). Each post is a Synty light
-- tower (a box without the pack) with its lamp heads (B.look.post.heads, in the model's own space: x right, y up, z
-- its front): a lens on each that glows at night, and the light itself just in front of the lens, aimed down at the
-- ground (`aim` m out along the lens's look, `drop` down), fading as real light does, so the bright pool is under the
-- lamps and the lamps are the brightest thing in the dark. Off by day.
local P = L.post or {}
-- G420 (OFF by default): KHY_OPTION_LAMP_HEADS=0 makes a post ONE light (its 4 heads sit within 0.6 m of each other: 16 lights for
-- 4 posts, the night's lamp loop on the Xiaomi), but only a post farther than KHY_OPTION_LAMP_NEAR m (default 7) from the camera;
-- nearer ones keep a light a head. NOT the default: the pool under a post differs (cloud 22:00 picture: 17.8% of pixels over 16/255
-- at near 7, 5.4% at near 20, 0.0% at near 40), so it is only a phone A/B switch for the fps the merge would buy.
local MERGE = khy.option("lamp_heads") == "0"
local mergeNear = tonumber(khy.option("lamp_near")) or tonumber(P.mergeNear) or 7
look.groups = {}
local function num(v, d) return tonumber(v) or d end
local lensModel = models and models.load and models.load(P.lens or "models/lamp_lens.obj") or nil
local function turn(v, yaw) -- model space to world, about up
  local r = math.rad(yaw)
  local c, s = math.cos(r), math.sin(r)
  return Vec(v.x * c + v.z * s, v.y, -v.x * s + v.z * c)
end
for _, e in ipairs((shared.level or {}).entities or {}) do
  if e.class == "light_post" then
    local pr = e.props or {}
    local model = pr.model or P.model
    local yaw = e.yaw or 0
    if shared.place and model then shared.place(model, e.pos, yaw, { stand = P.stand, color = Vec(0.85, 0.7, 0.15) }) end
    local color = shared.vecOf and shared.vecOf(pr.color, P.color) or P.color
    local heads = (P.heads or {})[model] or { { pos = Vec(0, num(pr.light_height, P.height or 4), 0), pitch = 30 } }
    local each = num(pr.intensity, P.intensity or 10) / #heads
    local group = { posts = {}, pos = Vec(0, 0, 0), intensity = each * #heads, range = num(pr.range, P.range or 20), color = color, near = nil }
    for _, h in ipairs(heads) do
      local at = e.pos + turn(h.pos, yaw)
      local pitch = math.rad(h.pitch or 30)
      local dir = turn(Vec(0, -math.sin(pitch), math.cos(pitch)), yaw + (h.yaw or 0))
      local post = { lensAt = at, dir = dir, color = color, intensity = each, range = num(pr.range, P.range or 20),
                     pos = at + dir * (P.aim or 0.5) - Vec(0, P.drop or 0.3, 0) }
      if lensModel and (P.heads or {})[model] then -- on a real lamp head only
        local lensAt = at + dir * (P.lensOut or 0.01)
        post.lens = models.spawn(lensModel, { pos = lensAt, group = "site/lamps" })
        models.aim(post.lens, lensAt, dir)
      end
      look.posts[#look.posts + 1] = post
      group.posts[#group.posts + 1] = post
      group.pos = group.pos + post.pos
    end
    group.pos = group.pos / math.max(#group.posts, 1)
    if MERGE and #group.posts > 1 then
      look.groups[#look.groups + 1] = group
      for _, post in ipairs(group.posts) do post.group = group end
    end
  end
end

-- level: how far on the lamps are, 0..1 (they fade over B.lampFade.seconds from the Dusk or Dawn event, so the ground's
-- light never jumps in one frame).
local function showLights(level)
  local eye = camera and camera.position and camera.position()
  for _, g in ipairs(look.groups) do -- (a merged post: heads near the camera, else one light for all)
    g.near = eye ~= nil and (eye - g.pos):length() < mergeNear
    if level > 0 and not g.id and not g.near and light and light.point then
      g.id = light.point { pos = g.pos, color = g.color, intensity = g.intensity * level, range = g.range, shadows = P.shadows,
                           inverseSquare = P.inverseSquare }
    elseif g.id then
      light.set(g.id, { on = level > 0 and not g.near, intensity = g.intensity * level })
    end
  end
  for _, p in ipairs(look.posts) do
    local headsOn = not p.group or p.group.near
    if headsOn and level > 0 and not p.id and light and light.point then
      p.id = light.point { pos = p.pos, color = p.color, intensity = p.intensity * level, range = p.range, shadows = P.shadows,
                           inverseSquare = P.inverseSquare }
    elseif p.id then
      light.set(p.id, { on = level > 0 and headsOn, intensity = p.intensity * level })
    end
    if p.lens then
      models.glow(p.lens, "", p.color * ((P.glow or 6) * level))
      local t = 0.55 + 0.45 * level
      models.tint(p.lens, Vec(t, t, 0.5 + 0.5 * level))
    end
  end
end
look.level, look.target = 0, 0
-- KHY_OPTION_LAMP_FADE=<s> overrides the fade for a test run (0 = the old one-frame switch).
local function lampSeconds() return tonumber(khy.option("lamp_fade")) or tonumber((B.lampFade or {}).seconds) or 0 end
-- KHY_OPTION_LAMPS=off: the posts stay dark at night (a test run that looks at the moonlight alone, G611).
local lampsOff = khy.option("lamps") == "off"
-- G974: `later` leaves the lights themselves to this script's own Think. A light belongs to the script that placed it
-- (light.set refuses another's: "17 is not a light this script placed"), and shared.look.setHour runs as its caller (the
-- console, a test): it set lights look.lua placed, or placed lights look.lua could never set again.
local lightsDue = false
local function setLights(on, atOnce, later)
  look.on = on
  look.target = (on and not lampsOff) and 1 or 0
  local fade = lampSeconds()
  if atOnce or fade <= 0 then look.level = look.target end
  if later then lightsDue = true else showLights(look.level) end
end
local nearClock = 0
hook.Add("Think", "look.lampfade", function(dt)
  if lightsDue then lightsDue = false; showLights(look.level) end
  if #look.groups > 0 and look.level > 0 then -- which merged posts are near the camera, 4 times a second
    nearClock = nearClock + (dt or 0)
    if nearClock >= 0.25 then nearClock = 0; showLights(look.level) end
  end
  if look.level == look.target then return end
  local fade = math.max(lampSeconds(), 0.01)
  local step = (dt or 0) / fade
  look.level = look.target > look.level and math.min(look.target, look.level + step) or math.max(look.target, look.level - step)
  showLights(look.level)
end)
look.lightsOn = function() return look.on end
look.fadeSeconds = function() return lampSeconds() end

if clock and clock.start and L.clock then
  -- KHY_OPTION_START_HOUR=<h>: a test run starts at that hour (the sunset film).
  clock.start { hour = tonumber(khy.option("start_hour")) or L.clock.hour, dayLength = L.clock.dayLength, warmth = L.clock.warmth }
  -- G611: little colour by moonlight (the grass stayed noon-green beside blue walls); KHY_OPTION_NIGHT_SAT=1 = the old look
  local nightSat = tonumber(khy.option("night_sat") or "") or L.clock.nightSaturation
  if nightSat and clock.nightSaturation then clock.nightSaturation(nightSat) end
  hook.Add("Dusk", "look.posts", function() setLights(true) end)
  hook.Add("Dawn", "look.posts", function() setLights(false) end)
  setLights(not clock.isDay(), true) -- a game that starts at night has them on at once
  -- Day and night as a player setting (G539, Settings > Game): the cycle, always day or always night; the lamps follow at once
  local MODE_KEY = "kd.dayNight"
  if settings and settings.add then
    settings.add {
      key = MODE_KEY, kind = "choice", default = "cycle", values = { "cycle", "day", "night" },
      options = { "Day and night", "Always day", "Always night" }, label = "Time of day",
      hint = "Whether the day turns into night (the light posts come on), or it stays day or night on every job.",
    }
  end
  local function applyMode()
    if not (clock.mode and settings and settings.get) then return end
    clock.mode(settings.get(MODE_KEY) or "cycle")
    setLights(not clock.isDay(), true)
  end
  applyMode()
  if hook.Add then hook.Add("Settings", "look.dayNight", function(key) if key == MODE_KEY then applyMode() end end) end
  look.setHour = function(h)
    clock.set(h)
    clock.resume()
    setLights(not clock.isDay(), true, true) -- the clock was moved, not run: the lamps follow (next frame, as look.lua)
  end
end
print(("look.lua: %d light posts, clock %s"):format(#look.posts, clock and clock.time and clock.time() or "off"))
