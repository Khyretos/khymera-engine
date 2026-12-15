-- building_shed.lua: the garden shed built from separate Synty pieces placed one by one (Kees 2026-11-30: "every plank,
-- post, corrugated sheet, hinge and lock is its own piece with its own material, so what you see is exactly what breaks
-- and bends, with no swap to boxes on the first hit").
--
-- Each part of the breakable structure wears its own model (breakable.structure part.model): posts, plates and the
-- ridge are POLYGON_Construction SM_Prop_Beam_01, the wall boards and the door's planks SM_Prop_Plank_01, the roof
-- SM_Prop_Iron_Sheet_01/02, the padlock POLYGON_BattleRoyale SM_Prop_Padlock_01. The hinges and the handle exist only
-- inside the combined POLYGON_Town SM_Bld_GardenShed_01, so they are cut out of it (part.cut): the part keeps the
-- shed's triangles inside its box. Its door, walls and boards follow that shed (walls 2 m, door 0.92 x 1.95 m); it is bigger (B.shed, G635).
--
-- How it holds together: posts stand on the slab (anchored), plates and the ridge beam lie on the posts, the boards are
-- nailed to the posts they cross (bonded where they touch, nails in shared.hut.nails), the roof sheets are screwed to
-- the side plates and the ridge (joins), the hinges hold the door to its post and the padlock locks it to the other.
--
-- shared.modularShedParts() -> parts, nails (a piece whose pack isn't installed is a plain box of its size).
-- Since 15 Dec the default shed is the Synty shed stretched (hut.lua); this one is KHY_OPTION_SHED=modular. KHY_OPTION_SHED=cut: the small Synty shed.

local B = shared.balance
B.shed = B.shed or {
  -- G635 (Kees 2026-12-13: "the shed can just be bigger ... same planks, the same style, but just wider, more surface
  -- area"): 4.6 x 3.4 m, 15.6 m2 of floor (was 3.40 x 2.46 after G345, the Synty shed's own 2.30 x 2.46).
  width = 4.60,       -- m, x: outside of the corner posts
  depth = 3.40,       -- m, z
  slabOut = 0.5,      -- m the concrete slab reaches out round it (hut.lua; K5, Kees 2026-12-03)
  wall = 1.95,        -- m, the side walls' top (the plates' top): 8 board rows, the door's top (G635: 2.00 left a 5 cm
                      -- top row with nothing behind its nails, which fell off by itself)
  ridge = 2.95,       -- m, the ridge beam's top (the 3.4 m shed's pitch kept on the wider span)
  post = 0.17,        -- m, a post's and a plate's square
  -- m, the steel shoe under each post on the slab (held by the world; the post is bonded to it, G431). Over 0.05 m: a
  -- breakable.structure on the ground holds every piece within 0.05 m of its foot (ScriptBreakables anchorBottom), so
  -- on a 3 cm shoe the post was still held by the ground itself (3 of 17 stayed up, BUILD 3edd1a10e)
  shoe = 0.08,
  postEvery = 1.6,    -- m: a wall longer than this between posts gets posts in between (the boards nailed to each)
  board = { height = 0.24375, thick = 0.05, gap = 0.004 }, -- the boards: 8 rows up to the door's top
  door = { left = -0.447, right = 0.475, top = 1.95, planks = 3 },
  roof = { overhang = 0.18, sheet = 0.85, thick = 0.08 },
  chunk = 0.3,        -- m, the size a board breaks into
  nailsPerEnd = 1,
  screwsPerSheet = 2,
  models = {
    beam = "POLYGON_Construction/SM_Prop_Beam_01",
    plank = "POLYGON_Construction/SM_Prop_Plank_01",
    sheets = { "POLYGON_Construction/SM_Prop_Iron_Sheet_01", "POLYGON_Construction/SM_Prop_Iron_Sheet_02" },
    padlock = "POLYGON_BattleRoyale/SM_Prop_Padlock_01",
    shed = "POLYGON_Town/SM_Bld_GardenShed_01", -- hinges and handle are cut out of it
  },
}
local S = B.shed

