-- scene_07_wfc_sample.lua: Wave Function Collapse, the overlapping model (khy/WfcModels.h, docs/WFC.md).
--
-- No rules are written at all: you draw a small example, the solver cuts it into every N x N window
-- (turned and mirrored too, `symmetry`), counts how often each window appears, and fills a bigger
-- grid so that every N x N window of the output is one it saw in the example. Out comes more of the
-- same kind of thing: rooms like the drawn rooms, a river that winds like the drawn one. After
-- Gumin 2016 (MIT); reimplemented, not copied.

-- The examples, drawn by hand. Every row is as long as the first.
local ROOMS = {
  "##########",
  "#....#...#",
  "#....#...#",
  "#.........",
  "#....#...#",
  "###.######",
  "#........#",
  "#........#",
  "#........#",
  "##########",
}
local RIVER = {
  "gggggggggggg",
  "ggggsswsgggg",
  "gggsswwsgggg",
  "ggsswwssgftg",
  "ggswwssggfff",
  "ggswssgggftf",
  "gsswsggggggg",
  "gswwsggfffgg",
  "gswssggftfgg",
  "sswsgggfffgg",
  "swwsgggggggg",
  "swssgggggggg",
}
local LOOK = {
  ["#"] = { color = Vec(0.32, 0.30, 0.29), height = 1.8 }, ["."] = { color = Vec(0.72, 0.63, 0.48), height = 0.1 },
  g = { color = Vec(0.36, 0.58, 0.24), height = 0.3 }, s = { color = Vec(0.85, 0.77, 0.52), height = 0.2 },
  w = { color = Vec(0.18, 0.42, 0.72), height = 0.1 }, f = { color = Vec(0.15, 0.36, 0.15), height = 1.0 },
  t = { color = Vec(0.42, 0.28, 0.16), height = 1.4 },
}

local function report(ctx, key, r, what)
  if not r.ok then
    ctx.stat(key, what .. ": no answer (" .. tostring(r.failure) .. "); reset tries another seed")
  else
    ctx.stat(key, string.format("%s: %d x %d in %.1f ms, %d decisions, %d backtracks", what, r.width, r.height, r.ms or 0, r.decisions or 0, r.backtracks or 0))
  end
end

-- The example itself, drawn small beside the output, so you can compare.
local function sample(ctx, rows, at)
  ctx.glyphs(rows, LOOK, { cell = 1, at = at })
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[7] = {
  name = "wfc sample", title = "Wave Function Collapse: from a sample", file = "scene_07_wfc_sample.lua", docs = "docs/WFC.md",
  algorithm = "Learn every N x N window of a drawn example, fill a bigger grid with only those windows",
  demos = {
    {
      name = "rooms",
      about = "A 10 x 10 drawing of rooms, walls and doorways (left) becomes a 40 x 30 floor of rooms like it (right). Nothing told it what a room is. Action: N = 3 or 4.",
      build = function(ctx)
        local n = ctx.memo.n or 3
        sample(ctx, ROOMS, Vec(-30, 0, 0))
        ctx.wfc({ name = "worlds: rooms", sample = ROOMS, n = n, size = { 40, 30 }, seed = ctx.seed, symmetry = 8, periodic = true }, function(r)
          report(ctx, "a", r, "rooms, N = " .. n)
          if r.ok then ctx.glyphs(r.map, LOOK, { cell = 1, at = Vec(8, 0, 0) }) end
        end)
        ctx.floor(110, 70, Vec(0.22, 0.22, 0.24))
        ctx.view(Vec(-6, 48, 30), Vec(-6, 0, 2))
        ctx.start(Vec(8, 1, 0))
        ctx.sound("ambience.cave_drips", { loop = true, volume = 0.3, category = "ambience", fade = 2 })
        ctx.use("N = " .. (n == 3 and 4 or 3), function() ctx.memo.n = n == 3 and 4 or 3 ctx.rebuild() end)
      end,
    },
    {
      name = "N 2 vs 3",
      about = "The same river example with windows of 2 (left) and 3 (right). N = 2 only keeps which colour sits beside which: noise. N = 3 keeps the shapes: a river with banks, woods with a trunk inside.",
      build = function(ctx)
        sample(ctx, RIVER, Vec(0, 0, -24))
        for k, n in ipairs({ 2, 3 }) do
          ctx.wfc({ name = "worlds: river N" .. n, sample = RIVER, n = n, size = { 26, 26 }, seed = ctx.seed, symmetry = 8, periodic = true }, function(r)
            report(ctx, string.char(96 + k), r, "river, N = " .. n)
            if r.ok then ctx.glyphs(r.map, LOOK, { cell = 1, at = Vec((k - 1.5) * 30, 0, 10) }) end
          end)
        end
        ctx.floor(120, 100, Vec(0.22, 0.22, 0.24))
        ctx.view(Vec(0.1, 70, 50), Vec(0, 0, 0))
        ctx.start(Vec(0, 1, 30))
        ctx.sound("ambience.water", { loop = true, volume = 0.35, category = "ambience", fade = 2 })
      end,
    },
    {
      name = "as drawn or turned",
      about = "symmetry = 1 learns the example only as drawn: the river runs the same way it does in the drawing (left). symmetry = 8 also learns it turned and mirrored: it runs every way (right).",
      build = function(ctx)
        for k, sym in ipairs({ 1, 8 }) do
          ctx.wfc({ name = "worlds: river sym" .. sym, sample = RIVER, n = 3, size = { 26, 26 }, seed = ctx.seed, symmetry = sym, periodic = true }, function(r)
            report(ctx, string.char(96 + k), r, "symmetry " .. sym)
            if r.ok then ctx.glyphs(r.map, LOOK, { cell = 1, at = Vec((k - 1.5) * 30, 0, 0) }) end
          end)
        end
        ctx.floor(120, 70, Vec(0.22, 0.22, 0.24))
        ctx.view(Vec(0.1, 62, 40), Vec(0, 0, 0))
        ctx.start(Vec(0, 1, 22))
      end,
    },
  },
}
