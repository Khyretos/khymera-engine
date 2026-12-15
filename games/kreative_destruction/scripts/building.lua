-- building.lua: a model's building rebuilt piece by piece as one breakable structure (Kees 2026-11-29: "the hut already
-- existed in the Synty assets ... just add the nails and rebuild it piece by piece and add the properties of the
-- materials and the nails").
--
-- models.islands gives the model's pieces: in the Synty garden shed (POLYGON_Town SM_Bld_GardenShed_01) each wall is
-- two skins (outside and inside) with the board lines carved in, the corner and door posts, the window's trims, the
-- door, its hinges and handle, and the whole roof (both slopes and the gables) as one piece. So here:
--   * a wall's two skins become one layer of boards (B.building.board high) from its outer face to its inner one, cut
--     where a post or the window's frame stands in the wall, so each board ends on a post's face;
--   * a post or trim is one wooden part, the door another; small metal bits (hinges, handle) are steel;
--   * the roof becomes corrugated steel sheets (B.building.sheet wide) on each slope, screwed onto the walls' tops;
--   * a nail at each end of a board, into the post it ends on.
-- A board is bonded only to the posts it ends on (the gap between rows keeps rows apart), so pulling its nails frees it.
-- The structure is drawn as the model while whole; its pieces wear the model's picture (breakable.structure{model}).
-- The walls must stand square to the model's axes (the shed's do); a turned wall is left out, and said so.
--
-- shared.buildingParts(model) -> parts, nails: part positions in the model's own space; nails {pos, plank, out, kind}.

local B = shared.balance
B.building = B.building or {
  board = 0.19,        -- m, a wall board's height (the shed's carved boards: 11 on a 2.12 m wall)
  gap = 0.004,         -- m between two rows of boards (only nails hold a board, not its neighbour)
  minThick = 0.05,     -- m, the thinnest a structure part may be (its cell)
  sheet = 0.83,        -- m, a roof sheet's width along the ridge (three a slope on the shed)
  sheetThick = 0.05,
  smallMetal = 0.35,   -- m: a piece no longer than this is metal (a hinge, the handle)
  nailsPerEnd = 1,     -- nails at each end of a board (Kees: fewer nails)
  screwsPerSheet = 2,
  wallFastening = "nail",
  roofFastening = "screw",
  chunk = 0.3,         -- m, the size a board breaks into
  -- Each part wears its own share of the model (breakable.structure part model + cut), so the building looks exactly
  -- like the Synty one whole and broken (Kees 2026-11-30 18:17: the modular shed of Construction planks and iron
  -- sheets "doesn't look like the Synty one"). The roof is then the model's own roof cut into sheet-wide strips
  -- along its slab (`roofSlab` thick, `roofSpare` more so they hold all its triangles), of `roofMaterial`.
  wearModel = true,
  roofSlab = 0.12,     -- m, how thick the model's roof is (Synty's garden shed)
  roofSpare = 0.04,
  roofMaterial = "wood",
  -- A roof strip comes down once fewer than this share of the wall tops and posts it rests on still stand (hut.lua).
  -- The weight check alone left the gable roof up on two posts after the front and back walls went (BUILD's n76 film,
  -- 5 Dec): a light roof (60 kg/m^3) bonded to two posts is well within what they hold (stress 0.17 of 1).
  roofHolds = 0.5,
  -- ... and the gables and the whole roof come down once fewer than this share of the parts under the eaves (boards,
  -- posts, the door) stand: the film's gable frame stood on two corner posts with every wall gone.
  wallsHold = 0.35,
}
local P = B.building

