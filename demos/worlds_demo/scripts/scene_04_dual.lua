-- scene_04_dual.lua: dual contouring (khy/Isosurface.h "sharp", docs/VOXELS.md).
--
-- Marching cubes puts its vertices on the cell edges, so a 90 degree corner comes out rounded.
-- Dual contouring (Ju et al. 2002) puts one vertex inside each cell instead, where the planes of
-- the surface crossing that cell meet best (a small least-squares solve, the QEF), pulled a little
-- towards the cell's middle (the bias, after Schaefer & Warren) so a flat area never overshoots.
-- That keeps the edges and corners of cut stone, walls and blocks. Use it where the material asks
-- for sharp edges; keep marching cubes for soft ground.

local function materials(M)
  return {
    { name = "grass", color = Vec(0.33, 0.52, 0.2), sound = "impact.dirt", physics = M.Grass or M.Dirt or 0, steep = "dirt" },
    { name = "dirt", color = Vec(0.47, 0.35, 0.23), sound = "impact.dirt", physics = M.Dirt or 0 },
    { name = "stone", color = Vec(0.55, 0.54, 0.52), sharp = true, sound = "break.stone", physics = M.Stone or 0 },
    { name = "brick", color = Vec(0.62, 0.48, 0.40), sharp = true, sound = "break.stone", physics = M.Stone or 0 },
  }
end

-- A small ruin as solid and carved boxes, centred on c, its floor at y.
local function ruin(c, y)
  local function box(x0, y0, z0, x1, y1, z1, m, carve)
    return { min = Vec(c.x + x0, y + y0, c.z + z0), max = Vec(c.x + x1, y + y1, c.z + z1), material = m, carve = carve }
  end
  return {
    box(-5, 0, -5, 5, 0.8, 5, "stone"),
    box(-5, 0.8, -5, 5, 4.2, -4.2, "brick"),
    box(-5, 0.8, -4.2, -4.2, 3.6, 5, "brick"),
    box(4.2, 0.8, -4.2, 5, 2.4, 2.5, "brick"),
    box(-1.2, 0.8, -5.2, 1.2, 3.0, -4.0, nil, true),  -- doorway
    box(-5.2, 1.8, -2, -4.0, 2.8, -0.4, nil, true),   -- window
    box(-2.8, 0.8, 2.2, -2.0, 4.6, 3.0, "stone"),     -- pillars
    box(2.0, 0.8, 2.2, 2.8, 3.2, 3.0, "stone"),
    box(-2.8, 4.6, 2.2, 0.6, 5.2, 3.0, "stone"),      -- a lintel, half fallen
    box(0.5, 0.8, -0.8, 1.9, 1.5, 0.6, "stone"),      -- a fallen block
  }
end

