-- town.lua: after the first job, "Continue to town" (job.lua's summary) builds a small town behind the
-- yard, through the gap in the back fence: three wooden huts (the first job's hut again, quick money)
-- and two brick houses on steel posts under a steel ring beam and a concrete roof (Kees 2026-11-26:
-- "houses which will have steel beams, so people can experiment with that"). Every piece pays at the
-- skip like the hut's. A house's steel stays whole: a hammer only rings off it.
--
-- What you can edit, and where: TOWN below (where each building stands, the house's size and materials).
-- Runs hook "TownBuilt" (the list of structure ids) once; shared.town holds them.
if not breakable or not breakable.structure then return end

local TOWN = {
  huts = { Vec(-10, 0, -22), Vec(0, 0, -22), Vec(10, 0, -22) },
  houses = { Vec(-8, 0, -33), Vec(8, 0, -33) },
  house = { width = 6.0, depth = 5.0, height = 2.8, wall = 0.24, post = 0.2, brick = 0.22, roof = 0.2,
            door = { width = 1.0, height = 2.1 }, window = { width = 1.2, height = 1.0, sill = 0.9 } },
}

-- A brick house's parts, from the middle of its floor (the same part table hut.lua makes).
local function houseParts()
  local h = TOWN.house
  local parts = {}
  local function part(pos, size, material, chunk, grain)
    parts[#parts + 1] = { pos = pos, size = size, material = material, chunk = chunk or 0, grain = grain or "y" }
  end
  local W, D, H, t, P = h.width, h.depth, h.height, h.wall, h.post
  local hx, hz = W / 2, D / 2
  -- Steel posts at the corners and in the middle of the long walls, full height, whole (chunk 0).
  for _, c in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 }, { 0, -1 }, { 0, 1 } }) do
    part(Vec(c[1] * (hx - P / 2), H / 2, c[2] * (hz - P / 2)), Vec(P, H, P), "steel", 0, "y")
  end
  -- Brick walls between the posts, cut round a hole {a0, a1, y0, y1} (along the wall).
  local function wall(alongX, fixed, a0, a1, hole)
    local function box(p0, p1, y0, y1)
      if p1 - p0 > 0.05 and y1 - y0 > 0.05 then
        local mid, len = (p0 + p1) / 2, p1 - p0
        if alongX then part(Vec(mid, (y0 + y1) / 2, fixed), Vec(len, y1 - y0, t), "brick", h.brick, "x")
        else part(Vec(fixed, (y0 + y1) / 2, mid), Vec(t, y1 - y0, len), "brick", h.brick, "z") end
      end
    end
    if not hole then return box(a0, a1, 0, H) end
    box(a0, hole[1], 0, H)
    box(hole[2], a1, 0, H)
    box(hole[1], hole[2], 0, hole[3])
    box(hole[1], hole[2], hole[4], H)
  end
  local dw, ww, sill = h.door.width, h.window.width, h.window.sill
  local win = { -ww / 2, ww / 2, sill, sill + h.window.height }
  -- Front (+z) and back: two halves each, either side of the middle post.
  wall(true, hz - t / 2, -hx + P, -P / 2, { -hx / 2 - dw / 2, -hx / 2 + dw / 2, 0, h.door.height }) -- front left: the door
  wall(true, hz - t / 2, P / 2, hx - P, { hx / 2 - ww / 2, hx / 2 + ww / 2, sill, sill + h.window.height })
  wall(true, -hz + t / 2, -hx + P, -P / 2)
  wall(true, -hz + t / 2, P / 2, hx - P, { hx / 2 - ww / 2, hx / 2 + ww / 2, sill, sill + h.window.height })
  wall(false, -hx + t / 2, -hz + P, hz - P, win)
  wall(false, hx - t / 2, -hz + P, hz - P, win)
  -- A steel ring beam on the walls, a steel girder across the middle, and a concrete roof on them.
  local rb = 0.18
  part(Vec(0, H + rb / 2, hz - rb / 2), Vec(W, rb, rb), "steel", 0, "x")
  part(Vec(0, H + rb / 2, -hz + rb / 2), Vec(W, rb, rb), "steel", 0, "x")
  part(Vec(-hx + rb / 2, H + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "steel", 0, "z")
  part(Vec(hx - rb / 2, H + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "steel", 0, "z")
  part(Vec(0, H + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "steel", 0, "z")
  part(Vec(0, H + rb + h.roof / 2, 0), Vec(W + 0.3, h.roof, D + 0.3), "concrete", 0.4, "x")
  return parts
end

local built = false
local function build()
  if built then return end
  built = true
  local ids = {}
  shared.structures = shared.structures or {}
  local function add(name, at, parts, cell)
    local id, why = breakable.structure { pos = at, parts = parts, exact = true, fracture = true, cell = cell }
    if not id then
      print(("town.lua: %s could not be built: %s"):format(name, tostring(why)))
      return
    end
    ids[#ids + 1] = id
    shared.structures[name] = { id = id, origin = at, parts = parts }
  end
  for i, at in ipairs(TOWN.huts) do
    if shared.hutParts then add("town_hut_" .. i, at, shared.hutParts, 0.05) end
  end
  local hp = houseParts()
  for i, at in ipairs(TOWN.houses) do add("town_house_" .. i, at, hp, 0.08) end
  shared.town = ids
  print(("town.lua: the town stands behind the yard: %d buildings"):format(#ids))
  hook.Run("TownBuilt", ids)
end
hook.Add("TownRequested", "town", build)
shared.buildTown = build -- tests, and KKE_OPTION_TOWN=1 (below)

-- KKE_OPTION_TOWN=1 starts with the town already there (to try it without doing the first job).
hook.Add("Init", "town.option", function()
  if kke.option("town") == "1" then build() end
end)
