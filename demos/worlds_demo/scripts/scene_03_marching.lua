-- scene_03_marching.lua: marching cubes and the other meshers (khy/Isosurface.h, docs/VOXELS.md).
--
-- A voxel field only says where the ground is; a mesher turns it into triangles. Marching cubes
-- (Lorensen & Cline 1987; tables after Bourke 1994, built at start-up, not copied) looks at the 8
-- corners of each cell, picks one of 256 cases and puts the triangle corners on the cell's edges
-- where the distance crosses zero: soft, round ground. The engine has three more meshers on the
-- same field: dual contouring (sharp, scene "dual"), surface nets (smooth, cheaper) and greedy
-- blocks. Neighbouring chunks meet bit for bit with every one of them.

local function materials(M)
  return {
    { name = "moss", color = Vec(0.36, 0.55, 0.26), sound = "impact.dirt", physics = M.Grass or M.Dirt or 0, steep = "clay" },
    { name = "clay", color = Vec(0.62, 0.42, 0.30), sound = "impact.dirt", physics = M.Dirt or 0 },
    { name = "stone", color = Vec(0.52, 0.51, 0.5), sound = "break.stone", physics = M.Stone or 0 },
  }
end

local function line(i)
  return string.format("%s: %s, %dk triangles, mesh %.0f ms (worker time)", i.name, i.mesher, math.floor((i.triangles or 0) / 1000), i.meshMs or 0)
end

local function watch(ctx, worlds)
  local t = 0
  ctx.think(function(dt)
    t = t - dt
    if t > 0 then return end
    t = 0.5
    for k, w in ipairs(worlds) do
      local i = voxel.info(w)
      ctx.stat(string.char(96 + k), i.state == "ready" and line(i) or (i.name .. ": " .. i.state))
    end
  end)
end

local function cave(ctx)
  ctx.sound("ambience.cave_drips", { loop = true, volume = 0.5, category = "ambience", fade = 2 })
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[3] = {
  name = "marching", title = "Marching cubes", file = "scene_03_marching.lua", docs = "docs/VOXELS.md",
  algorithm = "8 corners a cell, 256 cases, a vertex where the distance crosses zero on each edge (Lorensen & Cline 1987)",
  demos = {
    {
      name = "blobs",
      about = "No ground at all (hasGround = false): balls of clay built into empty air melt into each other where they touch, the classic metaball look. Action: another blob.",
      build = function(ctx)
        ctx.floor(80, 80)
        local w = ctx.voxel { name = "blobs", seed = ctx.seed, hasGround = false, pos = Vec(-12, 0, -12), size = Vec(24, 16, 24), edge = 0,
                              materials = materials(ctx.M), deformable = true }
        math.randomseed(ctx.seed)
        local function blob()
          local p = Vec((math.random() - 0.5) * 12, 3 + math.random() * 8, (math.random() - 0.5) * 12)
          voxel.build(w, p, 1.2 + math.random() * 2.2, math.random() < 0.6 and "clay" or "moss")
        end
        for _ = 1, 9 do blob() end -- made once the world stands (edits wait for it)
        voxel.build(w, Vec(0, 0.6, 0), 3, "stone", { shape = "cube" })
        ctx.diggable(w)
        watch(ctx, { w })
        ctx.view(Vec(-18, 14, 22), Vec(0, 6, 0))
        ctx.start(Vec(0, 0.5, 14))
        ctx.use("another blob", function() blob() audio.event("impact.dirt", { category = "effects" }) end)
      end,
    },
    {
      name = "caves",
      about = "Noise tunnels (caves = 1.2) carved under hills, opening to the sky where caveDepth allows. Torches light the way in. Action: more caves (voxel.regenerate on the workers).",
      build = function(ctx)
        ctx.floor(140, 140)
        local caves = 1.2
        local w = ctx.voxel { name = "caves", seed = ctx.seed, pos = Vec(-24, -10, -24), size = Vec(48, 24, 48), groundY = 14, hills = 3,
                              caves = caves, caveScale = 12, caveRadius = 2.0, caveDepth = 1.0, overhang = 0.6, edge = 4, sink = 6,
                              materials = materials(ctx.M), deformable = true }
        ctx.diggable(w)
        watch(ctx, { w })
        cave(ctx)
        -- Torches on the floor of the first open tunnels the probe finds, once it stands.
        local lit = false
        ctx.think(function()
          if lit or not voxel.ready(w) then return end
          lit = true
          local torch = ctx.load("POLYGON_Dungeon", "SM_Prop_Torch_Ornate_01")
          local n = 0
          for x = -18, 18, 6 do
            for z = -18, 18, 6 do
              -- A tunnel: ground, then air, then ground again over it.
              local roof = voxel.ray(w, Vec(x, 40, z), Vec(0, -1, 0), 80)
              if roof and n < 6 then
                local below = voxel.ray(w, roof - Vec(0, 1.0, 0), Vec(0, -1, 0), 20)
                local air = below and voxel.distance(w, below + Vec(0, 1.2, 0)) or -1
                if below and air > 0.6 then
                  n = n + 1
                  if torch then ctx.put(torch, below, 0, 1) end
                  ctx.light { pos = below + Vec(0, 1.4, 0), color = Vec(1.0, 0.6, 0.28), intensity = 6, range = 9, inverseSquare = true }
                  ctx.fx("torch", below + Vec(0, 1.3, 0))
                end
              end
            end
          end
          ctx.stat("z", n .. " torches in tunnels")
        end)
        ctx.view(Vec(-36, 22, 34), Vec(0, 0, 0))
        ctx.start(Vec(0, 20, 0))
        ctx.use("more caves", function()
          caves = math.min(2, caves + 0.3)
          voxel.regenerate(w, { caves = caves })
          ctx.say(string.format("caves = %.1f: the field is filled again on the workers, the old mesh stays until the new one is drawn", caves))
        end)
      end,
    },
    {
      name = "four meshers",
      about = "One field, four meshers: smooth (marching cubes), nets (surface nets), sharp (dual contouring), blocks (greedy). Same seed, same points: only the triangles differ. Action: turn them round.",
      build = function(ctx)
        ctx.floor(120, 80)
        local names = { "smooth", "nets", "sharp", "blocks" }
        local worlds = {}
        for k, m in ipairs(names) do
          local x = (k - 2.5) * 15
          worlds[k] = ctx.voxel { name = m, mesher = m, seed = ctx.seed, pos = Vec(x - 6.5, -2, -6.5), size = Vec(13, 12, 13), groundY = 6, hills = 2,
                                  hillScale = 6, caves = 0.5, caveScale = 6, caveRadius = 1.0, caveDepth = 1.0, overhang = 0.9, overhangScale = 4,
                                  edge = 2, sink = 3, materials = materials(ctx.M), deformable = true }
          ctx.diggable(worlds[k])
        end
        watch(ctx, worlds)
        ctx.view(Vec(0, 22, 34), Vec(0, 3, 0))
        ctx.start(Vec(0, 1, 12))
        local turn = 0
        ctx.use("turn meshers", function()
          turn = turn + 1
          for k, w in ipairs(worlds) do voxel.mesher(w, names[(k + turn - 1) % #names + 1]) end
        end)
      end,
    },
  },
}
