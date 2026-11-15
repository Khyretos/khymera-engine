-- scene_08_kits.lua: dual-grid kit pieces (docs/PROCEDURAL_WORLDS.md section 2, phase P6 "KitPlacer").
--
-- The shape lives on the CORNERS of a grid (solid or empty); the pieces sit on the CELLS between
-- four corners. Each cell's four corners make one of 16 cases (marching squares), and each case
-- has its own piece: open ground, an outer corner, a straight edge, a diagonal, an inner corner, a
-- full top. So the pieces always join, whatever shape the corners make, and a few pieces cover
-- every coastline or cliff (Stalberg: Bad North, Townscaper; EPC 2018). In a world, the voxel field
-- answers "which corners are solid?", so the kit follows the land; WFC then picks among a case's
-- variants. Here the corners come from noise, from you, and from heights; the pieces are plain
-- boxes cut to the case, dressed with Synty rocks and plants.
--
-- Not yet in the engine (phase P6): kke::KitPlacer in C++ with Synty modules measured per case,
-- and WFC choosing variants. This scene is the reference for it.

local C = 2.0       -- metres a cell
local HIGH = 1.6    -- metres a level

-- A cell's case: bit 1 = corner (0,0), 2 = (1,0), 4 = (1,1), 8 = (0,1).
local function caseOf(s00, s10, s11, s01)
  return (s00 and 1 or 0) + (s10 and 2 or 0) + (s11 and 4 or 0) + (s01 and 8 or 0)
end
local NAMES = { [0] = "open", [1] = "outer corner", [2] = "outer corner", [4] = "outer corner", [8] = "outer corner",
                [3] = "edge", [6] = "edge", [12] = "edge", [9] = "edge", [5] = "diagonal", [10] = "diagonal",
                [7] = "inner corner", [11] = "inner corner", [13] = "inner corner", [14] = "inner corner", [15] = "top" }

