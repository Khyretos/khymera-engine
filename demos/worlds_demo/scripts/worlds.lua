-- worlds.lua: the world algorithms showcase (demos/worlds_demo/README.md, task 165).
--
-- One demo, one scene per world-building algorithm, several small demos in each scene. Each scene
-- is its own file (scene_NN_<name>.lua) and is written to be read: it is the docs example for its
-- engine brick (docs/PROCEDURAL_WORLDS.md section 7 "165"). This file is only the frame round them:
-- it builds one small demo at a time, takes everything it made away again before the next one, and
-- draws the panel, the prompts and the camera.
--
-- Scenes (scene.next / scene.prev):
--   land        heightfield terrain: noise hills, ridges worn by rain, an island with a river, biomes
--   voxels      the voxel field: dig and build, blocks (greedy meshing), the chunks, 0.5 m vs 0.25 m
--   marching    marching cubes: blobs, caves, the same field through all four meshers
--   dual        dual contouring: cut stone sharp vs smooth, the bias, blocks on soft ground
--   farland     big land: streamed tiles round the camera, flying over kilometres of it
--   wfc tiled   Wave Function Collapse, simple tiled model: 2D tiles, watch it fill, hex, 3D
--   wfc sample  Wave Function Collapse, overlapping model: learn from a drawn sample, N 2 vs 3
--   kits        dual-grid kit pieces: solid corners decide the shape, the kit dresses it
--   dungeon     the dungeon generator: graph, rooms, corridors, dressed; the WFC dungeon
--   city        the building grammar and the city generator (task 156): lots, kit pieces, a town
--   deform      what may change in play: voxel dig zones, brittle pieces, bending patches
--   one world   every technique in its place on one land: heights, water, paint, town, caves, plants, life (task 163)
--
-- Controls (the shared demo layout, docs/INPUT.md "Demo controls"):
--   scene.next / scene.prev  the next algorithm        item.next / item.prev, 1-9  its small demos
--   reset                    a new seed                 the demo's own number key: the same seed again
--   use                      the demo's own action (on the bar)
--   interact                 overview camera / walk (every demo opens in its overview)
--   fire                     dig where you look (scenes with diggable voxels); aim + fire builds
--
-- Options for tests and videos (developer builds, KHY_OPTION_<NAME>):
--   SCENE=<name>  start in that scene         DEMO=<n>   that small demo (1 = the first)
--   SEED=<n>      the first seed              WALK=1     start walking, not in the overview
--   RESUME=1      open on the scene and demo left last time (else it opens on 1/12, land)
--   TOUR=<s>      by itself: every small demo of every scene in turn, <s> seconds each (default 8),
--                 overview camera, each demo's action once halfway; logs "worlds tour: ..." lines
--                 and "worlds tour: done" at the end (the test run and the videos)
--   ONLY=<name>   with TOUR: only that scene's demos
--   STAY=1        with TOUR: the window stays open after "worlds tour: done" (it closes by itself)

local opt = khy.option or function() return nil end
-- The city scene's 4 x 4 block town places about 2800 street pieces, lamps and trees from here (its
-- buildings' kit pieces come from city.kit in C++ and don't count): more than the 2000 a script may
-- own unless it says so (task 165b).
if models.limit then models.limit(8000) end
if player then pcall(player.steer, nil) end
local M = audio and audio.materials() or {}

