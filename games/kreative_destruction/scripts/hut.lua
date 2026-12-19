-- hut.lua: the wooden hut of the first day (docs/SPEC.md M2, docs/DECISIONS.md D-26, D-34).
--
-- One breakable structure standing on the slab game.lua laid: single planks nailed to corner posts and studs (a door in
-- the front, a window in each side), roof beams and a screwed-down plank roof, plus one steel ridge beam you can't break
-- with a hammer (D-34). It carries its own weight: knock out the walls under the roof and the roof comes down. Wood
-- splits along its grain, with real fracture on: a hammer blow cuts long splinters out round the hit. With a model (the
-- level prop `model`, or KHY_OPTION_HUT_MODEL) the hut is that building cut into its boards instead (building.lua).
--
-- Everything is measured from the middle of the hut's floor. The sizes are the level's `wood_hut`
-- entity (B8: levels/site.level.json, the editor's Level panel: pick the hut, change a number in its
-- props, Save). More boxes go in as `structure_box` entities (structure = hut). The numbers below are
-- only used when the level has no wood_hut.

if not breakable or not breakable.structure then
  print("hut.lua: no breakable.structure in this build")
  return
end

local site = shared.site or { hut = Vec(0, 0, -5) }

local HUT = {
  width = 4.0,      -- x, metres
  depth = 3.0,      -- z
  height = 2.4,     -- walls
  post = 0.12,      -- corner posts
  plank = 0.3,      -- the size the planks break into (metres): smaller = more, smaller pieces
  door = { width = 0.9, height = 2.0 },
  window = { width = 0.9, height = 0.8, sill = 1.0 },
  roof = { overhang = 0.25, thick = 0.06, beam = 0.12 },
  floor = 0.008,    -- the slab's top (game.lua): flush with the ground, no step at the door
  doorX = 0.4,      -- the door's middle, from the front wall's middle (+ = right, seen from outside)
  windows = "left right",
  ridge = "steel",  -- the ridge beam's material ("none": no ridge beam)
  lamp = true,
  -- Kees 2026-11-29 ("make it from wooden planks", nails): the walls and the roof are single planks with a gap between
  -- them, on rails (walls) and beams (roof) they are nailed to. Each plank only touches what it is nailed to, so a
  -- plank comes off on its own.
  plankWidth = 0.2,   -- m, a plank's width where one width is used (the roof below; level prop plank_width)
  -- Kees 2026-11-29 ("smaller and bigger planks so that the nails are reduced"): the walls' rows go wide, narrow,
  -- wide ... (m, bottom up, repeating); a wide plank (>= wideFrom) takes nailsPerCrossing, a narrow one 1.
  plankWidths = { 0.4, 0.25 },
  wideFrom = 0.35,
  roofPlank = 0.4,    -- m, the roof's planks
  roofFixings = 1,    -- screws where a roof plank crosses a beam
  plankThick = 0.05,  -- m (no thinner than the structure's cell, 5 cm)
  plankGap = 0.006,   -- m between two planks (so they are not bonded to each other)
  stud = { 0.06, 0.1 }, -- m: an upright stud's width and depth, behind the planks
  studEvery = 0.9,    -- m between studs (0.6 before: fewer studs, fewer nails)
  nailsPerCrossing = 2, -- nails where a plank crosses a stud, post or beam (shared.hut.nails, for the claw hammer)
  -- Kees 2026-11-29 ("other fastenings"): what holds the walls and what holds the roof (a kind in B.fasteners): the roof
  -- is screwed down, so the impact driver (or a lot of crowbar) takes it apart. Level props: wall_fastening, roof_fastening.
  fastenings = { walls = "nail", roof = "screw" },
}

-- The level's wood_hut entity (its props are text: a missing or wrong one keeps the default above).
local level = shared.level or { entities = {} }
local extraBoxes = {}
for _, e in ipairs(level.entities or {}) do
  local pr = e.props or {}
  if e.class == "wood_hut" then
    local function n(key, default) return tonumber(pr[key]) or default end
    HUT.width, HUT.depth, HUT.height = n("width", HUT.width), n("depth", HUT.depth), n("height", HUT.height)
    HUT.post, HUT.plank = n("post", HUT.post), n("plank", HUT.plank)
    HUT.door = { width = n("door_width", HUT.door.width), height = n("door_height", HUT.door.height) }
    HUT.doorX = n("door_x", HUT.doorX)
    HUT.window = { width = n("window_width", HUT.window.width), height = n("window_height", HUT.window.height), sill = n("window_sill", HUT.window.sill) }
    HUT.roof = { overhang = n("roof_overhang", HUT.roof.overhang), thick = n("roof_thick", HUT.roof.thick), beam = n("roof_beam", HUT.roof.beam) }
    if pr.windows then HUT.windows = pr.windows end
    if pr.ridge and pr.ridge ~= "" then HUT.ridge = pr.ridge end
    if pr.lamp then HUT.lamp = pr.lamp ~= "false" end
    if pr.model and pr.model ~= "" then HUT.model = pr.model end
    HUT.plankWidth, HUT.plankThick = n("plank_width", HUT.plankWidth), n("plank_thick", HUT.plankThick)
    local function kind(key, default) return (pr[key] and pr[key] ~= "") and pr[key] or default end
    HUT.fastenings = { walls = kind("wall_fastening", HUT.fastenings.walls), roof = kind("roof_fastening", HUT.fastenings.roof) }
    if (e.yaw or 0) % 360 ~= 0 then print("hut.lua: the hut can't be turned yet (its Turn is left at 0)") end
  elseif e.class == "structure_box" and (pr.structure or "hut") == "hut" then
    extraBoxes[#extraBoxes + 1] = e
  end
end

local parts = {}
local function part(pos, size, material, chunk, grain, extra)
  local p = { pos = pos, size = size, material = material, chunk = chunk or 0, grain = grain or "y" }
  if extra then for k, v in pairs(extra) do p[k] = v end end
  parts[#parts + 1] = p
end

-- The concrete slab the hut stands on (Kees 2026-11-25: "the wooden houses should stand on a concrete slab
-- that can be broken as well for some money"; the overhead swing, alt fire, breaks it into chunks). It is
-- the level's `concrete_slab` entity: its place is the middle of its underside, on the ground; props `size` "x y z" (metres; y is the thickness), `chunk` (the size it breaks into), `material`, `smallest` / `growth` (a hit's pieces: m at the hit, m bigger per m away; B20). Its own
-- breakable structure, so it can go after the hut is down (or before: the hut keeps standing on the ground).
local slab
for _, e in ipairs(level.entities or {}) do
  if e.class == "concrete_slab" then
    local pr = e.props or {}
    slab = { pos = e.pos, size = (shared.vecOf and shared.vecOf(pr.size, nil)) or Vec(4.5, 0.15, 3.5),
      chunk = tonumber(pr.chunk) or 0.35, material = pr.material or "concrete", name = pr.name or "hut",
      smallest = tonumber(pr.smallest) or 0.12, growth = tonumber(pr.growth) or 0.6 }
  end
end
-- K5 (Kees 2026-12-03: "every house gets its own concrete slab; the shed's slab sticks out only about 50 cm"): with the
-- garden shed standing on it (its model loads), the slab is the shed's footprint (B.shed) and slabOut m round it.
do
  local want = (khy.option and khy.option("hut_model")) or HUT.model
  local Sh = shared.balance.shed
  if slab and slab.name == "hut" and want and want ~= "none" and want ~= "" and Sh and models and models.load and models.load(want) then
    local out = Sh.slabOut or 0.5
    slab.size = Vec(Sh.width + 2 * out, slab.size.y, Sh.depth + 2 * out)
  end
end
if slab and (slab.name == "hut") then
  local part = { pos = Vec(0, slab.size.y / 2, 0), size = slab.size, material = slab.material, chunk = slab.chunk, grain = "y" }
  local slabId, whyNot = breakable.structure { pos = slab.pos, parts = { part }, exact = true, fracture = true, cell = 0.08,
    smallest = slab.smallest, growth = slab.growth } -- B20: chunks, not gravel
  if slabId then
    shared.structures = shared.structures or {}
    shared.structures.slab = { id = slabId, origin = slab.pos, parts = { part } }
    HUT.floor = slab.pos.y + slab.size.y - site.hut.y -- the hut stands on its top
    print(("hut.lua: the concrete slab is down (%.1f x %.1f m, %.2f m thick)"):format(slab.size.x, slab.size.z, slab.size.y))
  else
    print("hut.lua: the slab could not be built: " .. tostring(whyNot))
  end
end

local W, D, H = HUT.width, HUT.depth, HUT.height
local y0 = HUT.floor
local hx, hz = W / 2, D / 2

-- Kees 2026-11-29: the planked walls, as a shed is clad: the planks run level, one row above the other with a gap,
-- on the outside of the posts and the upright studs behind them, and are nailed to every post and stud they cross.
-- A wall runs along `axis` ("x" or "z"); `at` is the posts' outer line, `outward` (+1/-1) the way out of the hut; the
-- planks go from a0 to a1, the studs between the posts. Holes {a0, a1, y0, y1} cut the rows, with a stud each side.
local nails = {}
local function plankWall(axis, at, a0, a1, holes, outward)
  local pw, pt, gap = HUT.plankWidth, HUT.plankThick, HUT.plankGap
  local sw, sd = HUT.stud[1], HUT.stud[2]
  local function place(a, y, depth, sa, sy, sd2, mat, chunk, grain)
    -- depth: out from the posts' line to the box's middle (negative: inside)
    local pos = axis == "x" and Vec(a, y0 + y, at + outward * depth) or Vec(at + outward * depth, y0 + y, a)
    local size = axis == "x" and Vec(sa, sy, sd2) or Vec(sd2, sy, sa)
    part(pos, size, mat, chunk, grain)
    return #parts
  end
  -- The studs: one each side of every hole, then one every studEvery m where there is room; the corner posts hold the ends.
  local studs = { { a = a0 + HUT.post / 2, post = true }, { a = a1 - HUT.post / 2, post = true } }
  local function free(a, keep)
    for _, st in ipairs(studs) do if math.abs(st.a - a) < keep then return false end end
    for _, h in ipairs(holes) do if a > h[1] - sw / 2 and a < h[2] + sw / 2 then return false end end
    return true
  end
  for _, h in ipairs(holes) do
    for _, a in ipairs({ h[1] - sw / 2, h[2] + sw / 2 }) do
      if a > a0 + HUT.post and a < a1 - HUT.post then studs[#studs + 1] = { a = a } end
    end
  end
  local n = math.floor((a1 - a0) / HUT.studEvery)
  for k = 1, n - 1 do
    local a = a0 + k * (a1 - a0) / n
    if free(a, HUT.studEvery * 0.5) then studs[#studs + 1] = { a = a } end
  end
  for _, st in ipairs(studs) do
    if not st.post then st.id = place(st.a, H / 2, -sd / 2, sw, H, sd, "wood", 0.6, "y") end
  end
  -- The rows of planks, cut by the holes; each piece nailed to the studs and posts it crosses.
  -- the rows' heights: HUT.plankWidths in turn, scaled so they fill the wall exactly
  local widths = {}
  local total, k = 0, 0
  local ws = HUT.plankWidths or { pw }
  while total < H - 0.05 do
    k = k + 1
    local w = ws[(k - 1) % #ws + 1]
    widths[#widths + 1] = w
    total = total + w + gap
  end
  local scale = (H - (#widths - 1) * gap) / (total - gap)
  local y = 0
  for r = 1, #widths do
    local h = widths[r] * scale
    local ylo = y
    local yhi = ylo + h
    y = yhi + gap
    local perCrossing = widths[r] >= (HUT.wideFrom or 0) and HUT.nailsPerCrossing or 1
    local cuts = {}
    for _, ho in ipairs(holes) do if yhi > ho[3] + 0.02 and ylo < ho[4] - 0.02 then cuts[#cuts + 1] = ho end end
    table.sort(cuts, function(p, q) return p[1] < q[1] end)
    local segs, from = {}, a0
    for _, ho in ipairs(cuts) do segs[#segs + 1] = { from, ho[1] }; from = ho[2] end
    segs[#segs + 1] = { from, a1 }
    for _, sg in ipairs(segs) do
      if sg[2] - sg[1] > 0.1 then
        local id = place((sg[1] + sg[2]) / 2, (ylo + yhi) / 2, pt / 2, sg[2] - sg[1], h, pt, "wood", HUT.plank, axis)
        for _, st in ipairs(studs) do
          if st.a > sg[1] and st.a < sg[2] then
            for k2 = 1, perCrossing do
              local ny = ylo + h * k2 / (perCrossing + 1)
              local pos = axis == "x" and Vec(st.a, y0 + ny, at + outward * pt) or Vec(at + outward * pt, y0 + ny, st.a)
              nails[#nails + 1] = { pos = pos, plank = id, out = axis == "x" and Vec(0, 0, outward) or Vec(outward, 0, 0),
                                    kind = HUT.fastenings.walls }
            end
          end
        end
      end
    end
  end
end

-- Corner posts, full height.
for _, c in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
  part(Vec(c[1] * (hx - HUT.post / 2), y0 + H / 2, c[2] * (hz - HUT.post / 2)), Vec(HUT.post, H, HUT.post), "wood", 0.6, "y")
end

-- Walls between the posts. The front (+z, toward the gate) has the door, off centre; each side a window.
local dw, ww = HUT.door.width, HUT.window.width
local wy0, wy1 = HUT.window.sill, HUT.window.sill + HUT.window.height
local function hasWindow(side) return tostring(HUT.windows):find(side, 1, true) ~= nil end
local door = { HUT.doorX - dw / 2, HUT.doorX + dw / 2, 0, HUT.door.height }
local function win(side) return hasWindow(side) and { -ww / 2, ww / 2, wy0, wy1 } or nil end
do
  -- the planks run from post to post on the outside of the posts' line, the rails inside them
  -- front and back run past the corners over the side walls' ends
  local pt = HUT.plankThick
  plankWall("x", hz, -hx - pt, hx + pt, { door }, 1)                              -- front, door
  plankWall("x", -hz, -hx - pt, hx + pt, {}, -1)                                  -- back
  -- the side walls stop a gap short of the front and back planks: only nails hold a plank, not its neighbour
  local g = HUT.plankGap
  plankWall("z", -hx, -hz + g, hz - g, win("left") and { win("left") } or {}, -1) -- left, window
  plankWall("z", hx, -hz + g, hz - g, win("right") and { win("right") } or {}, 1) -- right, window
end

-- Roof: beams across the width on top of the front and back walls, a steel ridge beam along
-- the middle (D-34), and a flat plank roof on them.
local rb = HUT.roof.beam
local top = y0 + H
part(Vec(0, top + rb / 2, hz - rb / 2), Vec(W, rb, rb), "wood", 0.8, "x")                   -- front beam
part(Vec(0, top + rb / 2, -hz + rb / 2), Vec(W, rb, rb), "wood", 0.8, "x")                  -- back beam
part(Vec(-hx + rb / 2, top + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "wood", 0.8, "z")         -- left beam
part(Vec(hx - rb / 2, top + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "wood", 0.8, "z")          -- right beam
if HUT.ridge ~= "none" then
  part(Vec(0, top + rb / 2, 0), Vec(W - 2 * rb, rb, 0.1), HUT.ridge, 0, "x")                -- the (steel) ridge beam, whole
end
local o = HUT.roof.overhang
do
  -- The roof's planks run front to back across the beams, a gap between them, nailed to each beam they lie on.
  local pw, gap, th = HUT.roofPlank or HUT.plankWidth, HUT.plankGap, HUT.roof.thick
  local a0, a1 = -hx - o, hx + o
  local n = math.max(1, math.floor((a1 - a0 + gap) / (pw + gap)))
  local w = (a1 - a0 - (n - 1) * gap) / n
  local y = top + rb + th / 2
  local beamsZ = { hz - rb / 2, -hz + rb / 2 }
  if HUT.ridge ~= "none" then beamsZ[#beamsZ + 1] = 0 end
  for i = 0, n - 1 do
    local x = a0 + i * (w + gap) + w / 2
    part(Vec(x, y, 0), Vec(w, th, D + 2 * o), "wood", HUT.plank, "z")
    local id = #parts
    for _, bz in ipairs(beamsZ) do
      local fix = HUT.roofFixings or HUT.nailsPerCrossing
      for k = 1, fix do
        local off = (k - (fix + 1) / 2) * (w * 0.5)
        nails[#nails + 1] = { pos = Vec(x + off, y + th / 2, bz), plank = id, out = Vec(0, 1, 0), kind = HUT.fastenings.roof }
      end
    end
  end
end

-- The level's extra boxes (structure_box): world place -> the hut's own (from the middle of its floor).
for _, e in ipairs(extraBoxes) do
  local pr = e.props or {}
  local size = (shared.vecOf and shared.vecOf(pr.size, nil)) or Vec(0.5, 0.5, 0.5)
  local g = pr.grain or "y"
  if g ~= "x" and g ~= "y" and g ~= "z" then g = "y" end
  part(e.pos - site.hut, size, pr.material or "wood", tonumber(pr.chunk) or HUT.plank, g, { anchor = pr.anchor == "true" })
end

-- Kees 2026-11-29 ("the hut already existed in the Synty assets ... rebuild it piece by piece"): model = a building's
-- model (level prop, or KHY_OPTION_HUT_MODEL): the hut is that model cut into its boards, posts, door and roof sheets
-- (building.lua), drawn as the model while whole. The boxes above are the hut without one.
HUT.model = (khy.option and khy.option("hut_model")) or HUT.model
if HUT.model == "none" or HUT.model == "" then HUT.model = nil end -- KHY_OPTION_HUT_MODEL=none: the plank hut (its tests)
local hutModel = HUT.model and models and models.load and models.load(HUT.model) or nil
local synty = hutModel ~= nil -- the Synty shed (cut or modular), not the plank hut: its inside follows B.shed
local hutPos = site.hut
if HUT.model and not hutModel then print("hut.lua: WARNING: no model " .. tostring(HUT.model) .. " (is its Synty pack installed?): the plain plank hut instead") end
-- The garden shed (G635, Kees 2026-12-13: "make the shed with the Synty assets, but bigger ... the same planks"): the
-- shed of separate Construction planks, beams and iron sheets, B.shed's size (building_shed.lua). KHY_OPTION_SHED=cut:
-- the small Synty shed's own pieces instead, each board, post, trim, hinge and roof strip its own part wearing its share
-- of the model (building.lua, Kees 2026-11-30 18:17).
-- Kees 15 Dec ("the shed is bigger, which is good, but the textures are missing ... it is also not the roof that was
-- before"): the default is now the Synty shed's own pieces (its boards, trims and roof, as before G635) stretched to
-- B.shed's size (shared.scaleBuildingParts): x and z only, so the walls and the door keep their height. KHY_OPTION_SHED=
-- modular: the Construction plank shed (G635, the before of this change); KHY_OPTION_SHED=cut: the small Synty shed.
local shedOpt = khy.option and khy.option("shed") or nil
local modular = hutModel and shared.modularShedParts and shedOpt == "modular"
local cutScale = nil -- the stretch of the Synty shed, when it is stretched
if modular then
  local mp, mn = shared.modularShedParts()
  if mp then
    parts, nails = mp, mn
    hutModel = nil -- each part wears its own model
    hutPos = site.hut + Vec(0, y0, 0)
  else
    print("hut.lua: the modular shed needs its pieces: " .. tostring(mn) .. "; the shed cut into boxes instead")
    modular = false
  end
end
if hutModel and not modular and shared.buildingParts then
  parts, nails = shared.buildingParts(hutModel)
  hutPos = site.hut + Vec(0, y0, 0) -- the model's floor on the slab
  local SH = shared.balance.shed
  if shedOpt ~= "cut" and SH and shared.scaleBuildingParts and parts and parts[1] and parts[1].cut then
    local mlo, mhi = models.bounds(hutModel)
    local w, d = mhi.x - mlo.x, mhi.z - mlo.z
    if w > 0.5 and d > 0.5 then
      cutScale = Vec(SH.width / w, 1, SH.depth / d)
      shared.scaleBuildingParts(parts, nails, cutScale)
      print(("hut.lua: the Synty shed stretched x %.2f, z %.2f to %.1f x %.1f m (its own boards, trims and roof)"):format(cutScale.x, cutScale.z, SH.width, SH.depth))
    end
  end
  -- Each part wears its own cut of the model (building.lua wearModel): the parts stay in the model's own space and
  -- the whole model is not drawn over them as well.
  if parts and parts[1] and parts[1].cut then hutModel = nil end
end

-- G326: planks held by their nails alone (02_joints.lua; the joints are made once the structure is up)
local nailedOnly = shared.fastenTargets and shared.fastenTargets(parts, nails) or 0
if nailedOnly > 0 then print(("hut.lua: %d planks are held by their nails alone"):format(nailedOnly)) end
local hutId, why = breakable.structure {
  pos = hutPos,
  model = hutModel,
  parts = parts,
  exact = true,    -- pieces with flat crack faces; wood's come out long along the grain
  fracture = true, -- a hit cuts splinters round it (D-26)
  cell = 0.05,
}
if not hutId then
  print("hut.lua: the hut could not be built: " .. tostring(why))
  return
end
if shared.onWallLayers then shared.onWallLayers(hutId) end -- a building: the camera fade may fade it (00_tuning.lua)
-- G326: every nail and screw is a joint between its plank and what it goes into (02_joints.lua): it adds its strength
-- to that bond and lets go when pulled (nails.lua) or torn off.
if shared.jointFastenings then
  local made, missed = shared.jointFastenings(hutId, nails, hutPos)
  if made + missed > 0 then print(("hut.lua: %d fastenings are joints (%d found nothing behind them)"):format(made, missed)) end
end
-- A work lamp under the roof: without it the inside is dark (PC, batch 26), and you look in there for the steel ridge.
if HUT.lamp and light and light.point then
  light.point { pos = site.hut + Vec(0, HUT.height - 0.3, 0), color = Vec(1.0, 0.85, 0.65), intensity = 3, range = 6 }
end
-- The nails (Kees 2026-11-29): where each is in the world, the plank it holds (a part index) and the way its head
-- faces. The claw hammer's pull (next) works from this list.
for _, nl in ipairs(nails) do nl.pos = hutPos + nl.pos end
-- The floor inside the walls (shed_furniture.lua fits the shed's things in it): the corner posts' inner faces, the floor's
-- height in the world, and the door's gap in the front (+z) wall, x from the middle.
local inside
if synty and shared.balance.shed then
  local SH = shared.balance.shed
  inside = { min = Vec(-SH.width / 2 + SH.post, 0, -SH.depth / 2 + SH.post), max = Vec(SH.width / 2 - SH.post, 0, SH.depth / 2 - SH.post),
             floor = site.hut.y + y0, door = { SH.door.left * (cutScale and cutScale.x or 1), SH.door.right * (cutScale and cutScale.x or 1) } }
else
  inside = { min = Vec(-W / 2 + HUT.post, 0, -D / 2 + HUT.post), max = Vec(W / 2 - HUT.post, 0, D / 2 - HUT.post),
             floor = site.hut.y + y0, door = { door[1], door[2] } }
end
shared.hut = { id = hutId, pos = hutPos, parts = #parts, size = Vec(W, H, D), nails = nails, inside = inside, centre = site.hut }
-- The same hut again elsewhere (town.lua builds the town's huts from these parts).
shared.hutParts = parts
-- What each part is made of and where it stood, so a hit knows wood from steel (tools.lua; the
-- engine doesn't say yet which material a breakable's piece is: request E4 in TASKS.md).
shared.structures = shared.structures or {}
shared.structures.hut = { id = hutId, origin = hutPos, parts = parts }
-- G906: the editor moved the hut into the scene: this script's own hooks follow the scene's copy (00_handover.lua swaps
-- the shared ids)
hook.Add("BreakableHandover", "hut.id", function(from, to)
  if from and to and from[1] == hutId and to[1] then hutId = to[1] end
end)
print(("hut.lua: the wooden hut stands (%d parts, %d pieces, %d nails)"):format(#parts, breakable.pieces(hutId), #nails))

-- The hut stands WHOLE at the start (Kees 15 Dec 23:16: "the hut spawns broken ... I want the hut to be completely
-- whole"). Three guards [theory, untested]: (1) nothing of the meteor's wreck lies in its footprint (the wreck's loose
-- pieces there are taken away once it is down: MeteorDown below); (2) it is held asleep for B.shed.holdAsleep s, a piece
-- nudged awake put straight back, as meteor_house.lua holds its wreck; (3) the roof-falls check (next) waits for the
-- first real break, so a pin that misses at the start can't drop the roof by itself. KHY_OPTION_HUT_WHOLE=0: before.
local WHOLE = khy.option("hut_whole") ~= "0"
local startPieces = breakable.pieces(hutId)
shared.hut.startPieces = startPieces
if WHOLE then
  local holdS = (shared.balance.shed and shared.balance.shed.holdAsleep) or 3
  local holdUntil = khy.time() + holdS
  breakable.sleep(hutId)
  hook.Add("Think", "hut.holdWhole", function()
    if khy.time() > holdUntil or breakable.pieces(hutId) > startPieces then hook.Remove("Think", "hut.holdWhole") return end
    breakable.sleep(hutId)
  end)
  -- the hut's footprint (+ 0.6 m): loose pieces of anything else there are taken away when the wreck is down
  local function clearFootprint()
    if not (carry and carry.inside and carry.take) then return 0 end
    local half = Vec(W / 2 + 0.6, 0, D / 2 + 0.6)
    if shared.balance.shed and synty then half = Vec(shared.balance.shed.width / 2 + 0.6, 0, shared.balance.shed.depth / 2 + 0.6) end
    local lo, hi = site.hut - half + Vec(0, -0.5, 0), site.hut + half + Vec(0, 4, 0)
    local n = 0
    for _, it in ipairs(carry.inside(lo, hi) or {}) do
      if it.object ~= hutId and it.body then carry.take(it.body); n = n + 1 end
    end
    if n > 0 then print(("hut.lua: %d loose pieces taken out of the hut's footprint"):format(n)) end
    return n
  end
  shared.hut.clearFootprint = clearFootprint
  clearFootprint()
  hook.Add("MeteorDown", "hut.clearFootprint", function() clearFootprint() end)
end

-- A roof strip rests on the wall tops and posts under it (building.lua part.restsOn): a pin on each says when it has
-- gone. A strip lets go of the rest and falls (breakable.release) once fewer than B.building.roofHolds of its own
-- supports stand, and the whole roof does once fewer than that share of all of them stand: two posts left at the
-- corners don't hold a roof up (BUILD's n76 film, 5 Dec).
do
  local Bd = shared.balance.building or {}
  local strips, pinOf, all, walls, upper = {}, {}, {}, {}, {}
  for i, p in ipairs(parts) do
    if p.upper or (p.restsOn and #p.restsOn > 0) then upper[#upper + 1] = i end
    if p.wall and breakable.pin then
      local pin = breakable.pin(hutPos + p.pos, Vec(0, 1, 0), 0.05)
      if pin then walls[#walls + 1] = pin end
    end
  end
  for i, p in ipairs(parts) do
    if p.restsOn and #p.restsOn > 0 and breakable.pin and breakable.release then
      local under = {}
      for _, j in ipairs(p.restsOn) do
        if pinOf[j] == nil and parts[j] then
          pinOf[j] = breakable.pin(hutPos + parts[j].pos, Vec(0, 1, 0), 0.05) or false
          if pinOf[j] then all[#all + 1] = j end
        end
        if pinOf[j] then under[#under + 1] = j end
      end
      if #under > 0 then strips[#strips + 1] = { part = i, under = under } end
    end
  end
  local due = 0
  local function stands(j)
    local _, _, loose, gone = breakable.pinned(pinOf[j])
    return not loose and not gone
  end
  local function standingWalls()
    local n = 0
    for _, pin in ipairs(walls) do
      local _, _, loose, gone = breakable.pinned(pin)
      if not loose and not gone then n = n + 1 end
    end
    return n
  end
  shared.hutWallsStanding = function() return standingWalls(), #walls end -- tests/hanging_pieces.lua
  if #strips > 0 then
    hook.Add("Think", "hut.roofHolds", function()
      if khy.time() < due then return end
      if WHOLE and breakable.pieces(hutId) <= startPieces then due = khy.time() + 0.2; return end -- nothing broken yet
      due = khy.time() + 0.2
      local share = Bd.roofHolds or 0.5
      local wallsUp = standingWalls()
      if #walls > 0 and wallsUp < (Bd.wallsHold or 0.35) * #walls then
        -- the walls are mostly gone: the gables and every roof strip come down
        for _, i in ipairs(upper) do breakable.release(hutId, i) end
        print(("hut.lua: the gables and the roof come down: %d of the %d parts under the eaves stand"):format(wallsUp, #walls))
        hook.Remove("Think", "hut.roofHolds")
        for _, j in ipairs(all) do breakable.unpin(pinOf[j]) end
        for _, pin in ipairs(walls) do breakable.unpin(pin) end
        shared.hutWallsStanding = nil
        return
      end
      local up = 0
      for _, j in ipairs(all) do if stands(j) then up = up + 1 end end
      local whole = up < share * #all
      for k = #strips, 1, -1 do
        local st = strips[k]
        local n = 0
        for _, j in ipairs(st.under) do if stands(j) then n = n + 1 end end
        if whole or n < share * #st.under then
          breakable.release(hutId, st.part)
          print(("hut.lua: roof strip %d falls: %d of the %d tops and posts under it stand (%d of %d under the roof)"):format(
            st.part, n, #st.under, up, #all))
          table.remove(strips, k)
        end
      end
    end)
  end
end

hook.Add("Break", "hut.broke", function(id)
  if id == hutId then hook.Run("HutBroke", breakable.pieces(id)) end
end)