-- The boxes of one cell's piece: rectangles in the cell's own 0..1 square, for its solid corners.
-- A quarter of the cell belongs to each corner. An outer corner (one solid) is cut to an L so it
-- reads round; an inner corner (three solid) fills a little of the empty quarter so the bend is soft.
local CORNER_AT = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } } -- bit 1, 2, 4, 8
local function pieceRects(case)
  local rects = {}
  local solid = {}
  local n = 0
  for k = 1, 4 do
    solid[k] = (case & (1 << (k - 1))) ~= 0
    if solid[k] then n = n + 1 end
  end
  if n == 4 then return { { 0, 0, 1, 1 } } end
  for k = 1, 4 do
    local cx, cz = CORNER_AT[k][1], CORNER_AT[k][2]
    -- The quarter next to corner k: from the corner to the middle.
    local x0, x1 = cx == 0 and 0 or 0.5, cx == 0 and 0.5 or 1
    local z0, z1 = cz == 0 and 0 or 0.5, cz == 0 and 0.5 or 1
    if solid[k] then
      local nx = solid[cx == 0 and (cz == 0 and 2 or 3) or (cz == 0 and 1 or 4)] -- the corner along x
      local nz = solid[cz == 0 and (cx == 0 and 4 or 3) or (cx == 0 and 1 or 2)] -- the corner along z
      if not nx and not nz then
        -- Alone: the quarter less its quarter nearest the cell's middle (an L, so it reads round).
        local nearZ = cz == 0 and { 0, 0.25 } or { 0.75, 1 }
        local farZ = cz == 0 and { 0.25, 0.5 } or { 0.5, 0.75 }
        local nearX = cx == 0 and { 0, 0.25 } or { 0.75, 1 }
        rects[#rects + 1] = { x0, nearZ[1], x1, nearZ[2] }
        rects[#rects + 1] = { nearX[1], farZ[1], nearX[2], farZ[2] }
      else
        rects[#rects + 1] = { x0, z0, x1, z1 }
      end
    elseif n == 3 then
      -- The empty quarter of an inner corner: a fillet at the cell's middle.
      local fx0, fx1 = cx == 0 and 0.3 or 0.5, cx == 0 and 0.5 or 0.7
      local fz0, fz1 = cz == 0 and 0.3 or 0.5, cz == 0 and 0.5 or 0.7
      rects[#rects + 1] = { fx0, fz0, fx1, fz1 }
    end
  end
  return rects
end

-- Builds the pieces for a grid of corner levels (0 = ground, 1, 2 ... stacked cliffs). Returns
-- how many of each case it placed.
local function dress(ctx, levels, W, H, colors, dressing)
  local counts = {}
  local maxLevel = 0
  for i = 1, #levels do maxLevel = math.max(maxLevel, levels[i]) end
  local function at(x, z) return levels[x + (z - 1) * (W + 1)] or 0 end
  for lv = 1, maxLevel do
    for z = 1, H do
      for x = 1, W do
        local case = caseOf(at(x, z) >= lv, at(x + 1, z) >= lv, at(x + 1, z + 1) >= lv, at(x, z + 1) >= lv)
        if case ~= 0 then
          counts[NAMES[case]] = (counts[NAMES[case]] or 0) + 1
          local ox, oz = (x - 1 - W * 0.5) * C, (z - 1 - H * 0.5) * C
          ctx.later(function()
            for _, r in ipairs(pieceRects(case)) do
              local sx, sz = (r[3] - r[1]) * C, (r[4] - r[2]) * C
              ctx.box { pos = Vec(ox + (r[1] + r[3]) * 0.5 * C, (lv - 0.5) * HIGH, oz + (r[2] + r[4]) * 0.5 * C), size = Vec(sx, HIGH, sz),
                        static = true, color = colors[math.min(lv, #colors)], material = ctx.M.Stone or 0 }
            end
            -- The kit's dressing: a plant on a top, a rock at the foot of an edge.
            local h = (x * 73856093 ~ z * 19349663 ~ lv * 83492791 ~ ctx.seed) % 100
            if case == 15 and dressing.plant and h < 12 then
              ctx.put(dressing.plant, Vec(ox + C * 0.5, lv * HIGH, oz + C * 0.5), h * 3.6, 0.6)
            elseif NAMES[case] == "edge" and dressing.rock and h < 18 then
              ctx.put(dressing.rock, Vec(ox + C * 0.5, (lv - 1) * HIGH, oz + C * 0.5), h * 3.6, 0.35)
            end
          end)
        end
      end
    end
  end
  local parts = {}
  for _, name in ipairs({ "outer corner", "edge", "diagonal", "inner corner", "top" }) do parts[#parts + 1] = string.format("%s %d", name, counts[name] or 0) end
  ctx.stat("a", "pieces: " .. table.concat(parts, ", "))
  return counts
end

-- Smooth value noise in 0..1 (hash of the corner, blended), the same for the same seed.
local function noise(seed, x, z, scale)
  local function h(ix, iz) return ((ix * 374761393 + iz * 668265263 + seed * 1442695041) ~ (ix * 1274126177)) % 1000 / 999 end
  local fx, fz = x / scale, z / scale
  local ix, iz = math.floor(fx), math.floor(fz)
  local tx, tz = fx - ix, fz - iz
  tx, tz = tx * tx * (3 - 2 * tx), tz * tz * (3 - 2 * tz)
  local a = h(ix, iz) + (h(ix + 1, iz) - h(ix, iz)) * tx
  local b = h(ix, iz + 1) + (h(ix + 1, iz + 1) - h(ix, iz + 1)) * tx
  return a + (b - a) * tz
end

local function dressing(ctx)
  return { plant = ctx.first("POLYGON_NatureBiomes_MeadowForest", "SM_Env_Bush_01") or ctx.first("POLYGON_Nature", "SM_Bush_01"),
           rock = ctx.first("POLYGON_Nature", "SM_Rock_Small_01", "SM_Rock_01") }
end

local CLIFF = { Vec(0.44, 0.52, 0.30), Vec(0.52, 0.50, 0.46), Vec(0.62, 0.60, 0.57), Vec(0.90, 0.91, 0.94) }

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[8] = {
  name = "kits", title = "Dual-grid kits", file = "scene_08_kits.lua", docs = "docs/PROCEDURAL_WORLDS.md",
  algorithm = "Shape on the corners, pieces on the cells: 16 corner cases, one piece each (marching squares)",
  demos = {
    {
      name = "noise corners",
      about = "Corners are solid where smooth noise is over a threshold. Each cell's four corners pick its piece, so the cliff always closes. Action: raise or lower the threshold.",
      build = function(ctx)
        local W, H = 22, 16
        local thr = ctx.memo.threshold or 0.5
        local levels = {}
        for z = 1, H + 1 do for x = 1, W + 1 do levels[#levels + 1] = noise(ctx.seed, x, z, 5) > thr and 1 or 0 end end
        dress(ctx, levels, W, H, CLIFF, dressing(ctx))
        ctx.stat("b", string.format("threshold %.2f: %d x %d corners, cells of %.0f m", thr, W + 1, H + 1, C))
        ctx.floor(90, 70, Vec(0.76, 0.70, 0.50))
        ctx.view(Vec(-8, 34, 34), Vec(0, 0, 2))
        ctx.start(Vec(0, 4, 22))
        ctx.sound("ambience.wind_soft", { loop = true, volume = 0.4, category = "ambience", fade = 2 })
        ctx.use("threshold", function()
          local t = thr + 0.1
          if t > 0.71 then t = 0.3 end
          ctx.memo.threshold = t
          ctx.rebuild()
        end)
      end,
    },
    {
      name = "paint corners",
      about = "Start from a plain square and flip corners yourself: the action flips the corner under the middle of the view (or at your feet when walking), and the cells round it pick their pieces again.",
      build = function(ctx)
        local W, H = 14, 10
        ctx.memo.levels = ctx.memo.levels or {}
        local levels = ctx.memo.levels
        if #levels == 0 then
          for z = 1, H + 1 do for x = 1, W + 1 do
            levels[#levels + 1] = (x >= 5 and x <= 11 and z >= 4 and z <= 8) and 1 or 0
          end end
        end
        dress(ctx, levels, W, H, CLIFF, dressing(ctx))
        ctx.floor(60, 50, Vec(0.76, 0.70, 0.50))
        ctx.view(Vec(0.1, 26, 18), Vec(0, 0, 1))
        ctx.start(Vec(0, 1, 12))
        local flips = 0
        ctx.use("flip a corner", function()
          -- Where the view's middle meets the ground (overview), else the player's feet.
          local from, dir = camera.position(), camera.forward()
          local p = player and player.position() or Vec(0, 0, 0)
          if dir.y < -0.05 then p = from + dir * (-from.y / dir.y) end
          if ctx.opt("tour") then -- the tour flips corners on the square's edge
            flips = flips + 1
            p = Vec(((flips % 5) - 2) * C, 0, ((flips % 3) - 1) * C * 2)
          end
          local x = math.floor(p.x / C + W * 0.5 + 0.5) + 1
          local z = math.floor(p.z / C + H * 0.5 + 0.5) + 1
          if x < 1 or z < 1 or x > W + 1 or z > H + 1 then return end
          local i = x + (z - 1) * (W + 1)
          levels[i] = levels[i] == 1 and 0 or 1
          ctx.rebuild()
        end)
      end,
    },
    {
      name = "terraces",
      about = "Corner HEIGHTS instead of solid or empty: each level is its own dual grid stacked on the one under it, so the same 16 pieces make terraced hills (the Townscaper idea in 3D).",
      build = function(ctx)
        local W, H = 18, 14
        local levels = {}
        for z = 1, H + 1 do for x = 1, W + 1 do
          local n = noise(ctx.seed + 9, x, z, 6) * 0.7 + noise(ctx.seed + 3, x, z, 3) * 0.3
          levels[#levels + 1] = math.max(0, math.floor((n - 0.25) * 6))
        end end
        dress(ctx, levels, W, H, CLIFF, dressing(ctx))
        ctx.floor(80, 70, Vec(0.76, 0.70, 0.50))
        ctx.view(Vec(-24, 30, 28), Vec(0, 2, 0))
        ctx.start(Vec(0, 6, 18))
        ctx.sound("ambience.wind_soft", { loop = true, volume = 0.4, category = "ambience", fade = 2 })
      end,
    },
  },
}
