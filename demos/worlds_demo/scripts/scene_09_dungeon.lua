-- scene_09_dungeon.lua: the dungeon generators (kke/Gen.h, gen.* in Lua, docs/WORLD_GENERATORS.md).
--
-- A playable dungeon is a graph first (which room joins which, where the loops are, which is the
-- boss's), then rooms, then corridors, then pieces: WFC alone makes pretty noise, not a level
-- (Dormans 2010; Bucklew, Caves of Qud, GDC 2019). The "dungeon" generator runs those stages in
-- order: rooms dropped without touching, joined by a minimum spanning tree plus a few extra links
-- (loops), L-shaped corridors, then the POLYGON_Dungeon pieces, then markers (spawn, torches,
-- chests, the boss). The same generator runs from a terminal: ./kke gen dungeon --seed 42 (the
-- panel shows the command for what you see). "wfc" is task 162's Wave Function Collapse dungeon,
-- through the same gen.* calls.

local MAP = {
  ["#"] = { color = Vec(0.24, 0.23, 0.22), height = 2.0 }, ["."] = { color = Vec(0.62, 0.55, 0.44), height = 0.1 },
  [","] = { color = Vec(0.48, 0.42, 0.34), height = 0.1 }, ["+"] = { color = Vec(0.70, 0.45, 0.22), height = 0.15 },
  S = { color = Vec(0.3, 0.8, 0.4), height = 0.3 }, B = { color = Vec(0.85, 0.2, 0.18), height = 0.3 }, C = { color = Vec(0.95, 0.8, 0.2), height = 0.3 },
  t = { color = Vec(0.62, 0.55, 0.44), height = 0.1 },
  -- The rule book's gates and things (task 195, docs/RULE_BOOKS.md): doors in their key's colour.
  ["1"] = { color = Vec(1.0, 0.8, 0.2), height = 1.6 }, ["2"] = { color = Vec(0.3, 0.6, 1.0), height = 1.6 }, ["3"] = { color = Vec(1.0, 0.3, 0.25), height = 1.6 },
  K = { color = Vec(1.0, 0.95, 0.6), height = 0.5 }, ["="] = { color = Vec(0.55, 0.42, 0.3), height = 1.8 },
  b = { color = Vec(0.12, 0.12, 0.14), height = 0.35 }, f = { color = Vec(0.9, 0.25, 0.15), height = 0.4 },
  o = { color = Vec(0.4, 0.36, 0.3), height = 0.6 }, ["%"] = { color = Vec(0.35, 0.35, 0.4), height = 2.0 },
}

local function where(layout, x, y) -- 1-based cell to metres (the layout's grid is centred on 0)
  return Vec((x - 0.5) * layout.cell - layout.width * layout.cell * 0.5, 0, (y - 0.5) * layout.cell - layout.height * layout.cell * 0.5)
end

-- The graph's links as a row of beads between the room centres (gold: a loop, an extra way round).
local function links(ctx, layout, scale, at)
  for _, l in ipairs(layout.links or {}) do
    local a, b = layout.nodes[l.a], layout.nodes[l.b]
    if a and b then
      local pa = where(layout, a.x + a.w * 0.5 - 0.5, a.y + a.h * 0.5 - 0.5) * scale + at
      local pb = where(layout, b.x + b.w * 0.5 - 0.5, b.y + b.h * 0.5 - 0.5) * scale + at
      local n = math.max(2, math.floor((pb - pa):length() / 1.2))
      for k = 0, n do
        local p = pa + (pb - pa) * (k / n)
        ctx.sphere { pos = Vec(p.x, 2.6, p.z), radius = 0.22, static = true, color = l.loop and Vec(1, 0.8, 0.2) or Vec(0.4, 0.75, 1.0) }
      end
    end
  end
end

-- The map as boxes, one metre a cell (so the whole plan fits the view).
local function plan(ctx, layout, at)
  ctx.glyphs(layout.map, MAP, { cell = 1, at = at or Vec(0, 0, 0) })
end

-- The pieces the generator chose, centred on their position, bottom at its height; a box where a pack
-- is missing. Walls collide through the layout's colliders (one per run of wall cells).
local function pieces(ctx, layout)
  local missingPiece = {}
  local GATES = { SM_Env_Door_Bars_01 = true, SM_Env_CrackedRock_01 = true, SM_Env_Door_Large_Stone_01 = true }
  for _, p in ipairs(layout.placements or {}) do
    if not GATES[p.asset] then ctx.later(function()
      local id = ctx.load(p.pack, p.asset)
      if id then
        ctx.put(id, p.pos, p.yaw, p.scale)
      elseif not missingPiece[p.asset] then
        missingPiece[p.asset] = true
      end
    end) end
  end
  for _, c in ipairs(layout.colliders or {}) do
    -- Gates (doors, cracked walls) stay open here: this scene shows the generator; the keys,
    -- doors and bombs are played in ./kke demo wfc (task 195).
    if not c.gate then ctx.box { pos = c.pos, size = c.size, static = true, visible = not ctx.load("POLYGON_Dungeon", "SM_Env_Wall_01"), color = Vec(0.3, 0.28, 0.26), material = ctx.M.Stone or 0 } end
  end
  -- The floor under it all, a little under the tiles.
  ctx.floor(layout.width * layout.cell + 8, layout.height * layout.cell + 8, Vec(0.2, 0.19, 0.18), layout.width * layout.cell)
end

-- Torches, the brazier's fire and the spawn from the markers. Lights are few (16 for everything),
-- so only the torches nearest the entrance get one; every torch gets its flame.
local function markers(ctx, layout)
  local spawn = layout.spawn or Vec(0, 0, 0)
  local torches = {}
  for _, m in ipairs(layout.markers or {}) do
    if m.kind == "torch" then torches[#torches + 1] = m end
  end
  table.sort(torches, function(a, b) return (a.pos - spawn):length() < (b.pos - spawn):length() end)
  for k, m in ipairs(torches) do
    local flame = m.pos + Vec(0, 2.2, 0)
    ctx.fx("torch", flame)
    if k <= 9 then ctx.light { pos = flame, color = Vec(1.0, 0.58, 0.26), intensity = 7, range = 10, inverseSquare = true, shadows = k <= 2 } end
  end
  for _, m in ipairs(layout.markers or {}) do
    if m.kind == "boss" then
      ctx.fx("campfire", m.pos)
      ctx.light { pos = m.pos + Vec(0, 1.2, 0), color = Vec(1.0, 0.4, 0.2), intensity = 12, range = 14, inverseSquare = true }
      ctx.sound("fire.torch", { pos = m.pos, loop = true, volume = 0.6, near = 1, range = 16 })
    end
  end
  ctx.stat("c", string.format("%d torches (lights on the %d nearest the entrance)", #torches, math.min(9, #torches)))
  return spawn
end

local function command(ctx, layout)
  ctx.stat("a", string.format("%s seed %d: %d x %d cells, %d rooms, %d links, made in %.2f ms", layout.generator, layout.seed, layout.width, layout.height,
    #(layout.nodes or {}), #(layout.links or {}), layout.ms or 0))
  ctx.stat("b", "again: " .. (layout.command or ""))
end

-- Dark and torchlit when you walk in; from the overview a high sun shows the layout (task 165b).
local function dark(ctx)
  ctx.moods("worlds_dungeon_above", "night")
  ctx.sound("ambience.cave_drips", { loop = true, volume = 0.45, category = "ambience", fade = 2 })
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[9] = {
  name = "dungeon", title = "Dungeon generator", music = "dungeon", file = "scene_09_dungeon.lua", docs = "docs/WORLD_GENERATORS.md",
  algorithm = "Graph first: rooms, a spanning tree plus loops, corridors, then pieces and markers",
  demos = {
    {
      name = "stage by stage",
      about = "stopAfter stops the generator after a stage: rooms, graph (blue beads: the tree, gold: loops), corridors, dress (the Synty pieces), spawns (torches, the boss). Action: the next stage.",
      build = function(ctx)
        local stages = { "rooms", "graph", "corridors", "dress", "spawns" }
        local k = ctx.memo.stage or 1
        local layout = gen.run("dungeon", { seed = ctx.seed, width = 40, height = 30, rooms = 10, stopAfter = stages[k] })
        command(ctx, layout)
        ctx.stat("d", string.format("stage %d of %d: %s", k, #stages, stages[k]))
        if k <= 3 then
          plan(ctx, layout)
          if k >= 2 then links(ctx, layout, 1 / layout.cell, Vec(0, 0, 0)) end
          ctx.floor(70, 56, Vec(0.15, 0.15, 0.16))
          ctx.view(Vec(0.1, 40, 24), Vec(0, 0, 1))
          ctx.start(Vec(0, 3, 0))
        else
          pieces(ctx, layout)
          if k >= 5 then markers(ctx, layout) dark(ctx) end
          local span = layout.width * layout.cell
          ctx.view(Vec(0.1, span * 0.75, span * 0.42), Vec(0, 0, 0))
          ctx.start((layout.spawn or Vec(0, 0, 0)) + Vec(0, 1, 0))
        end
        ctx.use("next stage", function() ctx.memo.stage = k % #stages + 1 ctx.rebuild() end)
      end,
    },
    {
      name = "dressed",
      about = "The whole dungeon from POLYGON_Dungeon tiles and walls, lit by its torches; walk from the entrance (S) to the boss room (B), the room most steps away. Every seed is reachable end to end (tests/test_gen.cpp).",
      build = function(ctx)
        local layout = gen.run("dungeon", { seed = ctx.seed, width = 40, height = 30, rooms = 9, loops = 0.3 })
        command(ctx, layout)
        pieces(ctx, layout)
        markers(ctx, layout)
        dark(ctx)
        -- Low mist in the rooms, and the torchlight bounced off the floors and walls (light probes over
        -- the whole dungeon, baked over the next frames from the wall colliders).
        ctx.mist { thickness = 0.8, density = 0.35, coverage = 0.6, drift = 0.15, base = 0 }
        local span = Vec(layout.width * layout.cell * 0.5, 0, layout.height * layout.cell * 0.5)
        ctx.probes { min = Vec(-span.x, 0.2, -span.z), max = Vec(span.x, 4, span.z), spacing = 4, bounces = 2 }
        local s = layout.spawn or Vec(0, 0, 0)
        ctx.view(s + Vec(0, 26, 22), s + Vec(0, 0, -10))
        ctx.start(s + Vec(0, 1, 0))
      end,
    },
    {
      name = "loops 0 vs 1",
      about = "The same seed with loops = 0 (left: a tree, one way to every room, dead ends) and loops = 1 (right: many ways round, fewer dead ends). Gold beads are the extra links.",
      build = function(ctx)
        for k, loops in ipairs({ 0, 1 }) do
          local layout = gen.run("dungeon", { seed = ctx.seed, width = 32, height = 26, rooms = 9, loops = loops, stopAfter = "corridors" })
          local at = Vec((k - 1.5) * 36, 0, 0)
          plan(ctx, layout, at)
          links(ctx, layout, 1 / layout.cell, at)
          ctx.stat(string.char(96 + k), string.format("loops = %d: %d links for %d rooms", loops, #(layout.links or {}), #(layout.nodes or {})))
        end
        ctx.floor(100, 50, Vec(0.15, 0.15, 0.16))
        ctx.view(Vec(0.1, 52, 30), Vec(0, 0, 1))
        ctx.start(Vec(0, 3, 0))
      end,
    },
    {
      name = "WFC dungeon",
      about = "The 'wfc' generator: task 162's corridor blocks and rooms solved by Wave Function Collapse with a path constraint, on a worker (gen.start), then dressed the same way.",
      build = function(ctx)
        ctx.gen("wfc", { seed = ctx.seed, width = 9, height = 7 }, function(layout)
          if not layout.ok then ctx.stat("a", "wfc: no answer for this seed (" .. tostring(layout.error) .. "); reset tries another") return end
          command(ctx, layout)
          pieces(ctx, layout)
          markers(ctx, layout)
          local s = layout.spawn or Vec(0, 0, 0)
          ctx.view(Vec(0.1, layout.width * layout.cell * 0.8, layout.height * layout.cell * 0.5), Vec(0, 0, 0))
          ctx.start(s + Vec(0, 1, 0))
          ctx.reframe()
        end)
        dark(ctx)
        ctx.view(Vec(0.1, 90, 50), Vec(0, 0, 0))
      end,
    },
  },
}