-- ------------------------------------------------------------------ the scenes, from their files
-- Each scene file puts its table in shared.worldScenes[<order>] when it loads (and again when it is
-- saved while the game runs), so the list is read again each time a demo is built.
local function sceneList()
  local list = {}
  local keys = {}
  for k in pairs(shared.worldScenes or {}) do keys[#keys + 1] = k end
  table.sort(keys)
  for _, k in ipairs(keys) do list[#list + 1] = shared.worldScenes[k] end
  return list
end

-- ------------------------------------------------------------------ Synty pieces, loaded once
local cache, missing = {}, {}
local function load(pack, name)
  if pack == "" then pack = nil end
  local key = (pack and (pack .. "/") or "") .. name
  if cache[key] ~= nil then return cache[key] or nil end
  local id = models.load(key)
  cache[key] = id or false
  if not id then missing[#missing + 1] = key end
  return id
end

-- Places a model so its box's middle is at pos.x, pos.z and its bottom at pos.y (whatever its pivot),
-- turned by yaw degrees, scaled by a number or a Vec (the same as the WFC and dungeon demos').
local function placed(id, pos, yaw, scale)
  if type(scale) == "number" then scale = Vec(scale, scale, scale) end
  scale = scale or Vec(1, 1, 1)
  local lo, hi = models.bounds(id)
  local cx, cz = (lo.x + hi.x) * 0.5 * scale.x, (lo.z + hi.z) * 0.5 * scale.z
  local r = math.rad(yaw or 0)
  local ox, oz = cx * math.cos(r) + cz * math.sin(r), -cx * math.sin(r) + cz * math.cos(r)
  return models.spawn(id, { pos = Vec(pos.x - ox, pos.y - lo.y * scale.y, pos.z - oz), yaw = yaw or 0, scale = scale })
end

-- ------------------------------------------------------------------ what the current demo made
local made -- { models, bodies, lights, sounds, fx, voxels, breakables, decals, terrain, stream, wfc, gen }
local function fresh()
  return { models = {}, bodies = {}, lights = {}, sounds = {}, fx = {}, voxels = {}, breakables = {}, decals = {}, jobs = {}, rivers = {} }
end
made = fresh()

local function clear()
  profile.push("worlds clear")
  -- The list calls are one step; if one id in a list is already gone, take the rest one by one.
  if not pcall(models.remove, made.models) then for _, m in ipairs(made.models) do pcall(models.remove, m) end end
  if not pcall(physics.remove, made.bodies) then for _, b in ipairs(made.bodies) do pcall(physics.remove, b) end end
  for _, l in ipairs(made.lights) do pcall(light.remove, l) end
  for _, s in ipairs(made.sounds) do pcall(audio.stop, s, 0.6) end
  for _, f in ipairs(made.fx) do pcall(fx.stop, f) end
  for _, w in ipairs(made.voxels) do pcall(voxel.remove, w) end
  for _, b in ipairs(made.breakables) do pcall(breakable.remove, b) end
  for _, d in ipairs(made.decals) do pcall(decal.remove, d) end
  for _, j in ipairs(made.jobs) do pcall(j.cancel, j.id) end
  if city and city.clear then pcall(city.clear) end -- the city scene's kit pieces (WorldsCity.cpp)
  if made.terrain then pcall(terrain.remove) end
  if made.stream then pcall(terrain.streamStop) end
  if made.mist then pcall(mist.off) end
  if made.weather and weather then pcall(weather.set, "clear", 2) end
  if made.probes and probes then pcall(probes.clear) end
  if made.sea and water then pcall(water.remove, made.sea) end
  for _, r in ipairs(made.rivers or {}) do pcall(water.remove, r) end
  pcall(camera.range, 400)
  made = fresh()
  profile.pop()
end
local function keep(list, h) if h then list[#list + 1] = h end return h end

-- ------------------------------------------------------------------ state
local scenes = sceneList()
local sceneIx, demoIx = 1, 1
local seed = tonumber(opt("seed") or "") or store.load("worlds.seed", 165)
local TOUR = tonumber(opt("tour") or "")
if opt("tour") and not TOUR then TOUR = 8 end
local ONLY = opt("only")
local overview = opt("walk") ~= "1" -- WALK=1: start walking instead of the overview

local cur = { think = {}, use = nil, useLabel = nil, stats = {}, say = nil, dig = {}, view = nil, start = nil }
local queue, queueAt = {}, 1 -- work spread over frames: {fn}
local PER_FRAME = 48           -- queued pieces placed in one frame

local function sceneByName(name)
  for i, s in ipairs(scenes) do if s.name == name then return i end end
  return nil
end

-- ------------------------------------------------------------------ the context a demo builds with
-- Everything a demo makes goes through ctx, so the frame can take it away again.
local memo = {}      -- per demo: what its actions changed, kept over rebuilds (ctx.memo)
local rebuildSoon = false
local reframeSoon = false
local function makeCtx(key)
  memo[key] = memo[key] or {}
  local ctx = { seed = seed, M = M, opt = opt, memo = memo[key] }
  -- Build this demo again on the next frame (after an action changed ctx.memo).
  function ctx.rebuild() rebuildSoon = true end
  function ctx.load(pack, name) return load(pack, name) end
  -- The first of several names that is installed (a pack's names differ between versions).
  function ctx.first(pack, ...)
    local fresh = false
    for _, name in ipairs({ ... }) do
      local key = pack .. "/" .. name
      local id = cache[key]
      if id == nil then id = models.load(key) cache[key] = id or false fresh = true end
      if id then return id end
    end
    if fresh then missing[#missing + 1] = pack .. "/" .. select(1, ...) end
    return nil
  end
  function ctx.put(id, pos, yaw, scale) if id then return keep(made.models, placed(id, pos, yaw, scale)) end end
  function ctx.spawn(id, o) if id then return keep(made.models, models.spawn(id, o)) end end
  function ctx.box(spec) return keep(made.bodies, physics.box(spec)) end
  function ctx.sphere(spec) return keep(made.bodies, physics.sphere(spec)) end
  -- A floor under the demo: a little under y = 0 (physics.ground, khy/Ground.h), so pieces at 0 never
  -- flicker against it.
  function ctx.floor(width, depth, color, view)
    return keep(made.bodies, physics.ground({ width = width, depth = depth or width, viewDistance = view or width * 1.5,
                                              color = color or Vec(0.30, 0.36, 0.24), material = M.Grass or M.Dirt or 0 }))
  end
  -- Flat ground round a terrain tile, out to the horizon, just under the tile's level edge (terrain
  -- rim): the land seems to go on instead of ending in cut sides over the sky (task 165b).
  function ctx.surround(color, top)
    return keep(made.bodies, physics.ground({ top = top or 0, width = 4000, depth = 4000, viewDistance = 300,
                                              color = color or Vec(0.26, 0.42, 0.14), material = M.Grass or M.Dirt or 0 }))
  end
  -- The open sea round an island (water.sea; it goes again when the demo is left).
  function ctx.sea(spec) if water then made.sea = water.sea(spec) return made.sea end end
  function ctx.river(spec) if water and water.river then return keep(made.rivers, water.river(spec)) end end -- (row 163 r2)
  function ctx.light(spec) return keep(made.lights, light.point(spec)) end
  function ctx.fx(name, pos, o) return keep(made.fx, fx.start(name, pos, o)) end
  function ctx.sound(name, o) return keep(made.sounds, audio.event(name, o)) end
  function ctx.voxel(spec) return keep(made.voxels, voxel.create(spec)) end
  function ctx.breakable(spec) return keep(made.breakables, breakable.box(spec)) end
  function ctx.structure(spec) return keep(made.breakables, breakable.structure(spec)) end
  function ctx.decal(tex, pos, o) return keep(made.decals, decal.place(tex, pos, o)) end
  function ctx.terrain(spec)
    local ok, why = terrain.create(spec)
    if ok then made.terrain = true end
    return ok, why
  end
  function ctx.stream(spec)
    local ok, why = terrain.stream(spec)
    if ok then made.stream = true end
    return ok, why
  end
  function ctx.mist(spec) made.mist = true return mist.set(spec) end
  -- Weather for this demo (it clears again after): "rain", "fog", "snow" ... (weather.set).
  function ctx.weather(name, seconds) if weather then made.weather = true return weather.set(name, seconds or 2) end end
  -- Bounce light baked over a box (probes.bake); dark rooms go dim, lit floors bounce.
  function ctx.probes(spec) if probes then made.probes = true return probes.bake(spec) end end
  -- Work on workers: the job is cancelled if the demo is left before it is done.
  function ctx.wfc(spec, done) local id = wfc.start(spec, done) made.jobs[#made.jobs + 1] = { id = id, cancel = wfc.cancel } return id end
  function ctx.gen(name, params, done) local id = gen.start(name, params, done) made.jobs[#made.jobs + 1] = { id = id, cancel = gen.cancel } return id end
  -- Spread work over frames (PER_FRAME a frame): pieces appear in the order they were queued.
  function ctx.later(fn) queue[#queue + 1] = fn end
  function ctx.pending() return #queue - queueAt + 1 end
  function ctx.think(fn) cur.think[#cur.think + 1] = fn end
  function ctx.use(label, fn) cur.useLabel, cur.use = label, fn end
  function ctx.stat(key, text) cur.stats[key] = text end
  function ctx.say(text) cur.say = text end
  function ctx.view(pos, look) cur.view = { pos, look } end
  -- A camera flight instead of a still overview (camera.path shots {pos, look, t}).
  function ctx.path(shots, o) cur.path = { shots, o } cur.view = cur.view or { shots[1].pos, shots[1].look } end
  function ctx.start(pos, yaw) cur.start = { pos, yaw } end
  -- Two looks for a dark place: `above` while the overview camera is up (a sun, so the layout reads),
  -- `inside` once you walk in (lesson lighting/overview-of-a-dark-level-gets-its-own-mood).
  function ctx.moods(above, inside) cur.moods = { above, inside } end
  -- After a worker's result changed view or start: move the camera and the player there now.
  function ctx.reframe() reframeSoon = true end
  function ctx.diggable(w) cur.dig[#cur.dig + 1] = w end
  -- Coloured boxes for a map of glyphs (WFC results, the dungeon's grid): one box per run of the same
  -- glyph along a row, so a 40 x 30 map is a few hundred boxes. colors[glyph] = Vec or
  -- {color, height}; a glyph not in colors is left empty.
  function ctx.glyphs(rows, colors, o)
    o = o or {}
    local cell, base, at = o.cell or 1, o.y or 0, o.at or Vec(0, 0, 0)
    local h0 = o.height or 0.3
    local W, H = #rows[1], #rows
    for y = 1, H do
      local row = rows[y]
      local x = 1
      while x <= W do
        local g = row:sub(x, x)
        local run = 1
        while x + run <= W and row:sub(x + run, x + run) == g do run = run + 1 end
        local c = colors[g]
        if c then
          local color, h = c, h0
          if type(c) == "table" and c.color then color, h = c.color, c.height or h0 end
          local cx = at.x + ((x - 1) + run * 0.5 - W * 0.5) * cell
          local cz = at.z + ((y - 1) + 0.5 - H * 0.5) * cell
          ctx.box({ pos = Vec(cx, base + h * 0.5, cz), size = Vec(run * cell, h, cell * 0.98), static = true, color = color, material = M.Stone or 0 })
        end
        x = x + run
      end
    end
  end
  -- The middle of grid cell (x, y) of a W x H map drawn by ctx.glyphs.
  function ctx.cellPos(x, y, W, H, cell, at)
    at = at or Vec(0, 0, 0)
    return Vec(at.x + (x - 0.5 - W * 0.5) * cell, at.y, at.z + (y - 0.5 - H * 0.5) * cell)
  end
  return ctx
end

-- ------------------------------------------------------------------ the panel
local hud = ui.open([[
<rml>
<head>
  <style>
    body { font-family: Noto Sans; font-size: 15dp; color: #eef1f6; }
    div { display: block; }
    #card { position: absolute; left: 20dp; top: 20dp; width: 600dp; padding: 12dp 16dp; background-color: #10141ed8; border-radius: 10dp; }
    #scene { font-size: 21dp; font-weight: bold; color: #ffd27a; }
    #algo { color: #cfd6e4; margin-bottom: 6dp; }
    #demos { margin-bottom: 6dp; font-size: 14dp; }
    #about { margin-bottom: 6dp; }
    #stats { font-size: 14dp; color: #d8dde8; }
    .dim { color: #9aa3b8; font-size: 13dp; margin-top: 6dp; }
    .on { color: #ffd27a; font-weight: bold; }
    .khy-phone #card { width: 92%; left: 4%; top: 8dp; font-size: 13dp; }
  </style>
</head>
<body>
  <div id="card">
    <div id="scene">World algorithms</div>
    <div id="algo"></div>
    <div id="demos"></div>
    <div id="about"></div>
    <div id="stats"></div>
    <div class="dim" id="code"></div>
  </div>
</body>
</rml>]])

local function esc(s) return (tostring(s):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end

local hudTimer = 0
local function updateHud(force)
  if not force then
    hudTimer = hudTimer - khy.dt()
    if hudTimer > 0 then return end
  end
  hudTimer = 0.4
  local s = scenes[sceneIx]
  if not s then return end
  ui.text(hud, "scene", string.format("%d/%d  %s", sceneIx, #scenes, s.title))
  ui.text(hud, "algo", s.algorithm or "")
  local parts = {}
  for i, d in ipairs(s.demos) do
    parts[#parts + 1] = (i == demoIx) and ('<span class="on">' .. i .. " " .. esc(d.name) .. "</span>") or (i .. " " .. esc(d.name))
  end
  ui.rml(hud, "demos", table.concat(parts, "  ·  "))
  local d = s.demos[demoIx]
  ui.text(hud, "about", cur.say or d.about or "")
  local keys, rows = {}, {}
  for k in pairs(cur.stats) do keys[#keys + 1] = k end
  table.sort(keys)
  for _, k in ipairs(keys) do rows[#rows + 1] = esc(cur.stats[k]) end
  rows[#rows + 1] = string.format("seed %d%s", seed, #queue >= queueAt and string.format("  ·  placing %d", #queue - queueAt + 1) or "")
  ui.rml(hud, "stats", table.concat(rows, "<br/>"))
  ui.text(hud, "code", "Code: demos/worlds_demo/scripts/" .. (s.file or "") .. "  ·  Docs: " .. (s.docs or "docs/PROCEDURAL_WORLDS.md"))
end

local function prompts()
  local list = {
    { "scene.next", "next algorithm" },
    { "item.next", "next demo" },
    { "reset", "new seed" },
  }
  if cur.use then list[#list + 1] = { "use", cur.useLabel or "action" } end
  if #cur.dig > 0 then list[#list + 1] = { "fire", "dig" } end
  list[#list + 1] = { "interact", overview and "walk" or "overview" }
  controls.prompts(list)
end

-- ------------------------------------------------------------------ camera
local function applyCamera()
  if cur.moods then mood.set(overview and cur.moods[1] or cur.moods[2]) end
  -- Draw far enough for the overview (the camera draws 100 m unless told; a demo may ask for more).
  if cur.view then
    local d = (cur.view[1] - cur.view[2]):length()
    if d * 2.5 > camera.range() then camera.range(math.min(20000, d * 2.5)) end
  end
  if overview and cur.path then
    camera.path(cur.path[1], cur.path[2] or { loop = true })
  elseif overview and cur.view then
    camera.hold(cur.view[1], cur.view[2], { blend = TOUR and 0.6 or 1.0 })
  else
    camera.release(0.8)
  end
end

-- ------------------------------------------------------------------ music, per scene
-- Quiet music under the outdoor scenes, the dungeon's own under the dungeon (scene.music); it goes on
-- across that scene's demos and changes only when the scene's music does.
local musicName, musicVoice = nil, nil
local function playMusic(name)
  name = name or "desert"
  if name == musicName then return end
  if musicVoice then pcall(audio.stop, musicVoice, 2) end
  musicName = name
  if name == "dungeon" then
    musicVoice = audio.event("music.dungeon", { loop = true, volume = 0.25, category = "music", fade = 3 })
  else
    musicVoice = audio.event("music.desert", { loop = true, volume = 0.2, category = "music", fade = 3 })
  end
end

-- ------------------------------------------------------------------ building a demo
-- Puts the player on the ground under the demo's start: many starts are given high up, over hills whose height the
-- seed makes, and the far land's streamed tiles arrive a moment later. Until there is ground the player waits in the
-- air instead of falling (E13, the Steam Deck: still falling from 150 to 500 m when the scene changed).
local function toStart()
  local at = cur.start[1]
  local ground = physics.raycast(at, Vec(0, -1, 0), 1000)
  cur.landed = ground ~= nil
  if ground then player.teleport(Vec(at.x, ground.pos.y + 0.05, at.z))
  else player.teleport(at, nil, { seated = true }) end -- (held there, no spawn: the spawn guard has no ground to look for yet)
end

local function build()
  clear()
  scenes = sceneList()
  if #scenes == 0 then return end
  sceneIx = math.max(1, math.min(#scenes, sceneIx))
  local s = scenes[sceneIx]
  demoIx = math.max(1, math.min(#s.demos, demoIx))
  local d = s.demos[demoIx]
  cur = { think = {}, use = nil, useLabel = nil, stats = {}, say = nil, dig = {}, view = nil, start = nil }
  queue, queueAt = {}, 1
  -- Every scene opens on the same calm day; a demo may set its own mood, mist or weather.
  mood.set(s.mood or "clear_day")
  playMusic(s.music)
  local ctx = makeCtx(s.name .. "/" .. demoIx)
  profile.push("worlds build " .. s.name)
  local ok, err = pcall(d.build, ctx)
  profile.pop()
  if not ok then
    khy.log("worlds: " .. s.name .. " / " .. d.name .. " failed: " .. tostring(err))
    cur.say = "This demo hit an error (the log has it): " .. tostring(err)
  end
  if cur.start and player then
    -- (row 163 r3: a start on ground the demo just flattened had no collision under it yet, spawn guard exit 3)
    if terrain and terrain.settle and made.terrain then terrain.settle() end
    -- Many demos start in the air on purpose and build the world under it (voxels, tiles that stream in, jobs on a
    -- worker); whoever falls past it all comes back to the start (below). So a test run's spawn guard has nothing to say.
    player.mayFall(true)
    toStart()
  end
  store.save("worlds.scene", s.name)
  store.save("worlds.demo", demoIx)
  store.save("worlds.seed", seed)
  khy.log(string.format("worlds: %s / %s (seed %d)", s.name, d.name, seed))
  if #missing > 0 then
    khy.log("worlds: Synty pieces not found (plain shapes stand in): " .. table.concat(missing, ", "))
    missing = {}
  end
  applyCamera()
  prompts()
  updateHud(true)
end

-- ------------------------------------------------------------------ digging (scenes with voxels)
local debris = {}
local function dig(build)
  local from, dir = camera.position(), camera.forward()
  local best, bestW, bestN, bestM, bestD
  for _, w in ipairs(cur.dig) do
    local p, n, m, dd = voxel.ray(w, from, dir, overview and 120 or 10)
    if p and (not bestD or dd < bestD) then best, bestW, bestN, bestM, bestD = p, w, n, m, dd end
  end
  if not best then return end
  local ok, why
  if build then ok, why = voxel.build(bestW, best + bestN * 0.6, 0.9, "stone", { shape = "cube" })
  else ok, why = voxel.dig(bestW, best, 1.1) end
  if not ok then
    cur.say = "Not here: " .. tostring(why)
    updateHud(true)
    audio.event("ui.error", { category = "ui" })
    return
  end
  local snd = voxel.sound(bestW, bestM or "") or ""
  audio.event(snd ~= "" and snd or "impact.dirt", { pos = best, volume = 0.6, category = "effects" })
  fx.play("dust", best, { scale = 0.5 })
  input.rumble(0.15, 0.1, 0.06)
  if not build and #debris < 40 then
    for _ = 1, 3 do
      local v = bestN * (1.5 + math.random() * 2) + Vec(math.random() - 0.5, math.random(), math.random() - 0.5) * 2
      local id = physics.sphere { pos = best + bestN * 0.3, radius = 0.07, velocity = v, density = 1600, color = Vec(0.45, 0.36, 0.26), material = M.Dirt or 0 }
      if id then debris[#debris + 1] = { id = id, t = khy.time() + 3 } end
    end
  end
end

-- ------------------------------------------------------------------ the tour (TOUR=<seconds>)
local tourList, tourIx, tourT, tourUsed = {}, 0, 0, false
local function tourNext()
  tourIx = tourIx + 1
  local step = tourList[tourIx]
  if not step then
    khy.log("worlds tour: done")
    TOUR = nil
    -- The run is over: close the window (benchmarks and videos end here; STAY=1 keeps it open).
    if khy.quit and opt("stay") ~= "1" then khy.quit() end
    return
  end
  sceneIx, demoIx = step[1], step[2]
  tourT, tourUsed = 0, false
  build()
  khy.log(string.format("worlds tour: %s / %s", scenes[sceneIx].name, scenes[sceneIx].demos[demoIx].name))
end

-- ------------------------------------------------------------------ the frame
hook.Add("Init", "worlds.start", function()
  scenes = sceneList()
  -- It opens on the first scene (1/12, land), not on the one left last time (G998); RESUME=1 goes back there.
  local resume = opt("resume") == "1"
  sceneIx = sceneByName(opt("scene") or (resume and store.load("worlds.scene", "land")) or "land") or 1
  demoIx = tonumber(opt("demo") or "") or (resume and store.load("worlds.demo", 1)) or 1
  -- The day: the clock runs slowly, so the light is the same across the demos.
  clock.start({ hour = 10.5, dayLength = 3600 })
  sky.cloudVolume(0.45)
  sky.cloudShadows(0.4)
  if weather then weather.set("clear", 0) end
  if TOUR then
    for i, s in ipairs(scenes) do
      if not ONLY or s.name == ONLY then
        for j = 1, #s.demos do tourList[#tourList + 1] = { i, j } end
      end
    end
    khy.log(string.format("worlds tour: %d demos, %.0f s each", #tourList, TOUR))
    tourNext()
  else
    build()
  end
end)

local function pick(si, di)
  sceneIx, demoIx = si, di
  local n = #scenes
  if sceneIx < 1 then sceneIx = n elseif sceneIx > n then sceneIx = 1 end
  build()
  audio.event("ui.activate", { category = "ui" })
end

hook.Add("Think", "worlds.frame", function(dt)
  if rebuildSoon then
    rebuildSoon = false
    build()
  end
  -- A scene file saved while the game runs loads again and puts a new table in shared: build the
  -- demo you are on from it.
  local now = sceneList()[sceneIx]
  if now and scenes[sceneIx] and now ~= scenes[sceneIx] and not TOUR then
    khy.log("worlds: " .. now.name .. " changed, building it again")
    build()
  end
  if reframeSoon then
    reframeSoon = false
    if player and cur.start then toStart() end
    applyCamera()
  end
  -- Queued pieces.
  local n = 0
  while queue[queueAt] and n < PER_FRAME do
    local fn = queue[queueAt]
    queue[queueAt] = false
    queueAt = queueAt + 1
    local ok, err = pcall(fn)
    if not ok then khy.log("worlds: placing failed: " .. tostring(err)) end
    n = n + 1
  end
  -- The demo's own frame.
  for _, fn in ipairs(cur.think) do
    local ok, err = pcall(fn, dt)
    if not ok then
      khy.log("worlds: " .. tostring(err))
      cur.think = {}
      break
    end
  end
  -- Fell off the world (or through ground not streamed in yet): back to the demo's start.
  if player and cur.start then
    local p = player.position()
    if not cur.landed or (p and p.y < -150) then toStart() end
  end
  for i = #debris, 1, -1 do
    if khy.time() > debris[i].t then pcall(physics.remove, debris[i].id) table.remove(debris, i) end
  end
  if TOUR then
    tourT = tourT + dt
    if not tourUsed and tourT > TOUR * 0.5 and cur.use then
      tourUsed = true
      local ok, err = pcall(cur.use)
      if not ok then khy.log("worlds: action failed: " .. tostring(err)) end
      khy.log("worlds tour: action " .. (cur.useLabel or ""))
    end
    if tourT > TOUR then tourNext() end
  else
    local s = scenes[sceneIx]
    if s then
      if controls.pressed("scene.next") then pick(sceneIx + 1, 1)
      elseif controls.pressed("scene.prev") then pick(sceneIx - 1, 1)
      elseif controls.pressed("item.next") then pick(sceneIx, demoIx % #s.demos + 1)
      elseif controls.pressed("item.prev") then pick(sceneIx, (demoIx - 2) % #s.demos + 1)
      else
        for k = 1, math.min(9, #s.demos) do
          if controls.pressed("item." .. k) then pick(sceneIx, k) end
        end
      end
      if controls.pressed("reset") then
        seed = seed + 1
        build()
        audio.event("ui.toggle_on", { category = "ui" })
      end
      if controls.pressed("use") and cur.use then
        local ok, err = pcall(cur.use)
        if not ok then khy.log("worlds: action failed: " .. tostring(err)) end
        audio.event("ui.tick", { category = "ui" })
        prompts()
      end
      if controls.pressed("fire") and #cur.dig > 0 then dig(input.held("aim")) end
      if controls.pressed("interact") then
        overview = not overview
        applyCamera()
        prompts()
      end
    end
  end
  updateHud(false)
end)

hook.Add("Shutdown", "worlds.stop", function() clear() end)
