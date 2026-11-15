-- scene_11_deform.lua: what may change during play (docs/PROCEDURAL_WORLDS.md section 3, phase P8).
--
-- A world is generated at the start and is then fixed; only the zones the recipe marks deformable
-- change, each in its own way:
--   voxel zones   dig and build (voxel.dig / build, only inside `deformable` boxes); a blast leaves a
--                 crater in the field
--   brittle       placed pieces that shatter: voronoi stone, glass shards, wood splinters
--                 (breakable.box, kke/Breakables.h, docs/BREAKABLES.md)
--   held up       parts joined into a structure that carries its own weight: knock out a support and
--                 what it held comes down (breakable.structure, stress per joint)
-- Bending metal as an FEMFX patch that wakes on a hit and sleeps again is phase P8 / femfx P2: it
-- needs the FEMFX build (KKE_ENABLE_FEMFX), which is off by default; the rigid pieces here are what
-- every build has.

local function materials(M)
  return {
    { name = "grass", color = Vec(0.33, 0.52, 0.2), sound = "impact.dirt", physics = M.Grass or M.Dirt or 0, steep = "dirt" },
    { name = "dirt", color = Vec(0.47, 0.35, 0.23), sound = "impact.dirt", physics = M.Dirt or 0 },
    { name = "stone", color = Vec(0.52, 0.51, 0.5), sharp = true, sound = "break.stone", physics = M.Stone or 0 },
  }
end