local function stats(ctx, worlds)
  local t = 0
  ctx.think(function(dt)
    t = t - dt
    if t > 0 then return end
    t = 0.5
    for k, w in ipairs(worlds) do
      local i = voxel.info(w)
      ctx.stat(string.char(96 + k), string.format("%s: %s, %dk triangles%s", i.name, i.mesher, math.floor((i.triangles or 0) / 1000), i.state ~= "ready" and (" (" .. i.state .. ")") or ""))
    end
  end)
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[4] = {
  name = "dual", title = "Dual contouring", file = "scene_04_dual.lua", docs = "docs/VOXELS.md",
  algorithm = "One vertex a cell at the best meeting point of the surface's planes (QEF), Ju et al. 2002",
  demos = {
    {
      name = "sharp vs smooth",
      about = "The same ruin twice: dual contouring (left) keeps the corners of the walls and the doorway; marching cubes (right) rounds them off. Fire digs: both are deformable here.",
      build = function(ctx)
        ctx.floor(90, 60, Vec(0.34, 0.38, 0.26))
        local worlds = {}
        for k, m in ipairs({ "sharp", "smooth" }) do
          local c = Vec((k - 1.5) * 14, 0, 0)
          worlds[k] = ctx.voxel { name = m == "sharp" and "dual contouring" or "marching cubes", mesher = m, seed = 4, hasGround = false, edge = 0,
                                  pos = Vec(c.x - 6, -0.5, c.z - 6), size = Vec(12, 7, 12), blocks = ruin(c, 0), materials = materials(ctx.M), deformable = true }
          ctx.diggable(worlds[k])
        end
        stats(ctx, worlds)
        ctx.sound("ambience.wind_soft", { loop = true, volume = 0.4, category = "ambience", fade = 2 })
        ctx.view(Vec(4, 12, 20), Vec(0, 2, 0))
        ctx.start(Vec(0, 0.5, 10))
      end,
    },
    {
      name = "the bias",
      about = "bias pulls each vertex towards its cell's middle: 0 (left) trusts the planes alone and can spike where they almost agree; 0.05 (the default, middle); 0.6 (right) is nearly surface nets, soft again.",
      build = function(ctx)
        ctx.floor(110, 60, Vec(0.34, 0.38, 0.26))
        local worlds = {}
        for k, bias in ipairs({ 0, 0.05, 0.6 }) do
          local c = Vec((k - 2) * 15, 0, 0)
          local blocks = ruin(c, 0)
          -- A slanted cut so the planes meet at odd angles too.
          blocks[#blocks + 1] = { min = Vec(c.x + 2.5, 2.6, c.z - 4.6), max = Vec(c.x + 4.4, 4.4, c.z - 2.6), material = "stone" }
          worlds[k] = ctx.voxel { name = string.format("bias %.2f", bias), mesher = "sharp", bias = bias, seed = 4, hasGround = false, edge = 0,
                                  pos = Vec(c.x - 6, -0.5, c.z - 6), size = Vec(12, 7, 12), blocks = blocks, materials = materials(ctx.M) }
        end
        stats(ctx, worlds)
        ctx.view(Vec(0, 14, 24), Vec(0, 2, 0))
        ctx.start(Vec(0, 0.5, 11))
      end,
    },
    {
      name = "stone on soft ground",
      about = "Two worlds, one owner per spot: soft hills meshed by marching cubes, and a ruin standing in them meshed sharp, its floor sunk a little into the ground so there is no gap to see through. Dig the hills; the ruin is not deformable.",
      build = function(ctx)
        ctx.floor(120, 120)
        local hills = ctx.voxel { name = "hills (smooth)", seed = ctx.seed, pos = Vec(-20, -6, -20), size = Vec(40, 16, 40), groundY = 7, hills = 2.5,
                                  hillScale = 16, caves = 0.3, overhang = 0.4, edge = 4, sink = 5, materials = materials(ctx.M), deformable = true }
        ctx.diggable(hills)
        local built = false
        local stone
        ctx.think(function()
          if built or not voxel.ready(hills) then return end
          built = true
          -- The ruin's floor: the lowest ground under it, less 0.4 m.
          local lo = 1e9
          for x = -5, 5, 2.5 do for z = -5, 5, 2.5 do
            local p = voxel.ray(hills, Vec(x, 30, z), Vec(0, -1, 0), 60)
            if p then lo = math.min(lo, p.y) end
          end end
          local y = (lo < 1e8 and lo or 1) - 0.4
          stone = ctx.voxel { name = "ruin (sharp)", mesher = "sharp", seed = 4, hasGround = false, edge = 0, pos = Vec(-6, y - 0.5, -6), size = Vec(12, 7, 12),
                              blocks = ruin(Vec(0, 0, 0), y), materials = materials(ctx.M) }
          ctx.diggable(stone)
          stats(ctx, { hills, stone })
        end)
        stats(ctx, { hills })
        ctx.sound("ambience.meadow_day", { loop = true, volume = 0.45, category = "ambience", fade = 2 })
        ctx.view(Vec(-20, 18, 26), Vec(0, 3, 0))
        ctx.start(Vec(0, 14, 12))
      end,
    },
  },
}
