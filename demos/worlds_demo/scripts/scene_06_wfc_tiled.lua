-- scene_06_wfc_tiled.lua: Wave Function Collapse, the simple tiled model (kke/Wfc.h, wfc.*, docs/WFC.md).
--
-- Every cell starts as "could be any piece". The solver picks the cell with the fewest choices left
-- (lowest entropy), picks one piece for it (by weight), then crosses out every piece in the
-- neighbours that no longer fits, and so on outwards (propagation). When a cell runs out of
-- choices it undoes its last decisions (backtracking) instead of starting over. Same seed, same
-- result, on every machine. After Gumin 2016 and DeBroglie (both MIT); reimplemented, not copied.
--
-- The pieces here are written out one per turn (symmetry "X") so the rules are plain to read; the
-- WFC demo's kits use symmetry = "L" / "T" / "I" to make the turned copies by themselves.

-- ---------------------------------------------------------------- 1. corridors from pieces with sides
-- Sides go +x, +y, -x, -y. "f" is an open floor edge, "w" a wall. Two sides fit when they match.
local O, W = "f", "w"
local CORRIDORS = {
  { name = "rock", glyph = "#", weight = 5, sides = { W, W, W, W } },
  { name = "hall_x", glyph = "-", weight = 3, sides = { O, W, O, W } },
  { name = "hall_y", glyph = "|", weight = 3, sides = { W, O, W, O } },
  { name = "bend_a", glyph = "1", sides = { O, O, W, W } },
  { name = "bend_b", glyph = "2", sides = { W, O, O, W } },
  { name = "bend_c", glyph = "3", sides = { W, W, O, O } },
  { name = "bend_d", glyph = "4", sides = { O, W, W, O } },
  { name = "tee_a", glyph = "5", weight = 0.5, sides = { O, O, O, W } },
  { name = "tee_b", glyph = "6", weight = 0.5, sides = { W, O, O, O } },
  { name = "tee_c", glyph = "7", weight = 0.5, sides = { O, W, O, O } },
  { name = "tee_d", glyph = "8", weight = 0.5, sides = { O, O, W, O } },
  { name = "cross", glyph = "+", weight = 0.3, sides = { O, O, O, O } },
  { name = "end_a", glyph = "a", weight = 0.4, sides = { O, W, W, W } },
  { name = "end_b", glyph = "b", weight = 0.4, sides = { W, O, W, W } },
  { name = "end_c", glyph = "c", weight = 0.4, sides = { W, W, O, W } },
  { name = "end_d", glyph = "d", weight = 0.4, sides = { W, W, W, O } },
}
local OPEN = {}
for _, t in ipairs(CORRIDORS) do OPEN[t.glyph] = t.sides end