-- An iron ball thrown from the camera at a point (a plain heavy sphere: it breaks what it hits).
local function throw(ctx, at, speed)
  local from = camera.position()
  local dir = (at - from):normalized()
  ctx.sphere { pos = from + dir * 2, radius = 0.35, density = 7800, velocity = dir * (speed or 40), color = Vec(0.2, 0.2, 0.22), material = ctx.M.Metal or 0 }
  audio.event("gun.rifle", { pos = from, volume = 0.4, category = "effects" })
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[11] = {
  name = "deform", title = "Deformable zones", file = "scene_11_deform.lua", docs = "docs/BREAKABLES.md",
  algorithm = "Generate once, then fixed: only zones marked deformable change, each in its own way",
  demos = {
    {
      name = "dig zones",
      about = "One world, one zone marked deformable (between the posts). Fire digs where you look: inside the zone it digs, outside it says no and the ground stays as made. Action: a crater row across both.",
      build = function(ctx)
        ctx.floor(120, 120)
        local zone = { min = Vec(-6, -10, -12), max = Vec(6, 20, 12) }
        local w = ctx.voxel { name = "zoned ground", seed = ctx.seed, pos = Vec(-20, -6, -14), size = Vec(40, 16, 28), groundY = 8, hills = 2, hillScale = 14,
                              caves = 0.2, overhang = 0.3, edge = 3, sink = 4, materials = materials(ctx.M), deformable = { zone } }
        ctx.diggable(w)
        local posted = false
        ctx.think(function()
          if posted or not voxel.ready(w) then return end
          posted = true
          for _, x in ipairs({ -6, 6 }) do for _, z in ipairs({ -12, -6, 0, 6, 12 }) do
            local p = voxel.ray(w, Vec(x, 30, z), Vec(0, -1, 0), 60)
            ctx.box { pos = Vec(x, (p and p.y or 2) + 1.5, z), size = Vec(0.15, 3, 0.15), static = true, color = Vec(1, 0.75, 0.2) }
          end end
        end)
        ctx.view(Vec(-6, 22, 30), Vec(0, 2, 0))
        ctx.start(Vec(0, 12, 8))
        local x = -14
        ctx.use("crater row", function()
          for k = 0, 6 do
            local px = x + k * 4.5
            local p = voxel.ray(w, Vec(px, 30, 0), Vec(0, -1, 0), 60)
            if p then
              local ok = voxel.dig(w, p, 1.8)
              fx.play(ok and "dust" or "sparks", p, { scale = ok and 1.2 or 0.4 })
              -- Outside the zone the ground stays; the blast only leaves a scorch mark on it.
              if not ok then ctx.decal("scorch", p, { size = 2.2, life = 0 }) end
            end
          end
          audio.event("explosion", { volume = 0.5, category = "effects" })
          ctx.say("Inside the posts: craters. Outside: voxel.dig said 'not in a deformable zone' and changed nothing.")
        end)
      end,
    },
    {
      name = "brittle pieces",
      about = "Three walls of three materials, each with its own pattern: stone breaks in voronoi cells, glass in shards, wood in splinters. Action: throw an iron ball at each in turn.",
      build = function(ctx)
        ctx.floor(80, 60)
        local walls = {}
        local kinds = { { "stone", "voronoi" }, { "glass", "shards" }, { "wood", "splinters" } }
        for k, m in ipairs(kinds) do
          local pos = Vec((k - 2) * 6, 1.25, 0)
          walls[k] = pos
          ctx.breakable { pos = pos, size = Vec(4, 2.5, 0.3), material = m[1], pattern = m[2], seed = ctx.seed + k, arm = 0.5 }
        end
        ctx.stat("a", "breakable.box: stone voronoi, glass shards, wood splinters (rigid pieces on Jolt)")
        ctx.view(Vec(0, 4, 14), Vec(0, 1.3, 0))
        ctx.start(Vec(0, 0.5, 9))
        local turn = 0
        ctx.use("throw at a wall", function()
          turn = turn % #walls + 1
          throw(ctx, walls[turn] + Vec(0, 0.2, 0), 45)
        end)
        ctx.think(function()
          ctx.stat("b", string.format("breakables: %d, bodies in the world: %d", breakable.count(), physics.count()))
        end)
      end,
    },
    {
      name = "held up",
      about = "A small watchtower of wood and stone parts that carries its own weight (breakable.structure). Blast a leg (action; again for the next): the corner it held loses its way down, the joints round it give under the floor and the brazier, and the tower comes down.",
      build = function(ctx)
        ctx.floor(80, 60)
        local parts = {}
        local function part(pos, size, m, anchor, chunk) parts[#parts + 1] = { pos = pos, size = size, material = m, anchor = anchor, chunk = chunk } end
        for _, x in ipairs({ -1.6, 1.6 }) do for _, z in ipairs({ -1.6, 1.6 }) do
          part(Vec(x, 0.4, z), Vec(0.6, 0.8, 0.6), "stone", true)      -- footings, anchored to the ground
          part(Vec(x, 2.3, z), Vec(0.3, 3.0, 0.3), "wood", false, 0.3) -- legs, cut in 0.3 m pieces so a blast can take one out
        end end
        part(Vec(0, 3.95, 0), Vec(3.8, 0.3, 3.8), "wood")                  -- the floor
        part(Vec(0, 4.6, -1.75), Vec(3.8, 1.0, 0.2), "wood")               -- rails
        part(Vec(0, 4.6, 1.75), Vec(3.8, 1.0, 0.2), "wood")
        part(Vec(0, 5.6, 0), Vec(1.2, 0.8, 1.2), "stone")                  -- a heavy brazier block on top
        local tower = ctx.structure { pos = Vec(0, 0, 0), parts = parts, ground = true, arm = 0.2 }
        ctx.view(Vec(9, 6, 12), Vec(0, 2.5, 0))
        ctx.start(Vec(0, 0.5, 9))
        local blasted = 0
        ctx.think(function()
          if tower then
            local ok, n = pcall(breakable.pieces, tower)
            if ok and n then ctx.stat("a", string.format("the tower is %d pieces held by joints; %d legs blasted", n, blasted)) end
          end
        end)
        -- Each press blasts the next leg. One is enough on the cloud check (12 joints in the blast, then the
        -- floor and the heavy brazier tip the corner down); the others are there to finish it off.
        local legs = { Vec(1.6, 2.0, 1.6), Vec(1.6, 2.0, -1.6), Vec(-1.6, 2.0, 1.6), Vec(-1.6, 2.0, -1.6) }
        ctx.use("blast a leg", function()
          if blasted >= #legs then ctx.say("No legs left: reset builds it again") return end
          blasted = blasted + 1
          local at = legs[blasted]
          -- The impulse is for a whole leg of wood (docs/cookbook/recipes/collapse.lua uses 4e6 for a stone column).
          local n = breakable.blast(at, 1.0, 4e6, 6) or 0
          fx.play("explosion", at, { scale = 0.6 })
          audio.event("explosion", { pos = at, volume = 0.7, category = "effects" })
          ctx.say(string.format("leg %d: %d joints broken; what they held gives only if it has no other way down", blasted, n))
        end)
      end,
    },
  },
}
