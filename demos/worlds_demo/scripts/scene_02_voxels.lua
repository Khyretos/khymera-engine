-- scene_02_voxels.lua: the voxel field (kke/VoxelField.h, voxel.* in Lua, docs/VOXELS.md).
--
-- A voxel world is a box of points (0.5 m apart by default), each holding a signed distance to the
-- surface and a material: 2 bytes a point, in chunks of 32 x 32 x 32 points, nothing stored for
-- chunks that are all air or all ground. It holds what a heightfield cannot: caves, overhangs, ground
-- you dig. It is made at the start on worker threads; after that only edits in its deformable zones
-- change it, and only the touched chunks are meshed again.

-- One material table for every world in this scene (the same ids, names and sounds).
local function materials(M)
  return {
    { name = "grass", color = Vec(0.33, 0.52, 0.2), sound = "impact.dirt", physics = M.Grass or M.Dirt or 0, steep = "dirt" },
    { name = "dirt", color = Vec(0.47, 0.35, 0.23), sound = "impact.dirt", physics = M.Dirt or 0 },
    { name = "stone", color = Vec(0.52, 0.51, 0.5), sharp = true, sound = "break.stone", physics = M.Stone or 0 },
  }
end

local function mb(b) return (b or 0) / 1048576 end

-- The panel line for a world: its state while it fills, then what it costs.
local function watch(ctx, key, w)
  local t = 0
  ctx.think(function(dt)
    t = t - dt
    if t > 0 then return end
    t = 0.5
    local i = voxel.info(w)
    if i.state ~= "ready" then
      local _, f = voxel.ready(w)
      ctx.stat(key, string.format("%s: %s %d%%", i.name, i.state, math.floor(f * 100)))
    else
      ctx.stat(key, string.format("%s: %s, %.2f m cells, %d chunks (%d with surface), %dk tris, field %.1f MB, fill %.0f ms, mesh %.0f ms%s",
        i.name, i.mesher, i.cell, i.chunks, i.surfaceChunks or 0, math.floor(i.triangles / 1000), mb(i.fieldBytes), i.fillMs, i.meshMs,
        i.edits > 0 and string.format(", last edit %.2f ms + re-mesh %.0f ms", i.editMs, i.remeshMs) or ""))
    end
  end)
end

-- The top of a world under (x, z).
local function top(w, x, z) return voxel.ray(w, Vec(x, 60, z), Vec(0, -1, 0), 120) end