-- Each piece drawn as 3 x 3 small cells: '#' rock, '.' floor. A run of the same glyph along a row is
-- one box, so the whole map is a few hundred boxes.
local function expand(map)
  local out = {}
  for y = 1, #map do
    local r1, r2, r3 = {}, {}, {}
    for x = 1, #map[y] do
      local s = OPEN[map[y]:sub(x, x)]
      local open = s and s[1] ~= W or s and s[2] ~= W or s and s[3] ~= W or s and s[4] ~= W
      local function g(o) return o and "." or "#" end
      -- +y is the next row down the map (larger z), -y the row before.
      r1[#r1 + 1] = "#" .. g(s and s[4] == O) .. "#"
      r2[#r2 + 1] = g(s and s[3] == O) .. g(open) .. g(s and s[1] == O)
      r3[#r3 + 1] = "#" .. g(s and s[2] == O) .. "#"
    end
    out[#out + 1] = table.concat(r1)
    out[#out + 1] = table.concat(r2)
    out[#out + 1] = table.concat(r3)
  end
  return out
end

-- ---------------------------------------------------------------- 2. land kinds with neighbour rules
local LAND = {
  { name = "deep", glyph = "D", weight = 2, sides = "d" },
  { name = "water", glyph = "w", weight = 2, sides = "w" },
  { name = "sand", glyph = "s", weight = 1, sides = "s" },
  { name = "grass", glyph = "g", weight = 4, sides = "g" },
  { name = "forest", glyph = "f", weight = 3, sides = "f" },
  { name = "hill", glyph = "h", weight = 1.5, sides = "h" },
  { name = "peak", glyph = "p", weight = 0.6, sides = "p" },
}
-- Each piece fits itself (same side label); `turned` adds the pairs that may touch, in every
-- direction: deep - water - sand - grass - forest - hill - peak, a coast that always has a beach.
local LAND_PAIRS = { { "deep", "+x", "water" }, { "water", "+x", "sand" }, { "sand", "+x", "grass" }, { "grass", "+x", "forest" },
                     { "forest", "+x", "hill" }, { "grass", "+x", "hill" }, { "hill", "+x", "peak" } }
-- The same pairs on a hex grid, whose first direction is +q.
local HEX_PAIRS = {}
for _, p in ipairs(LAND_PAIRS) do HEX_PAIRS[#HEX_PAIRS + 1] = { p[1], "+q", p[3] } end
local LAND_LOOK = {
  D = { color = Vec(0.10, 0.22, 0.45), height = 0.2 }, w = { color = Vec(0.18, 0.40, 0.70), height = 0.3 },
  s = { color = Vec(0.85, 0.77, 0.52), height = 0.45 }, g = { color = Vec(0.36, 0.58, 0.24), height = 0.6 },
  f = { color = Vec(0.16, 0.38, 0.16), height = 0.9 }, h = { color = Vec(0.48, 0.44, 0.36), height = 1.6 },
  p = { color = Vec(0.92, 0.93, 0.96), height = 2.8 },
}

-- Show the result cell by cell in the order the solver decided them (r.order), `per` cells a frame.
local function reveal(ctx, r, place, per)
  local i = 0
  ctx.think(function()
    for _ = 1, per do
      i = i + 1
      local cell = r.order and r.order[i]
      if not cell then return end
      place(cell)
    end
  end)
end

local function report(ctx, r, what)
  if not r.ok then
    ctx.stat("a", what .. ": no answer (" .. tostring(r.failure) .. "); press reset for another seed")
  else
    ctx.stat("a", string.format("%s: %d x %d%s in %.1f ms, %d decisions, %d backtracks, %d tries", what, r.width, r.height,
      (r.depth or 1) > 1 and (" x " .. r.depth) or "", r.ms or 0, r.decisions or 0, r.backtracks or 0, r.tries or 1))
  end
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[6] = {
  name = "wfc tiled", title = "Wave Function Collapse: tiles", file = "scene_06_wfc_tiled.lua", docs = "docs/WFC.md",
  algorithm = "Pick the cell with the fewest choices, choose a piece, cross out what no longer fits; backtrack when stuck",
  demos = {
    {
      name = "corridors",
      about = "16 pieces with open (f) and wall (w) sides; a path constraint keeps every corridor joined to the entrance (top left) and the exit (bottom right). Action: how it picks the next cell.",
      build = function(ctx)
        local picks = { "entropy", "fewest", "scanline" }
        local k = ctx.memo.pick or 1
        local W_, H_ = 18, 13
        local all = {}
        for _, t in ipairs(CORRIDORS) do if t.name ~= "rock" then all[#all + 1] = t.name end end
        local r = wfc.solve { name = "worlds: corridors", tiles = CORRIDORS, size = { W_, H_ }, seed = ctx.seed, pick = picks[k], border = "rock",
                              path = { tiles = all, ends = { { 2, 2 }, { W_ - 1, H_ - 1 } } } }
        report(ctx, r, "corridors (pick " .. picks[k] .. ")")
        if r.ok then
          ctx.glyphs(expand(r.map), { ["#"] = { color = Vec(0.30, 0.28, 0.27), height = 1.6 }, ["."] = { color = Vec(0.70, 0.62, 0.48), height = 0.1 } }, { cell = 1 })
        end
        ctx.floor(80, 60, Vec(0.25, 0.25, 0.25))
        ctx.view(Vec(0.1, 52, 22), Vec(0, 0, 2))
        ctx.start(ctx.cellPos(5, 5, W_ * 3, H_ * 3, 1) + Vec(0, 1, 0))
        ctx.use("pick rule", function()
          ctx.memo.pick = k % #picks + 1
          ctx.rebuild()
        end)
      end,
    },
    {
      name = "watch it fill",
      about = "Seven kinds of land and which may touch which (deep, water, sand, grass, forest, hill, peak). The cells appear in the order the solver decided them: it grows from where it is surest.",
      build = function(ctx)
        local Wd, Hd, cell = 36, 26, 2
        ctx.wfc({ name = "worlds: land", tiles = LAND, turned = LAND_PAIRS, size = { Wd, Hd }, seed = ctx.seed }, function(r)
          report(ctx, r, "land")
          if not r.ok then return end
          reveal(ctx, r, function(i)
            local x, y = (i - 1) % Wd + 1, (i - 1) // Wd + 1
            local g = r.map[y]:sub(x, x)
            local look = LAND_LOOK[g]
            if look then
              local p = ctx.cellPos(x, y, Wd, Hd, cell)
              ctx.box { pos = Vec(p.x, look.height * 0.5, p.z), size = Vec(cell * 0.96, look.height, cell * 0.96), static = true, color = look.color }
            end
          end, 12)
        end)
        ctx.floor(110, 90, Vec(0.2, 0.2, 0.22))
        ctx.view(Vec(0.1, 70, 40), Vec(0, 0, 2))
        ctx.start(Vec(0, 4, 30))
        ctx.sound("ambience.wind_soft", { loop = true, volume = 0.35, category = "ambience", fade = 2 })
      end,
    },
    {
      name = "hex",
      about = "The same land rules on a hex grid (grid = 'hex'): six neighbours, so coasts and ridges run at more angles. Hex cells are drawn as posts at their centres.",
      build = function(ctx)
        local Wd, Hd, s = 30, 24, 1.3
        ctx.wfc({ name = "worlds: hex land", grid = "hex", tiles = LAND, turned = HEX_PAIRS, size = { Wd, Hd }, seed = ctx.seed }, function(r)
          report(ctx, r, "hex land")
          if not r.ok then return end
          reveal(ctx, r, function(i)
            local q, rr = (i - 1) % Wd, (i - 1) // Wd
            local g = r.map[rr + 1]:sub(q + 1, q + 1)
            local look = LAND_LOOK[g]
            if look then
              -- Axial (q, r) to the plane: pointy-top hexes.
              local x = s * math.sqrt(3) * (q + rr * 0.5) - s * math.sqrt(3) * (Wd * 0.5 + Hd * 0.25)
              local z = s * 1.5 * rr - s * 1.5 * Hd * 0.5
              ctx.box { pos = Vec(x, look.height * 0.5, z), size = Vec(s * 1.5, look.height, s * 1.5), static = true, color = look.color }
            end
          end, 12)
        end)
        ctx.floor(140, 90, Vec(0.2, 0.2, 0.22))
        ctx.view(Vec(0.1, 75, 40), Vec(0, 0, 0))
        ctx.start(Vec(0, 4, 32))
      end,
    },
    {
      name = "3D",
      about = "A cube grid (grid = 'cube'), up is a direction too: stone must stand on stone or the ground, a roof sits on stone with air above. Out come towers, steps and bridges of 1 m blocks.",
      build = function(ctx)
        -- Every face fits every face ("h"); the bans say what may not stand on what (+y is up).
        local tiles = {
          { name = "air", glyph = ".", weight = 7, sides = "h" },
          { name = "stone", glyph = "#", weight = 3, sides = "h" },
          { name = "roof", glyph = "^", weight = 1, sides = "h" },
          { name = "ground", glyph = "_", weight = 1, sides = "h" },
        }
        local ban = {}
        for _, under in ipairs({ "air", "roof" }) do
          for _, over in ipairs({ "stone", "roof" }) do ban[#ban + 1] = { under, "+y", over } end
        end
        for _, t in ipairs({ "air", "stone", "roof", "ground" }) do ban[#ban + 1] = { t, "+y", "ground" } end
        local Wd, Ht, Dp = 14, 8, 14
        -- The bottom layer is ground; nothing else may be ground.
        local fixed = {}
        for x = 1, Wd do for z = 1, Dp do fixed[#fixed + 1] = { x = x, y = 1, z = z, tile = "ground" } end end
        ctx.wfc({ name = "worlds: 3D blocks", grid = "cube", tiles = tiles, size = { Wd, Ht, Dp }, seed = ctx.seed, fixed = fixed, ban = ban }, function(r)
          report(ctx, r, "3D blocks")
          if not r.ok then return end
          local colors = { stone = Vec(0.55, 0.53, 0.50), roof = Vec(0.62, 0.24, 0.18) }
          reveal(ctx, r, function(i)
            local name = r.pieces and r.pieces[i] or r.tiles[i]
            local c = colors[name]
            if not c then return end
            local x = (i - 1) % Wd
            local y = ((i - 1) // Wd) % Ht
            local z = (i - 1) // (Wd * Ht)
            local h = name == "roof" and 0.35 or 1
            ctx.box { pos = Vec(x - Wd * 0.5 + 0.5, y - 1 + h * 0.5, z - Dp * 0.5 + 0.5), size = Vec(0.98, h, 0.98), static = true, color = c, material = ctx.M.Stone or 0 }
          end, 10)
        end)
        ctx.floor(60, 60, Vec(0.3, 0.36, 0.24))
        ctx.view(Vec(-16, 18, 20), Vec(0, 2, 0))
        ctx.start(Vec(0, 1, 12))
      end,
    },
  },
}
