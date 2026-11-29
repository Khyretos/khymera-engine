-- scene_10_city.lua: the building grammar and the city generator (task 156, gen "city", docs/WORLD_GENERATORS.md).
--
-- A town is made like a sentence from a grammar (Muller et al. 2006, Parish & Muller 2001): the
-- street grid splits into blocks, blocks into lots of their own widths, depths and heights, each lot
-- grows a mass, the mass splits into storeys, each storey's walls into modules (wall, window, door,
-- shop glass), and the inside into rooms that grow from the walls (Lopes 2010) joined by a tree of
-- doors (Merrell 2010), then furniture and WFC clutter. The crowd demo's town is this generator;
-- here it runs through gen.start("city", ...) on a worker, the same as ./khy gen city.
--
-- The generator gives the street pieces and furniture as placements (Synty models, placed here) and
-- the buildings' modules as kit markers (kit.wall, kit.window ...). city.kit(layout.command) dresses
-- those in the real Synty pieces in C++ (demos/worlds_demo/WorldsCity.cpp, with the crowd demo's
-- TownDresser: POLYGON Shops and Office walls, seamless bricks, glass taken out, pitched roofs to
-- size), the same as ./khy demo crowd. The modules also become invisible boxes the player walks
-- against (runs of the same role joined). Without city.kit (another game running this file), each
-- module is drawn as a box in its role's colour instead: the grammar's decisions, plainly.

local MODULE, STOREY = 2.5, 3.0 -- metres: the Synty town kit's module and storey (TownKit.h)

-- Each role: its colour, and the box it fills in the module's own frame (x along the wall from the
-- pivot, z across it, y up): {x0, y0, z0, x1, y1, z1}.
local WALL = { 0, 0, -0.1, MODULE, STOREY, 0.1 }
local ROLES = {
  ["kit.wall"] = { Vec(0.62, 0.40, 0.33), WALL },
  ["kit.window"] = { Vec(0.45, 0.62, 0.80), WALL },
  ["kit.wide window"] = { Vec(0.35, 0.55, 0.85), WALL },
  ["kit.door"] = { Vec(0.50, 0.33, 0.18), WALL },
  ["kit.shop window"] = { Vec(0.55, 0.80, 0.90), WALL },
  ["kit.shop door"] = { Vec(0.30, 0.65, 0.75), WALL },
  ["kit.pillar"] = { Vec(0.70, 0.66, 0.60), { -0.2, 0, -0.2, 0.2, STOREY, 0.2 } },
  ["kit.floor"] = { Vec(0.55, 0.45, 0.32), { 0, -0.05, 0, MODULE, 0.05, MODULE } },
  ["kit.inside wall"] = { Vec(0.88, 0.86, 0.80), { 0, 0, -0.05, MODULE, STOREY - 0.1, 0.05 } },
  ["kit.inside door"] = { Vec(0.75, 0.62, 0.45), { 0, 0, -0.05, MODULE, STOREY - 0.1, 0.05 } },
  ["kit.fence"] = { Vec(0.92, 0.92, 0.90), { 0, 0, -0.05, MODULE, 1.1, 0.05 } },
  ["kit.hedge"] = { Vec(0.20, 0.42, 0.18), { 0, 0, -0.3, MODULE, 1.3, 0.3 } },
  ["kit.stair"] = { Vec(0.60, 0.55, 0.50), { 0, 0, 0, 1.2, STOREY * 0.5, MODULE } },
}
local LEGEND = "brick wall, blue window, wood door, cyan shop glass, white inside walls, green hedges"

-- One module as an axis-aligned box {lo, hi, color}: the yaw is a multiple of 90 degrees.
local function moduleBox(m, role, cut)
  local c, b = role[1], role[2]
  local y1 = cut and math.min(b[5], cut) or b[5]
  if y1 <= b[2] then return nil end
  local r = math.rad(m.yaw or 0)
  local cs, sn = math.cos(r), math.sin(r)
  local function turn(x, z) return x * cs + z * sn, -x * sn + z * cs end
  local ax, az = turn(b[1], b[3])
  local bx, bz = turn(b[4], b[6])
  local lo = Vec(m.pos.x + math.min(ax, bx), m.pos.y + b[2], m.pos.z + math.min(az, bz))
  local hi = Vec(m.pos.x + math.max(ax, bx), m.pos.y + y1, m.pos.z + math.max(az, bz))
  return { lo = lo, hi = hi, color = c }