-- The materials a garden shed is made of (Kees: "add the properties of the materials"). A part is at least 5 cm (the
-- structure's cell), thicker than a 0.5 mm corrugated sheet or a 12 mm board, so each has its own density: the part
-- weighs what the real sheet or board does (sheet: 4.7 kg/m^2 / 0.05 m; boards ~6 kg/m^2 over the wall's ~0.1 m).
-- [theory] figures: corrugated 0.5 mm galvanised steel ~4.7 kg/m^2 (manufacturers' tables); softwood 450-550 kg/m^3.
P.sheetDensity = P.sheetDensity or 95
P.claddingDensity = P.claddingDensity or 60
if materials and materials.define then
  local ok, why = materials.define {
    sheet_steel = { like = "steel", label = "Corrugated steel sheet", density = P.sheetDensity },
    cladding = { like = "wood", label = "Shed boards", density = P.claddingDensity },
    -- the boards of a shed wearing its model: the model is the outside; this colour shows only in the gaps between
    -- boards (a shadow there, as in the model's carved lines) and is shaded lighter on broken faces
    shed_board = { like = "wood", label = "Shed boards", density = P.claddingDensity, color = { 0.24, 0.2, 0.17 } },
  }
  if not ok then print("building.lua: materials: " .. tostring(why)) end
end
-- They pay, sound and break as the material they are a kind of (tools.lua, skills.lua).
shared.materialFamily = shared.materialFamily or {}
shared.materialFamily.sheet_steel, shared.materialFamily.cladding, shared.materialFamily.shed_board = "steel", "wood", "wood"
B.price.sheet_steel, B.price.cladding = B.price.sheet_steel or B.price.steel, B.price.cladding or B.price.wood
B.price.shed_board = B.price.shed_board or B.price.cladding

local AX = { "x", "y", "z" }
local function dot(a, b) return a.x * b.x + a.y * b.y + a.z * b.z end
local function cross(a, b) return Vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) end
local function norm(v) local l = math.sqrt(dot(v, v)); return l > 1e-9 and v * (1 / l) or v end
local function unit(i) return Vec(i == 1 and 1 or 0, i == 2 and 1 or 0, i == 3 and 1 or 0) end
-- The world axis a direction runs along, or nil if it is turned.
local function axisOf(v)
  for i = 1, 3 do if math.abs(v[AX[i]]) > 0.999 then return i end end
end

function shared.buildingParts(model)
  local islands = models.islands(model)
  local parts, nails = {}, {}
  local function add(p) parts[#parts + 1] = p; return #parts end
  local lo, hi = Vec(1e9, 1e9, 1e9), Vec(-1e9, -1e9, -1e9)
  for _, s in ipairs(islands) do
    local h = Vec(0, 0, 0)
    for _, ax in ipairs({ { s.right, s.size.x }, { s.up, s.size.y }, { s.forward, s.size.z } }) do
      h = h + Vec(math.abs(ax[1].x), math.abs(ax[1].y), math.abs(ax[1].z)) * (ax[2] / 2)
    end
    s.lo, s.hi, s.square = s.pos - h, s.pos + h, axisOf(s.right) and axisOf(s.up)
    lo = Vec(math.min(lo.x, s.lo.x), math.min(lo.y, s.lo.y), math.min(lo.z, s.lo.z))
    hi = Vec(math.max(hi.x, s.hi.x), math.max(hi.y, s.hi.y), math.max(hi.z, s.hi.z))
  end
  local centre = (lo + hi) * 0.5
  -- A square part from its world box (so the structure bonds it by its faces), at least minThick each way.
  local function box(l, h, material, extra)
    local size, mid = h - l, (l + h) * 0.5
    size = Vec(math.max(size.x, P.minThick), math.max(size.y, P.minThick), math.max(size.z, P.minThick))
    local p = { pos = mid, size = size, material = material, chunk = (material == "wood" or material == "cladding") and P.chunk or 0,
                grain = size.y >= math.max(size.x, size.z) and "y" or (size.x >= size.z and "x" or "z") }
    for k, v in pairs(extra or {}) do p[k] = v end
    return add(p)
  end
  -- What each island is.
  local skins, posts, roof, small, doors = {}, {}, nil, {}, {}
  for _, s in ipairs(islands) do
    if s.lo.y > (lo.y + hi.y) / 2 and s.size.x > 1.5 and s.size.z > 0.3 then roof = s
    elseif s.size.x <= P.smallMetal then small[#small + 1] = s
    elseif s.size.z <= 0.05 and s.size.x >= 0.4 then skins[#skins + 1] = s
    elseif s.size.y >= 0.5 and s.size.z >= 0.06 and s.size.z <= 0.1 then doors[#doors + 1] = s
    else posts[#posts + 1] = s end
  end
  local postIds = {}
  for _, s in ipairs(posts) do
    if s.square then postIds[#postIds + 1] = { id = box(s.lo, s.hi, "wood"), s = s }
    else print("building.lua: a turned post left out at " .. tostring(s.pos)) end
  end
  local doorIds = {}
  for _, s in ipairs(doors) do doorIds[#doorIds + 1] = { id = box(s.lo, s.hi, "wood"), s = s } end
  -- Pair a wall's two skins (the same wall's outside and inside): the wall runs from the one's outer face to the
  -- other's inner face.
  local walls, used = {}, {}
  for i, s in ipairs(skins) do
    if not used[i] then
      local n = axisOf(s.forward)
      if not (n and s.square) then print("building.lua: a turned wall left out at " .. tostring(s.pos))
      else
        local w = { lo = s.lo, hi = s.hi, n = n }
        for j = i + 1, #skins do
          local o = skins[j]
          if not used[j] and axisOf(o.forward) == n and math.abs(o.pos[AX[n]] - s.pos[AX[n]]) < 0.12
             and (o.pos - s.pos):length() < 0.15 + math.abs(o.pos[AX[n]] - s.pos[AX[n]]) then
            used[j] = true
            w.lo = Vec(math.min(w.lo.x, o.lo.x), math.min(w.lo.y, o.lo.y), math.min(w.lo.z, o.lo.z))
            w.hi = Vec(math.max(w.hi.x, o.hi.x), math.max(w.hi.y, o.hi.y), math.max(w.hi.z, o.hi.z))
          end
        end
        walls[#walls + 1] = w
      end
    end
  end
  for _, w in ipairs(walls) do
    local n = AX[w.n]
    local hi = w.n == 1 and 3 or 1 -- the wall's run: along z for a wall facing x, along x for one facing z
    local h = AX[hi]
    local out = unit(w.n) * ((w.lo[n] + w.hi[n]) / 2 > centre[n] and 1 or -1)
    -- What stands in the wall (posts, the window's frame): the board rows stop at it.
    local inWall = {}
    for _, pp in ipairs(postIds) do
      local q = pp.s
      if q.hi[n] > w.lo[n] + 0.005 and q.lo[n] < w.hi[n] - 0.005 and q.hi[h] > w.lo[h] - 0.01 and q.lo[h] < w.hi[h] + 0.01 then
        inWall[#inWall + 1] = pp
      end
    end
    -- the window: the frame's whole box is a hole (its trims are posts in the wall)
    local frame
    for _, pp in ipairs(inWall) do
      local q = pp.s
      if q.size.x < 1.0 then
        frame = frame or { lo = q.lo, hi = q.hi }
        frame.lo = Vec(math.min(frame.lo.x, q.lo.x), math.min(frame.lo.y, q.lo.y), math.min(frame.lo.z, q.lo.z))
        frame.hi = Vec(math.max(frame.hi.x, q.hi.x), math.max(frame.hi.y, q.hi.y), math.max(frame.hi.z, q.hi.z))
      end
    end
    local height = w.hi.y - w.lo.y
    local width = w.hi[h] - w.lo[h]
    -- A narrow upright panel (the shed's front either side of the door: its boards run up and down) is cut into
    -- upright boards its full height (BUILD 29k: cut in rows they came off as short blocks), each joined to the post
    -- beside the panel and nailed top and bottom to the rails behind it.
    if height > 2.5 * width and width < 0.8 then
      local cols = math.max(1, math.floor(width / P.board + 0.5))
      local colW = width / cols
      local nearPost, nd = nil, 1e9
      for _, pp in ipairs(postIds) do
        local d = math.abs(pp.s.pos[h] - (w.lo[h] + w.hi[h]) / 2) + math.abs(pp.s.pos[n] - (w.lo[n] + w.hi[n]) / 2) * 4
        if pp.s.size.x >= 1.0 and d < nd then nearPost, nd = pp.id, d end
      end
      local prev
      for k = 0, cols - 1 do
        local l, u = Vec(0, w.lo.y, 0), Vec(0, w.hi.y, 0)
        l[n], u[n] = w.lo[n], w.hi[n]
        l[h], u[h] = w.lo[h] + k * colW + P.gap / 2, w.lo[h] + (k + 1) * colW - P.gap / 2
        local js = {}
        if nearPost then js[#js + 1] = nearPost end
        if prev then js[#js + 1] = prev end
        local id = box(l, u, "cladding", { grain = "y", joins = js, joinArea = 0.002 })
        prev = id
        for _, t in ipairs({ 0.15, 0.85 }) do
          local pos = Vec(0, w.lo.y + height * t, 0)
          pos[h] = (l[h] + u[h]) / 2
          pos[n] = out[n] > 0 and w.hi[n] or w.lo[n]
          nails[#nails + 1] = { pos = pos, plank = id, out = out, kind = P.wallFastening }
        end
      end
      goto nextWall
    end
    local rows = math.max(1, math.floor(height / P.board + 0.5))
    local rowH = height / rows
    for r = 0, rows - 1 do
      local y0, y1 = w.lo.y + r * rowH + P.gap / 2, w.lo.y + (r + 1) * rowH - P.gap / 2
      -- the run along the wall, less every post (or the frame) it meets, each cut remembering what it ends on
      local runs = { { a = w.lo[h], b = w.hi[h] } }
      local cuts = {}
      for _, pp in ipairs(inWall) do
        local q = pp.s
        if q.size.x >= 1.0 and q.hi.y > y0 and q.lo.y < y1 then cuts[#cuts + 1] = { a = q.lo[h], b = q.hi[h], id = pp.id } end
      end
      if frame and frame.hi.y > y0 and frame.lo.y < y1 then cuts[#cuts + 1] = { a = frame.lo[h], b = frame.hi[h] } end
      for _, c in ipairs(cuts) do
        local nr = {}
        for _, run in ipairs(runs) do
          if c.b <= run.a or c.a >= run.b then nr[#nr + 1] = run
          else
            if c.a > run.a then nr[#nr + 1] = { a = run.a, b = c.a, ea = run.ea, eb = c.id } end
            if c.b < run.b then nr[#nr + 1] = { a = c.b, b = run.b, ea = c.id, eb = run.eb } end
          end
        end
        runs = nr
      end
      for _, run in ipairs(runs) do
        if run.b - run.a > 0.06 then
          local l, u = Vec(0, y0, 0), Vec(0, y1, 0)
          l[n], u[n] = w.lo[n], w.hi[n]
          l[h], u[h] = run.a, run.b
          local id = box(l, u, "cladding", { grain = h })
          -- a nail at each end into the post it ends on, on the wall's outside
          for _, e in ipairs({ { run.ea, run.a + 0.05 }, { run.eb, run.b - 0.05 } }) do
            if e[1] then
              for k = 1, P.nailsPerEnd do
                local pos = Vec(0, y0 + (y1 - y0) * k / (P.nailsPerEnd + 1), 0)
                pos[h] = e[2]
                pos[n] = out[n] > 0 and w.hi[n] or w.lo[n]
                nails[#nails + 1] = { pos = pos, plank = id, out = out, kind = P.wallFastening }
              end
            end
          end
        end
      end
    end
    ::nextWall::
  end
  -- Hinges and the handle: steel, joined to the door they are on (or whatever is nearest).
  local function nearest(pos, list)
    local best, bd = nil, 1e9
    for _, it in ipairs(list) do
      local d = (it.s.pos - pos):length()
      if d < bd then best, bd = it.id, d end
    end
    return best
  end
  for _, s in ipairs(small) do
    local on = nearest(s.pos, #doorIds > 0 and doorIds or postIds)
    box(s.lo, s.hi, "steel", { joins = on and { on } or nil, joinArea = 0.002 })
  end
  -- The door hangs on the posts either side of it.
  for _, d in ipairs(doorIds) do
    local js = {}
    for _, pp in ipairs(postIds) do
      if math.abs(pp.s.pos.z - d.s.pos.z) < 0.15 and math.abs(pp.s.pos.x - d.s.pos.x) < d.s.size.y / 2 + 0.15 then js[#js + 1] = pp.id end
    end
    parts[d.id].joins, parts[d.id].joinArea = js, 0.004
  end
  -- The roof: two slopes from the ridge down to the eaves, corrugated steel sheets screwed down over the walls' tops.
  if roof then
    local alongAxis = (roof.hi.z - roof.lo.z) > (roof.hi.x - roof.lo.x) and 3 or 1
    local along = unit(alongAxis)
    local across = unit(alongAxis == 3 and 1 or 3)
    local ac = AX[alongAxis == 3 and 1 or 3]
    local ridgeY, eaveY = roof.hi.y, roof.lo.y
    local half = (roof.hi[ac] - roof.lo[ac]) / 2
    local length = roof.hi[AX[alongAxis]] - roof.lo[AX[alongAxis]]
    -- The gables: the triangle over each end wall, under the roof, in boards that get shorter up to the ridge.
    local rise = ridgeY - eaveY
    local gabled = {}
    for _, w in ipairs(walls) do
      local n = AX[w.n]
      local sign = (w.lo[n] + w.hi[n]) / 2 > centre[n] and 1 or -1
      if w.n == alongAxis and rise > 0.1 and not gabled[sign] then
        gabled[sign] = true
        local out = unit(w.n) * sign
        local y, below = w.hi.y - P.gap / 2, nil -- on this wall's top board
        -- the roof's underside at the ridge: under the sheets, or (wearing the model) under the model's roof slab
        local under = ridgeY - (P.wearModel and P.roofSlab * 1.15 or P.sheetThick)
        while y + (P.wearModel and 0.02 or 0.06) < under do
          local y1 = math.min(y + P.board, under)
          -- as wide as the roof's underside is at its top (sheetThick under the sheets); wearing the model, at the
          -- row's bottom, so the board holds all of the gable triangle the model has there (its top corners reach
          -- into the roof strips, which do not bond to it)
          local wide = 2 * half * math.max(0, (under - (P.wearModel and y or y1 + P.sheetThick)) / rise)
          if wide < 0.1 then break end
          -- the first row sits on the wall's top; each row above is nailed through to the one below (no face holds it)
          local l, u = Vec(0, below and y + P.gap / 2 or y, 0), Vec(0, y1 - P.gap / 2, 0)
          l[n], u[n] = w.lo[n], w.hi[n]
          -- wearing the model: out to the roof's end, where the model's gable face is
          if P.wearModel then
            if sign > 0 then u[n] = math.max(u[n], roof.hi[n] - 0.01) else l[n] = math.min(l[n], roof.lo[n] + 0.01) end
          end
          l[ac], u[ac] = (roof.hi[ac] + roof.lo[ac]) / 2 - wide / 2, (roof.hi[ac] + roof.lo[ac]) / 2 + wide / 2
          local id = box(l, u, "cladding", { grain = ac, joins = below and { below } or nil, joinArea = 0.003, upper = true })
          below = id
          for e = -1, 1, 2 do
            local pos = Vec(0, (y + y1) / 2, 0)
            pos[ac] = (roof.hi[ac] + roof.lo[ac]) / 2 + e * (wide / 2 - 0.05)
            pos[n] = out[n] > 0 and w.hi[n] or w.lo[n]
            nails[#nails + 1] = { pos = pos, plank = id, out = out, kind = P.wallFastening }
          end
          y = y1
        end
      end
    end
    -- What stands under the eaves (the walls' boards, the posts, the door): the gables and the roof rest on it (hut.lua).
    for _, p in ipairs(parts) do
      if not p.upper and p.pos.y + p.size.y / 2 < eaveY + 0.05 then p.wall = true end
    end
    local tops = {} -- the top board of each wall, and the posts: what a sheet rests on
    for i, p in ipairs(parts) do
      if (p.material == "wood" or p.material == "cladding") and p.pos.y + p.size.y / 2 > eaveY - 0.25 then tops[#tops + 1] = i end
    end
    for side = -1, 1, 2 do
      local down = norm(across * (side * half) + Vec(0, eaveY - ridgeY, 0))
      local normal = norm(cross(down, along))
      if normal.y < 0 then normal = normal * -1 end
      local slope = math.sqrt(half * half + (ridgeY - eaveY) ^ 2)
      local n = math.max(1, math.floor(length / P.sheet + 0.5))
      local w = length / n
      local ridge = Vec(roof.pos.x, ridgeY, roof.pos.z)
      ridge[ac] = (roof.hi[ac] + roof.lo[ac]) / 2
      for k = 0, n - 1 do
        local a = -length / 2 + (k + 0.5) * w
        local at = ridge + down * (slope / 2) + along * a - normal * (P.sheetThick / 2)
        local js = {}
        for _, i in ipairs(tops) do
          local p = parts[i]
          local d = p.pos - at
          if (p.pos[ac] - ridge[ac]) * side > half * 0.5 and math.abs(dot(d, along)) < w / 2 + p.size[AX[alongAxis]] / 2 then js[#js + 1] = i end
        end
        local pos, size, right, up = at, Vec(slope, P.sheetThick, w - P.gap), down, normal
        if P.wearModel then
          -- along the model's roof slab (P.roofSlab thick): from under the ridge's top to over the eave's bottom, a
          -- little thicker than the slab so it holds all its triangles and no more
          local t = P.roofSlab
          local r0 = ridge - Vec(0, t / 2, 0)
          local e0 = ridge + across * (side * half) + Vec(0, eaveY - ridgeY + t / 2, 0)
          local dn = e0 - r0
          local len = math.sqrt(dot(dn, dn))
          right = dn * (1 / len)
          up = norm(cross(right, along))
          if up.y < 0 then up = up * -1 end
          pos, size = r0 + dn * 0.5 + along * a, Vec(len, t + P.roofSpare, w - P.gap)
        end
        local id = add({ pos = pos, size = size, right = right, up = up,
          material = P.wearModel and P.roofMaterial or "sheet_steel",
          chunk = 0, grain = "x", joins = js, joinArea = 0.01, restsOn = js })
        -- screws over the walls' top line
        local wallOut = 0
        for _, i in ipairs(js) do wallOut = math.max(wallOut, (parts[i].pos[ac] - ridge[ac]) * side) end
        local t = math.min(1, math.max(0, wallOut / half))
        for j = 1, P.screwsPerSheet do
          local z = a + (j - (P.screwsPerSheet + 1) / 2) * (w / P.screwsPerSheet)
          nails[#nails + 1] = { pos = ridge + down * (slope * t) + along * z, plank = id, out = normal, kind = P.roofFastening }
        end
      end
    end
  end
  -- The model's pieces sink into each other (a trim into the next, a hinge into the door): pieces that overlap would
  -- shove each other apart once loose. The smaller is cut back to the other's face, where they then bond.
  for _ = 1, 2 do
    for i = 1, #parts do
      for j = i + 1, #parts do
        local a, b = parts[i], parts[j]
        if not a.right and not b.right then
          local k, least = nil, 1e9
          for _, ax in ipairs(AX) do
            local pen = (a.size[ax] + b.size[ax]) / 2 - math.abs(a.pos[ax] - b.pos[ax])
            if pen <= 0.002 then k = nil; least = -1; break end
            if pen < least then k, least = ax, pen end
          end
          if k then
            if a.size.x * a.size.y * a.size.z < b.size.x * b.size.y * b.size.z then a, b = b, a end
            local side = b.pos[k] >= a.pos[k] and 1 or -1
            local face = a.pos[k] + side * a.size[k] / 2
            local far = b.pos[k] + side * b.size[k] / 2
            local size = math.abs(far - face)
            if size >= 0.02 then b.size[k], b.pos[k] = size, (far + face) / 2 end
          end
        end
      end
    end
  end
  if P.wearModel then
    local mlo, mhi = models.bounds(model)
    local cut = { pos = (mlo + mhi) * 0.5, right = Vec(1, 0, 0), up = Vec(0, 1, 0) }
    for _, p in ipairs(parts) do
      p.model, p.cut = model, cut
      if p.material == "cladding" or p.material == "wood" then p.material = "shed_board" end
    end
  end
  return parts, nails
end

-- The cut building stretched to another size (Kees 15 Dec: the bigger shed "doesn't have the same textures as the shed
-- that we had, and it is also not the roof that was before"): the Synty shed's own pieces, each wearing its share of the
-- model (cut), every part, nail and the model's place scaled by S (x, y, z) about the footprint's middle. The cut's
-- scale stretches the model's triangles the same way, so the boards, trims and roof keep the shed's own look. A turned
-- part (a roof strip) gets its axes from the scaled ones, its box a little thicker so the stretched slope stays inside.
-- shared.scaleBuildingParts(parts, nails, S) -> parts, nails (changed in place).
function shared.scaleBuildingParts(parts, nails, S)
  if not parts or #parts == 0 then return parts, nails end
  local lo, hi = Vec(1e9, 0, 1e9), Vec(-1e9, 0, -1e9)
  for _, p in ipairs(parts) do
    lo = Vec(math.min(lo.x, p.pos.x), 0, math.min(lo.z, p.pos.z))
    hi = Vec(math.max(hi.x, p.pos.x), 0, math.max(hi.z, p.pos.z))
  end
  local c = Vec((lo.x + hi.x) / 2, 0, (lo.z + hi.z) / 2)
  local function mul(a, b) return Vec(a.x * b.x, a.y * b.y, a.z * b.z) end
  local function at(v) return c + mul(S, v - c) end
  local function unit(v) local l = v:length(); return l > 1e-9 and v * (1 / l) or v end
  local function cross(a, b) return Vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) end
  local cuts = {}
  for _, p in ipairs(parts) do
    p.pos = at(p.pos)
    if p.right or p.up then
      local r, u = p.right or Vec(1, 0, 0), p.up or Vec(0, 1, 0)
      local f = cross(r, u)
      local sr, su, sf = mul(S, r), mul(S, u), mul(S, f)
      local r2 = unit(sr)
      local f2 = unit(cross(r2, su))
      local u2 = cross(f2, r2)
      p.size = Vec(p.size.x * sr:length(), p.size.y * su:length() + 0.01, p.size.z * sf:length())
      p.right, p.up = r2, u2
    else
      p.size = mul(S, p.size)
    end
    if p.cut and not cuts[p.cut] then
      cuts[p.cut] = true
      p.cut.pos = at(p.cut.pos)
      p.cut.scale = mul(p.cut.scale or Vec(1, 1, 1), S)
    end
  end
  for _, n in ipairs(nails or {}) do
    n.pos = at(n.pos)
    if n.out then n.out = unit(Vec(n.out.x / S.x, n.out.y / S.y, n.out.z / S.z)) end
  end
  return parts, nails
end