local function cross(a, b) return Vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) end
local function norm(v) local l = math.sqrt(v.x * v.x + v.y * v.y + v.z * v.z); return l > 1e-9 and v * (1 / l) or v end

function shared.modularShedParts()
  local M, missing = {}, {}
  for k, name in pairs({ beam = S.models.beam, plank = S.models.plank, padlock = S.models.padlock, shed = S.models.shed,
                         sheet1 = S.models.sheets[1], sheet2 = S.models.sheets[2] }) do
    -- K5 (Kees 2026-12-03, "the shed's planks are hollow inside: texture both sides"): a board breaks into chunks cut
    -- out of its model, open where the cut went; drawn from both sides, the inside shows the wood, not the sky.
    M[k] = models.load(name, k == "plank" and { twoSided = true } or nil)
    if not M[k] then missing[#missing + 1] = name end
  end
  -- G635: a piece whose pack isn't on this machine (the cloud test machines have no Construction pack) is a plain box of
  -- the same size, so the shed, its nails and its tests are the same everywhere; only how it looks differs.
  if #missing > 0 then
    table.sort(missing)
    print("building_shed.lua: WARNING: stand-in boxes for " .. table.concat(missing, ", ") .. " (is its Synty pack installed?)")
  end
  local parts, nails = {}, {}
  local function add(p) parts[#parts + 1] = p; return #parts end
  local function nail(pos, plank, out, kind) nails[#nails + 1] = { pos = pos, plank = plank, out = out, kind = kind or "nail" } end
  local hw, hd, P, T = S.width / 2, S.depth / 2, S.post, S.board.thick
  local X, Y, Z = Vec(1, 0, 0), Vec(0, 1, 0), Vec(0, 0, 1)

  -- A beam standing up from lo to hi (y), square P, centred at x, z.
  local function post(x, z, lo, hi, sx, sz)
    return add({ pos = Vec(x, (lo + hi) / 2, z), size = Vec(sx or P, sz or P, hi - lo), right = X, up = Z,
                 material = "wood", chunk = 0, grain = "z", model = M.beam, anchor = lo < 0.01 })
  end
  -- A beam lying along `dir` (X or Z), its middle at c, length len.
  local function beam(c, dir, len, sy)
    if dir == Z then return add({ pos = c, size = Vec(P, sy or P, len), material = "wood", chunk = 0, grain = "z", model = M.beam }) end
    return add({ pos = c, size = Vec(P, sy or P, len), right = Z * -1, up = Y, material = "wood", chunk = 0, grain = "x", model = M.beam })
  end
  -- A board: its length along `run` (X or Z) from a to b, its face out along `out`, rows bottom y0 .. y1.
  local function board(run, a, b, y0, y1, plane, out)
    local len, mid = b - a, (a + b) / 2
    local c = run == X and Vec(mid, (y0 + y1) / 2, plane) or Vec(plane, (y0 + y1) / 2, mid)
    -- the plank's own x (its length) along run, its y (thickness) out of the wall, its z (width) up
    return add({ pos = c, size = Vec(len, T, y1 - y0), right = run, up = out, material = "cladding", chunk = S.chunk,
                 grain = "x", model = M.plank })
  end

  -- Posts: four corners, two beside the door, the gable posts under the ridge.
  local cx, cz = hw - P / 2, hd - P / 2
  local corners = {}
  for _, sx in ipairs({ -1, 1 }) do
    for _, sz in ipairs({ -1, 1 }) do corners[#corners + 1] = { id = post(sx * cx, sz * cz, 0, S.wall - P), x = sx * cx, z = sz * cz } end
  end
  local dL, dR = S.door.left, S.door.right
  local doorPostL = post(dL - P / 2 + 0.04, cz, 0, S.wall - P)
  local doorPostR = post(dR + P / 2 - 0.04, cz, 0, S.wall - P)
  -- Posts in between (G635): from a to b along a wall, evenly, so no span is longer than S.postEvery. Returns where.
  local every = S.postEvery or 1e9
  local function between(a, b, place)
    local n = math.max(0, math.ceil((b - a) / every - 1e-6) - 1)
    local at = {}
    for k = 1, n do
      local t = a + (b - a) * k / (n + 1)
      place(t); at[#at + 1] = t
    end
    return at
  end
  local midBack = between(-cx, cx, function(x) post(x, -cz, 0, S.wall - P) end)
  local midSide = between(-cz, cz, function(z) post(-cx, z, 0, S.wall - P); post(cx, z, 0, S.wall - P) end)
  local midFrontL = between(-cx, dL - P / 2 + 0.04, function(x) post(x, cz, 0, S.wall - P) end)
  local midFrontR = between(dR + P / 2 - 0.04, cx, function(x) post(x, cz, 0, S.wall - P) end)
  local function list(...) local t = {} for _, l in ipairs({ ... }) do for _, v in ipairs(l) do t[#t + 1] = v end end return t end
  -- Plates on top of the posts all round (the sides run past the ends, the front and back sit between them).
  local plateSide = {}
  for _, sx in ipairs({ -1, 1 }) do plateSide[sx] = beam(Vec(sx * cx, S.wall - P / 2, 0), Z, S.depth) end
  local plateFront = beam(Vec(0, S.wall - P / 2, cz), X, S.width - 2 * P)
  local plateBack = beam(Vec(0, S.wall - P / 2, -cz), X, S.width - 2 * P)
  -- The ridge beam on two gable posts (front and back), out over the gables like the roof.
  local ridgeLen = S.depth + 2 * S.roof.overhang
  local ridge = beam(Vec(0, S.ridge - P / 2, 0), Z, ridgeLen)
  local gablePost = {}
  for _, sz in ipairs({ -1, 1 }) do gablePost[sz] = post(0, sz * cz, S.wall, S.ridge - P) end

  -- Walls: boards outside the posts, nailed to every post they cross. The front has the door's gap.
  local bh, gap = S.board.height, S.board.gap
  local rows = math.ceil(S.wall / bh - 1e-6)
  local function nailTo(id, run, plane, out, y0, y1, postsAt)
    for _, at in ipairs(postsAt) do
      for k = 1, S.nailsPerEnd do
        local y = y0 + (y1 - y0) * k / (S.nailsPerEnd + 1)
        nail(run == X and Vec(at, y, plane + out.z * T / 2) or Vec(plane + out.x * T / 2, y, at), id, out)
      end
    end
  end
  local edge = hw + T -- the front and back boards run over the side boards' ends
  for r = 0, rows - 1 do
    local y0, y1 = r * bh + gap / 2, math.min(S.wall, (r + 1) * bh) - gap / 2
    for _, sz in ipairs({ -1, 1 }) do
      local plane, out = sz * (hd + T / 2), Z * sz
      if sz == 1 and y1 <= S.door.top then
        nailTo(board(X, -edge, dL - 0.002, y0, y1, plane, out), X, plane, out, y0, y1, list({ -cx, dL - P / 2 + 0.04 }, midFrontL))
        nailTo(board(X, dR + 0.002, edge, y0, y1, plane, out), X, plane, out, y0, y1, list({ dR + P / 2 - 0.04, cx }, midFrontR))
      elseif sz == 1 then
        nailTo(board(X, -edge, edge, y0, y1, plane, out), X, plane, out, y0, y1,
          list({ -cx, cx, dL - P / 2 + 0.04, dR + P / 2 - 0.04 }, midFrontL, midFrontR))
      else
        nailTo(board(X, -edge, edge, y0, y1, plane, out), X, plane, out, y0, y1, list({ -cx, cx }, midBack))
      end
    end
    for _, sx in ipairs({ -1, 1 }) do
      local plane, out = sx * (hw + T / 2), X * sx
      nailTo(board(Z, -hd, hd, y0, y1, plane, out), Z, plane, out, y0, y1, list({ -cz, cz }, midSide))
    end
  end
  -- Gables: rows above the walls, each as wide as the roof line allows at its top, nailed to the gable post.
  local pitch = (S.ridge - S.wall) / (hw - P / 2)
  -- Kees 15 Dec ("the front ... missing planks"): on the 4.6 m shed a gable's low rows run 2 m out each side of the one
  -- gable post they were nailed to, and the outer ends gave under their own weight. Studs half way out (S.gableStuds,
  -- 0: none, the before) hold them: each row is nailed to every stud it crosses.
  local studs = {}
  for k = 1, (S.gableStuds == nil and 1 or S.gableStuds) do
    local sx = (hw - P / 2) * k / ((S.gableStuds or 1) + 1)
    local top = S.ridge - pitch * sx - 0.06
    if top - S.wall > 0.15 then
      for _, sgn in ipairs({ -1, 1 }) do
        for _, sz in ipairs({ -1, 1 }) do post(sgn * sx, sz * cz, S.wall, top) end
        studs[#studs + 1] = sgn * sx
      end
    end
  end
  local y = S.wall
  while true do
    local y0, y1 = y + gap / 2, y + bh - gap / 2
    local half = (S.ridge - y1) / pitch - 0.01 -- under the roof sheets' underside
    if half < 0.12 then break end
    for _, sz in ipairs({ -1, 1 }) do
      local plane, out = sz * (hd + T / 2), Z * sz
      local at = { 0 }
      for _, x in ipairs(studs) do if math.abs(x) < half - 0.05 then at[#at + 1] = x end end
      nailTo(board(X, -half, half, y0, y1, plane, out), X, plane, out, y0, y1, at)
    end
    y = y + bh
  end

  -- The door: upright planks side by side in front of the gap (bonded to each other where they touch), hung on three
  -- hinges cut out of the Synty shed, its handle cut out too, and a padlock to the left post.
  local dz = hd + T + 0.002 -- the door's back, 2 mm off the posts (not bonded to them: only the hinges hold it)
  local n, w = S.door.planks, (dR - dL) / S.door.planks
  local doorPlanks = {}
  for k = 0, n - 1 do
    local x = dL + (k + 0.5) * w
    doorPlanks[#doorPlanks + 1] = add({ pos = Vec(x, 0.06 + (S.door.top - 0.08) / 2, dz + T / 2), size = Vec(S.door.top - 0.08, T, w),
      right = Y, up = Z, material = "cladding", chunk = S.chunk, grain = "x", model = M.plank })
  end
  -- The Synty shed's door face is at z 1.186 in its own space and its bounds' middle at y 1.39: moved so that its door
  -- face lies on ours, its hinges and handle land on our door.
  local face = dz + T
  local shedAt = Vec(0, 1.39, face - 1.186)
  shared.shedSyntyAt = shedAt -- (tests: where the whole Synty shed would stand, to compare the two)
  local function cutOut(lo, hi, material, joins)
    if not M.shed then return nil end -- (the hinges and the handle exist only inside the Synty shed)
    local size = Vec(math.max(hi.x - lo.x, 0.05), math.max(hi.y - lo.y, 0.05), math.max(hi.z - lo.z, 0.05))
    local c = Vec((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, face + size.z / 2)
    return add({ pos = c, size = size, material = material, chunk = 0, model = M.shed, cut = { pos = shedAt, right = X, up = Y },
                 joins = joins, joinArea = 0.002 })
  end
  for _, hy in ipairs({ 0.330, 1.057, 1.763 }) do -- the shed's three hinge straps (islands 24-26), joined to the door post
    cutOut(Vec(0.181, hy - 0.085, 0), Vec(dR + 0.002, hy + 0.085, 0), "steel", { doorPostR })
  end
  cutOut(Vec(-0.436, 1.0, 0), Vec(-0.136, 1.082, 0), "steel") -- the handle (island 23)
  -- the padlock on the door's left edge, locked to the left post
  local lockSize = Vec(0.07, 0.186, 0.122)
  add({ pos = Vec(dL + 0.04, 1.25, face + lockSize.z / 2), size = lockSize, material = "steel", chunk = 0, model = M.padlock,
        joins = { doorPostL }, joinArea = 0.002 })

  -- The roof: corrugated sheets on each slope, screwed to the side plate and the ridge.
  local run = hw + S.roof.overhang -- from the ridge's middle out past the wall
  local drop = (S.ridge - S.wall) * run / (hw - P / 2)
  local slope = math.sqrt(run * run + drop * drop)
  local length = S.depth + 2 * S.roof.overhang
  local count = math.max(1, math.floor(length / S.roof.sheet + 0.5))
  local sw = length / count
  for _, side in ipairs({ -1, 1 }) do
    local down = norm(Vec(side * run, -drop, 0))
    local normal = norm(cross(Z, down)); if normal.y < 0 then normal = normal * -1 end
    local top = Vec(0, S.ridge, 0)
    for k = 0, count - 1 do
      local z = -length / 2 + (k + 0.5) * sw
      local at = top + down * (slope / 2 + 0.02) + normal * (S.roof.thick / 2) + Vec(0, 0, z) -- (2 cm off the other slope's)
      -- the sheet's own x (its width, the corrugations) along the ridge, y up off the roof, z down the slope
      local id = add({ pos = at, size = Vec(sw - gap, S.roof.thick, slope - 0.04), right = Z, up = normal, material = "sheet_steel",
        chunk = 0, grain = "z", model = (k % 2 == 0) and M.sheet1 or M.sheet2, joins = { plateSide[side], ridge }, joinArea = 0.01 })
      local t = (hw - P / 2) / run
      for j = 1, S.screwsPerSheet do
        local zz = z + (j - (S.screwsPerSheet + 1) / 2) * (sw / S.screwsPerSheet)
        nail(top + down * (slope * t) + Vec(0, 0, zz) + normal * S.roof.thick, id, normal, "screw")
        nail(top + down * 0.05 + Vec(0, 0, zz) + normal * S.roof.thick, id, normal, "screw")
      end
    end
  end
  -- G431 (BUILD 97edafbf0 house_medals: 4 of 17 posts never came down; hits at their feet and middles broke 0 bonds and
  -- they stayed held): a post standing on the ground was held by the world itself (anchor), and a hit does not free
  -- an anchored piece, so a post with nothing left round it stood for good and the job never closed. Each such post
  -- now stands on a steel post shoe (S.shoe m tall, its own part, held by the world); the post is bonded to the shoe
  -- like any part to another, so the sledge at its foot breaks it off and it falls. (Same turn as the post: square
  -- boxes bond the fast way.)
  local shoe = S.shoe or 0.03
  for i = 1, #parts do
    local q = parts[i]
    if q.anchor and q.material == "wood" and q.size.z > 1.0 then
      local foot = q.pos.y - q.size.z / 2
      q.anchor = false
      q.pos = Vec(q.pos.x, q.pos.y + shoe / 2, q.pos.z)
      q.size = Vec(q.size.x, q.size.y, q.size.z - shoe)
      parts[#parts + 1] = { pos = Vec(q.pos.x, foot + shoe / 2, q.pos.z), size = Vec(q.size.x, q.size.y, shoe), right = q.right,
                            up = q.up, material = "steel", chunk = 0, anchor = true }
    end
  end
  return parts, nails
end