end

-- Joins boxes of the same colour that touch end to end along x, then along z (a wall's modules into
-- one run, a storey's floor squares into strips): a town is a few hundred bodies, not thousands, and
-- a script may own 2000.
local function near(a, b) return math.abs(a - b) < 0.02 end
local function mergeAlong(boxes, ax)
  local other = ax == "x" and "z" or "x"
  table.sort(boxes, function(a, b)
    if not near(a.lo.y, b.lo.y) then return a.lo.y < b.lo.y end
    if not near(a.lo[other], b.lo[other]) then return a.lo[other] < b.lo[other] end
    return a.lo[ax] < b.lo[ax]
  end)
  local out = {}
  for _, bx in ipairs(boxes) do
    local last = out[#out]
    if last and last.color == bx.color and near(last.lo.y, bx.lo.y) and near(last.hi.y, bx.hi.y) and near(last.lo[other], bx.lo[other])
       and near(last.hi[other], bx.hi[other]) and bx.lo[ax] <= last.hi[ax] + 0.02 then
      if bx.hi[ax] > last.hi[ax] then
        last.hi = ax == "x" and Vec(bx.hi.x, last.hi.y, last.hi.z) or Vec(last.hi.x, last.hi.y, bx.hi.z)
      end
    else
      out[#out + 1] = { lo = bx.lo, hi = bx.hi, color = bx.color }
    end
  end
  return out
end

-- The street pieces and furniture the generator placed (POLYGON_City and POLYGON_Town by name).
local function placements(ctx, layout, filter)
  local n = 0
  for _, p in ipairs(layout.placements or {}) do
    if not filter or filter(p) then
      n = n + 1
      ctx.later(function()
        local name = p.asset
        local pack = (p.pack ~= "" and p.pack) or nil
        if not pack and name:find("/") then pack, name = name:match("^(.-)/(.+)$") end
        local id = pack and ctx.load(pack, name) or ctx.first("POLYGON_City", name) or ctx.first("POLYGON_Town", name)
        if id then ctx.put(id, p.pos, p.yaw, p.scale) end
      end)
    end
  end
  return n
end

-- The buildings: the kit's pieces from city.kit (kit = its options), and each module's box to walk
-- against, invisible then; without city.kit, the boxes in their roles' colours.
local function modules(ctx, layout, keepIt, cut, kit)
  local dressed = 0
  if city and city.kit then
    local why
    dressed, why = city.kit(layout.command or "", kit)
    if dressed == 0 and why then khy.log("worlds: city.kit: " .. why) end
  end
  local boxes = {}
  for _, m in ipairs(layout.markers or {}) do
    local role = ROLES[m.kind]
    if role and keepIt(m) then boxes[#boxes + 1] = moduleBox(m, role, dressed == 0 and cut or nil) end
  end
  local n = #boxes
  boxes = mergeAlong(mergeAlong(boxes, "x"), "z")
  for _, bx in ipairs(boxes) do
    ctx.later(function()
      ctx.box { pos = (bx.lo + bx.hi) * 0.5, size = bx.hi - bx.lo, static = true, color = bx.color, visible = dressed == 0, material = ctx.M.Stone or 0 }
    end)
  end
  if dressed > 0 then
    ctx.stat("c", string.format("%d kit pieces placed by city.kit (POLYGON Shops, Office and Town pieces where installed), %d invisible boxes to walk against", dressed, #boxes))
    ctx.stat("d", nil)
  else
    ctx.stat("c", "colours: " .. LEGEND)
    ctx.stat("d", string.format("%d modules drawn as %d boxes (runs of the same role joined)", n, #boxes))
  end
  return n
end

local function summary(ctx, layout)
  local s = layout.stats or {}
  ctx.stat("a", string.format("city seed %d: %d buildings, %d rooms, %d kit modules, %d lamps; made in %.0f ms on a worker",
    layout.seed or 0, s.buildings or 0, s.rooms or 0, s["kit-pieces"] or 0, s.lamps or 0, layout.ms or 0))
  ctx.stat("b", "again: " .. (layout.command or ""))
end

local function town(ctx)
  ctx.sound("ambience.town_day", { loop = true, volume = 0.5, category = "ambience", fade = 2 })
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[10] = {
  name = "city", title = "Building grammar and city", file = "scene_10_city.lua", docs = "docs/WORLD_GENERATORS.md",
  algorithm = "Blocks into lots, lots into masses, storeys, wall modules and rooms (a shape grammar, Muller 2006)",
  demos = {
    {
      name = "floor plans",
      about = "Only the ground storey, no roofs: the rooms each house and shop grew from its walls, the doors that join them as a tree, the stairs, and the furniture the rules put in.",
      build = function(ctx)
        ctx.floor(220, 220, Vec(0.30, 0.36, 0.24))
        ctx.gen("city", { seed = ctx.seed, blocks = 3 }, function(layout)
          if not layout.ok then ctx.stat("a", "city: " .. tostring(layout.error)) return end
          summary(ctx, layout)
          modules(ctx, layout, function(m) return m.pos.y < 1 end, 1.0, { storeys = 1, roofs = false })
          placements(ctx, layout, function(p) return p.pos.y < 1 end)
          local s = layout.spawn or Vec(0, 0, 0)
          ctx.start(s + Vec(0, 1, 0))
          ctx.reframe()
        end)
        town(ctx)
        ctx.view(Vec(0.1, 95, 60), Vec(0, 0, 0))
      end,
    },
    {
      name = "facades",
      about = "Every storey in its kit pieces: the grammar keeps shop glass on the ground floor of the shop streets, windows in rhythms per style, doors where the plan's entry is, pillars on the corners.",
      build = function(ctx)
        ctx.floor(220, 220, Vec(0.30, 0.36, 0.24))
        ctx.gen("city", { seed = ctx.seed, blocks = 3, dress = false }, function(layout)
          if not layout.ok then ctx.stat("a", "city: " .. tostring(layout.error)) return end
          summary(ctx, layout)
          modules(ctx, layout, function(m) return m.kind ~= "kit.inside wall" and m.kind ~= "kit.inside door" and m.kind ~= "kit.stair" end, nil, { inside = false })
          placements(ctx, layout, function(p) return p.pos.y < 0.5 and (p.asset:find("Road") or p.asset:find("Sidewalk") or p.asset:find("Tree")) end)
          local s = layout.spawn or Vec(0, 0, 0)
          ctx.start(s + Vec(0, 1, 0))
          ctx.reframe()
        end)
        town(ctx)
        ctx.view(Vec(-70, 45, 75), Vec(0, 4, 0))
      end,
    },
    {
      name = "the town",
      about = "Four by four blocks with a suburb of houses and gardens along the south: roads, pavements, street lamps, trees, benches and bins from POLYGON_City, the buildings in the Synty kit. Walk it (interact).",
      build = function(ctx)
        ctx.floor(260, 260, Vec(0.30, 0.36, 0.24))
        ctx.gen("city", { seed = ctx.seed, blocks = 4 }, function(layout)
          if not layout.ok then ctx.stat("a", "city: " .. tostring(layout.error)) return end
          summary(ctx, layout)
          modules(ctx, layout, function(m) return m.kind ~= "kit.inside wall" and m.kind ~= "kit.inside door" end, nil, {})
          placements(ctx, layout)
          local s = layout.spawn or Vec(0, 0, 0)
          ctx.start(s + Vec(0, 1, 0))
          ctx.reframe()
        end)
        town(ctx)
        ctx.view(Vec(-90, 60, 100), Vec(0, 3, 0))
      end,
    },
  },
}