local function ambience(ctx)
  ctx.sound("ambience.meadow_day", { loop = true, volume = 0.45, category = "ambience", fade = 2 })
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[2] = {
  name = "voxels", title = "Voxel field", file = "scene_02_voxels.lua", docs = "docs/VOXELS.md",
  algorithm = "A sparse field of signed distances + materials, 2 bytes a point, chunks of 32^3 points",
  demos = {
    {
      name = "dig and build",
      about = "Noise hills with tunnels and ledges, deformable everywhere. Fire digs where you look, aim + fire builds stone; only the chunks you touched mesh again. Action: a crater in the middle.",
      build = function(ctx)
        ctx.floor(140, 140)
        local w = ctx.voxel { name = "hills", seed = ctx.seed, pos = Vec(-24, -6, -24), size = Vec(48, 22, 48), groundY = 10, hills = 4, hillScale = 20,
                              caves = 0.6, caveScale = 12, caveRadius = 1.6, caveDepth = 2, overhang = 0.5, edge = 4, sink = 5,
                              materials = materials(ctx.M), deformable = true }
        ctx.diggable(w)
        watch(ctx, "a", w)
        ambience(ctx)
        ctx.view(Vec(-34, 30, 40), Vec(0, 2, 0))
        ctx.start(Vec(0, 18, 0))
        ctx.use("crater", function()
          local p = top(w, 0, 0)
          if p then
            voxel.dig(w, p, 4)
            audio.event("explosion", { pos = p, volume = 0.6, category = "effects" })
            fx.play("dust", p, { scale = 2 })
          end
        end)
      end,
    },
    {
      name = "blocks",
      about = "The same kind of field drawn as cubes: greedy meshing joins the faces of neighbouring blocks into big quads, so a flat 16 x 16 top is 2 triangles, not 512. Action: a tower.",
      build = function(ctx)
        ctx.floor(120, 120)
        local w = ctx.voxel { name = "block plot", seed = ctx.seed, mesher = "blocks", pos = Vec(-16, -4, -16), size = Vec(32, 18, 32), groundY = 8,
                              hills = 3, hillScale = 12, caves = 0.4, caveScale = 10, caveRadius = 1.2, caveDepth = 1.5, overhang = 0.3, edge = 3, sink = 4,
                              materials = materials(ctx.M), deformable = true }
        ctx.diggable(w)
        watch(ctx, "a", w)
        ambience(ctx)
        ctx.view(Vec(-26, 24, 30), Vec(0, 3, 0))
        ctx.start(Vec(0, 16, 0))
        local h = 0
        ctx.use("tower", function()
          local p = top(w, 4, 4)
          if not p then return end
          for k = 0, 5 do voxel.build(w, Vec(4, p.y + 0.5 + (h + k) * 1.0, 4), 0.5, "stone", { shape = "cube" }) end
          h = h + 6
          audio.event("impact.stone", { pos = p, volume = 0.6, category = "effects" })
        end)
      end,
    },
    {
      name = "chunks",
      about = "A 96 x 96 m world is 6 x 6 columns of chunks (16 m each at 0.5 m). The posts stand on chunk corners. Chunks with no surface cost nothing to draw; a dig on a border re-meshes both sides. Action: dig on a border.",
      build = function(ctx)
        ctx.floor(200, 200)
        local w = ctx.voxel { name = "chunked", seed = ctx.seed, pos = Vec(-48, -8, -48), size = Vec(96, 24, 96), groundY = 12, hills = 5, hillScale = 26,
                              caves = 0.5, overhang = 0.4, edge = 4, sink = 6, materials = materials(ctx.M), deformable = true }
        ctx.diggable(w)
        watch(ctx, "a", w)
        -- Posts on the chunk corners (a chunk is 32 cells of 0.5 m = 16 m), placed once the world stands.
        local posts = false
        ctx.think(function()
          if posts or not voxel.ready(w) then return end
          posts = true
          for x = -48, 48, 16 do
            for z = -48, 48, 16 do
              local p = top(w, x + 0.01, z + 0.01)
              local y = p and p.y or 0
              ctx.box { pos = Vec(x, y + 2, z), size = Vec(0.12, 4, 0.12), static = true, color = Vec(1.0, 0.75, 0.2) }
            end
          end
        end)
        ambience(ctx)
        ctx.view(Vec(-70, 60, 80), Vec(0, 4, 0))
        ctx.start(Vec(0, 22, 0))
        ctx.use("dig on a border", function()
          local p = top(w, 16, 0)
          if p then voxel.dig(w, p, 2.5) fx.play("dust", p, { scale = 1 }) audio.event("impact.dirt", { pos = p, category = "effects" }) end
        end)
      end,
    },
    {
      name = "0.5 m vs 0.25 m",
      about = "The same hill at 0.5 m (left) and 0.25 m (right): four times the triangles and about four times the time, 2.6 times the memory. Action: the same dig on both.",
      build = function(ctx)
        ctx.floor(120, 120)
        local spec = function(x, cell, name)
          return { name = name, seed = ctx.seed, cell = cell, pos = Vec(x - 8, -3, -8), size = Vec(16, 14, 16), groundY = 7, hills = 2, hillScale = 7,
                   edge = 2.5, sink = 4, caves = 0.5, caveScale = 7, caveRadius = 0.9, caveDepth = 1.2, overhang = 0.8, overhangScale = 4,
                   materials = materials(ctx.M), deformable = true }
        end
        local a = ctx.voxel(spec(-10, 0.5, "0.5 m"))
        local b = ctx.voxel(spec(10, 0.25, "0.25 m"))
        ctx.diggable(a)
        ctx.diggable(b)
        watch(ctx, "a", a)
        watch(ctx, "b", b)
        ambience(ctx)
        ctx.view(Vec(0, 16, 26), Vec(0, 3, 0))
        ctx.start(Vec(0, 2, 14))
        local k = 0
        ctx.use("dig both", function()
          local pa = top(a, -10 + (k % 4) - 1.5, 1)
          if pa then
            voxel.dig(a, pa, 1.2)
            voxel.dig(b, pa + Vec(20, 0, 0), 1.2)
            audio.event("impact.dirt", { pos = pa, category = "effects" })
          end
          k = k + 1
        end)
      end,
    },
  },
}
