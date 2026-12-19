-- meteor_house.lua: the lived-in house next to the shed that "a meteorite came down on" (Kees 2026-11-30, KD tutorial):
-- a whole Synty house from the POLYGON_Town modular kit (outer walls with windows and a front door, inner walls, floors,
-- ceilings, the roof) with its furniture, fully breakable piece by piece, then smashed at the start by simulating a big
-- hard ball coming in low through its side wall (Kees 2026-11-30 22:02), frozen as found: broken parts, debris,
-- scorch marks round the hole (burn.lua then sets the wreck burning a while), and no rock (it is
-- gone). Needs the POLYGON_Town pack (it replaced wreck.lua's hand-made brick house, 2026-11-30).
--
-- Every module is placed as Synty's kit places it: each model keeps its own pivot (its bounds in its own space), so a
-- wall's module goes at the grid point (2.5 m) where the wall starts, turned to run along that wall (khy part.model:
-- the module is drawn as itself and its pieces show its own triangles).
--
-- Level: the wreck_house entity places it (its pos; yaw not used yet). KHY_OPTION_METEOR=off: the house whole, no ball.
-- shared.meteorHouse = { id, pos, parts, furniture = { ids }, smashed = true/false, layout (the parts), placed (the
-- furniture: name, room, pos, size, quarter), rooms (rooms.fit's), size, door (the front door's x) }

if not breakable or not breakable.structure then return end
local B = shared.balance
B.meteorHouse = B.meteorHouse or {
  kit = "POLYGON_Town/SM_Bld_House_",
  props = "POLYGON_Town/SM_Prop_",
  grid = 2.5,          -- m, the kit's module
  -- Kees 2026-12-06: "make the house bigger, wider, otherwise things will not fit": 6 modules across (15 x 5 m), three
  -- rooms of 2 modules each (living room, kitchen and dining, bedroom). Kees 2026-12-06 10:25 ("not just longer ...
  -- wider and thicker", room to walk round everything): 3 modules deep, 15 x 7.5 m, rooms 5 x 7.5 m. The roof's
  -- slopes run on past the kit's eave module up to the ridge over the middle (the same module again, cut).
  cols = 6, rows = 3,  -- modules across (x) and deep (z): 15 x 7.5 m
  roomModules = 2,     -- modules per room, across
  -- the size the walls break into, m (Kees 2026-11-30: a small brick showed 50 kg, should be about 5). Every piece
  -- weighs its volume x its material (brick 1900 kg/m3): a 0.4 m piece of the 0.2 m wall is a lump of about 20 bricks,
  -- 30 to 90 kg; a hit cuts brick-sized ones (2 to 5 kg) where it lands. Smaller than 0.4 made 500+ bodies at 3 fps
  -- (0.2) or a wall the ball bounced off (0.35).
  wallChunk = 0.4,
  frontDoor = "open",  -- "open": the doorway stands open (its door leaf left out); "shut": the door in it, breakable
  -- x the weight its bonds carry before giving (stress solver only; a hit's breaking is the materials' hit_strength).
  -- 1 left the house crumbling with nothing touching it (Kees 2026-12-06 12:56; tests/house_settle.lua without the
  -- meteorite: 14 loose pieces at f60, 321 at f1200, the inside's plasterboard and its mixed-material joins giving)
  sturdiness = 3,       -- only without the engine's joints (an older build): with them the house is built at 1 (joints below)
  insertHold = 0.4,    -- m^2 of bond between a window or door and its wall
  -- How the house is held together (Kees 2026-12-06 19:22, GDD section 10): the joint type between two materials where
  -- they touch, from the engine's joint library (joints.json, editor Level > Joint types). Each adds its strength to
  -- the bond and lets go by its own motion (nails pulled, screws twisted, plaster and mortar pried or cut). Once these
  -- are on, sturdiness goes back to 1 (only without the engine's joints: older builds). The slab is its own structure
  -- (the house's bottom parts are anchored to it): no joints across the two. Key: the two materials, in either order, "a|b".
  joints = {
    ["timber|timber"] = { "nail" },              -- studs to their plates
    ["plasterboard|timber"] = { "screw", "plaster" }, ["drywall|timber"] = { "screw", "plaster" },
    ["plasterboard|plasterboard"] = { "plaster" }, ["drywall|drywall"] = { "plaster" }, -- taped and filled seams
    ["brick|brick"] = { "mortar" }, ["brick|steel"] = { "mortar" }, ["steel|timber"] = { "bracket" }, -- courses, the lintel on its bearing
    ["brick|timber"] = { "nail" },               -- wall ties
    ["brick|frame"] = { "screw" }, ["brick|pane"] = { "screw" }, ["frame|timber"] = { "screw" },
    ["plasterboard|steel"] = { "screw", "plaster" }, ["plasterboard|roofing"] = { "screw" }, ["drywall|roofing"] = { "screw" },
    ["plasterboard|drywall"] = { "plaster" }, ["brick|plasterboard"] = { "plaster" }, ["brick|drywall"] = { "plaster" }, -- dot and dab
    ["pane|plasterboard"] = { "plaster" }, ["pane|timber"] = { "screw" }, ["pane|steel"] = { "screw" },
    ["*"] = { "screw" },                         -- any other two that touch (door leaves, trims)
    ["roofing|roofing"] = { "nail" }, ["brick|roofing"] = { "bracket" }, ["roofing|timber"] = { "nail" },
  },
  -- m between point joints along a touch (a 2.9 m stud gets ~10 nails into its plate run; a board ~10 screws a stud)
  jointSpacing = { nail = 0.3, screw = 0.3, bracket = 1.2, rebar = 0.6 },
  -- The walls' layers (Kees 2026-12-06), m: the height they stand to, plasterboard thickness (12.5 mm real; 0.05 is the
  -- smallest the breakables cut), the studs (wide along the wall, deep through it, every so far, the plates top and
  -- bottom), the steel lintel's height over an opening and how far it bears on the wall past the studs, the in-between
  -- walls' whole depth. Models: a stud and a beam drawn in their boxes when the packs are there (plain boxes without).
  layers = { height = 2.9, board = 0.05, stud = 0.06, studDepth = 0.05, studEvery = 0.625, plate = 0.05, lintel = 0.15,
             bearing = 0.15, innerDepth = 0.2, studChunk = 0.7,
             studModel = "POLYGON_Construction/SM_Prop_Plank_01", beamModel = "POLYGON_Construction/SM_Prop_Beam_01" },
  -- plasterboard: 12.5 mm board at 700 kg/m3 spread over the 0.05 m layer (175), weak; timber studs: softwood
  plasterboard = { like = "concrete", label = "Plasterboard", density = 175, compression = 3, tension = 0.4, shear = 0.6, hit_strength = 200, color = { 0.93, 0.92, 0.89 } },
  timber = { like = "wood", label = "Timber stud", density = 450 },
  -- plasterboard: light, weak, crumbles (like concrete, a fifth of its strength; ESTIMATES by feel)
  drywall = { like = "concrete", label = "Drywall", density = 700, compression = 4, tension = 0.5, shear = 0.8, hit_strength = 250, color = { 0.92, 0.91, 0.88 } },
  furnitureGap = 0.25, -- m kept clear of the walls' faces (and the windows' frames, 0.14 m into the room)
  tight = 0.005,       -- m at least, for a piece that only just fits across its room (under overlapAllowed)
  doorClear = 0.9,     -- m of floor kept clear either side of an inner wall's door
  innerChunk = 0.5,    -- m, the inner walls and ceilings (0.5 x 0.5 x 0.2 m of drywall: 35 kg)
  roofChunk = 0.7,     -- m, the roof (0.7 x 0.7 m of it: 32 kg)
  -- The roof is a slab along each slope (`thick` m), not its model's whole box (that was 8 t of solid wood a module):
  -- boards, battens and tiles over that thickness weigh about 66 kg/m^2 (ESTIMATE: tiled roofs 50-80 kg/m^2).
  roof = { thick = 0.22 },
  roofing = { like = "wood", label = "Roofing", density = 300 },
  -- Windows and doors: their box is far bigger than the frame and glass in it (a window's is 1.2 m^3), so they get a
  -- frame material light enough that a window or door weighs what a real one does (40-50 kg).
  frame = { like = "wood", label = "Window frame", density = 40 },
  -- A window is mostly glass in a thin frame: it shatters out of its hole (Kees 2026-12-06: a broken window has to
  -- come out, not stay stuck in the wall). Light as a real one (a 1.2 x 2 m double-glazed window ~45 kg in its box).
  pane = { like = "glass", label = "Window", density = 40 },
  -- The glass (Kees 2026-12-07 01:37: "make the glass look like glass ... some glass has layers to them in the
  -- Netherlands"): Dutch windows are double glazed (HR++: two 4-6 mm panes round a 12-16 mm gap; ESTIMATE from
  -- glazier listings). Each pane is its own sheet of `glassMaterial`, in a structure of its own so it draws
  -- see-through (a structure shows as glass only when all of it is glass); `chunk`: m, what a pane shatters into.
  -- G331: the baked wreck, loaded instead of the strike (none there: the strike runs). It holds the Synty furniture's
  -- triangles, so it is paid art: it lives in assets/ (never in git or a bundle; the art install brings it). PC n92:
  -- 17 breakables, 538 bodies in 80 ms against about 6 s for the strike.
  baked = "assets/baked/house_aftermath.json",
  -- Without that file (a build missing the art's bake, Kees 2026-12-07 phone: "the house should already be charred ...
  -- that meteorite should not be there") the strike runs behind a cover: a dark screen with `text` until it has
  -- settled and frozen, so the wreck is the first thing you see. false: watch the strike.
  cover = { text = "Getting the site ready..." },
  glazing = { panes = 2, thick = 0.006, gap = 0.016, chunk = 0.25 },
  glassMaterial = "window_glass",
  window_glass = { like = "glass", label = "Window glass", color = { 0.93, 0.96, 0.95 } },
  paneChunk = 0,       -- m, what a window breaks into: 0 = it stays one piece, the Synty window (Kees 2026-12-06 12:56: not "squares going out")
  -- Furniture is a box round its model too, mostly air: a wardrobe's is 1.2 m^3 (720 kg as solid wood, 60-100 real).
  -- These make a couch about 95 kg, a wardrobe 70, a fridge 80, a chair 10 (ESTIMATES from shop listings).
  furniture = { like = "wood", label = "Furniture", density = 60 },
  -- (white where it breaks, like the fridge: dark steel showed as black triangles on it)
  appliance = { like = "sheet_steel", label = "Appliance", density = 90, color = { 0.9, 0.9, 0.88 } },
  -- The meteorite (Kees 2026-11-30 18:17: "a cannonball's size with a meteorite's force": it goes through the house,
  -- burns what is in its way and ends up inside; the 90 t ball bounced off the roof). It is driven along its line, not
  -- left to physics: from `from` m away at `speed` m/s down to the floor inside (`x`, `z`: shares of the width and
  -- depth from the middle), a crush every `step` m of the way (`reach` m round it, `crush` N s, pieces pushed `push`
  -- m/s), so it cuts the same tunnel at any frame rate. Then the wreck settles `settle` s, the stone is taken away and
  -- the wreck is put to sleep and held asleep `hold` s. `wait`: s after the house is built (it takes hits after 1 s).
  -- Kees 2026-11-30 22:02 ("the meteorite falling right in the side of the house and charring part of the house"):
  -- it comes in low (`approach`: the way back up its line, x across, y up, z deep) through the side wall and ends on
  -- the floor inside near that wall (x, z).
  -- Kees 2026-12-06: "make a big round rock, make it fall ... aim the meteorite on top of the house so that the roof
  -- caves in": a 2.4 m rock from high up and steep (approach mostly up), through the roof into the living room; it
  -- stays lying in its crater (keep), half sunk into the floor (sink: share of its radius under the floor).
  -- 7.5 m across: half the 15 m house (Kees 2026-12-06 11:56 "like half of the house"; 5.2 m read as a third on the
  -- PC film n87). reach: the crush along its way, the same share of it as before (2.0 of 2.6).
  ball = { radius = 3.75, from = 45,
           speed = 50, x = -0.3, z = 0.05, approach = Vec(-0.3, 1, 0.15), keep = false, sink = 0.35, -- keep: the rock stays in its crater (G331, Kees n89: none)
           step = 0.5, reach = 2.9, crush = 160000, push = 6,
           wait = 0, settle = 4.0, hold = 3, density = 8000, -- wait 0: it comes down at once (G331: the wreck is the start)
           -- K5 (Kees 2026-12-03: "the meteorite strike should be half the size of the house"): where it ends, one
           -- impact bursts a ball `share` x the house's width in radius (0.32 of 15 m: 4.8 m, a 9.6 m wide wreck, half
           -- the house), `crush` N s, the pieces thrown `push` m/s.
           -- share 0.38 with the bigger rock (5.7 m: a wreck 11.4 m wide, the rock's 7.5 m plus the roof round it)
           impact = { share = 0.38, crush = 240000, push = 2 } }, -- push 2: the wreck falls in on itself, no pile thrown out front (LIST 6 Dec)
  -- wall: burn marks round the hole it made in the side wall; wallFire: a fire (burn.lua) at the foot of that wall,
  -- outside, so the side of the house is seen burning (radius m, spots flames)
  scorch = { count = 9, radius = 2.6, wall = 7, wallFire = { radius = 1.1, spots = 3 } },
  -- The bake (Kees 2026-12-08 22:53: "run a scene for yourself that is only that house ... make the meteorite strike the
  -- house, see how far the burning goes, and then ... save that scene with the pieces ... drop it into the tutorial
  -- level"): KHY_OPTION_BAKE_WRECK=1 runs the strike, sets the wreck burning (burn.lua's flames) and spreads the char
  -- from where it landed: `start` m round it at once (the rock's burst blew the middle out: 5.7 m), growing evenly to
  -- `reach` m by the time the flames are out (B.burn.seconds + fade), each piece up to `amount` (0..1, charcoal). Then
  -- it is put to sleep and saved to H.baked, char and all. The game itself never burns: it loads that file (no
  -- meteorite, no fire). `quick`: s the fire stands in a quick bake (KHY_OPTION_BAKE_QUICK=1, cloud tests).
  bakeFire = { start = 4.0, reach = 10.0, amount = 0.95, every = 0.5, quick = 6, outBy = 30 },
  -- the triangle under each end of the roof: from the wall's top (base) to under the ridge (top) in rows this high;
  -- the roof's underside is at `eave` over the wall and rises `slope` m per m in (POLYGON_Town's angled roof)
  verge = { width = 0.28, thick = 0.22 },
  gable = { base = 2.9, top = 4.3, row = 0.2, eave = 3.12, slope = 0.549, strip = 0.24 },
}
local H = B.meteorHouse

local function placeOf()
  local pos = Vec(8, 0, -8)
  for _, e in ipairs((shared.level or {}).entities or {}) do
    if e.class == "wreck_house" then pos = e.pos end
  end
  return pos
end

function shared.meteorHouseParts()
  local cache = {}
  local function model(name)
    if cache[name] == nil then cache[name] = models.load(name) or false end
    return cache[name] or nil
  end
  local parts = {}
  local X, Y, Z = Vec(1, 0, 0), Vec(0, 1, 0), Vec(0, 0, 1)
  local function cross(a, b) return Vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) end
  -- A module at the kit's grid point `origin`, its own x along `right` (its y stays up): its box is its bounds.
  local g = H.grid
  local function place(name, origin, right, material, chunk, extra)
    local m = model(H.kit .. name) or model(name)
    if not m then return nil, name end
    local lo, hi = models.bounds(m)
    local fwd = cross(right, Y)
    -- Some modules sit a whole module along their own x (the window wall is at 2.5..5): back to the grid point.
    local shift = lo.x >= g - 0.01 and math.floor(lo.x / g + 0.01) * g or 0
    local c = (lo + hi) * 0.5 - Vec(shift, 0, 0)
    if khy.option("house_debug") == "1" then
      print(("part %d %s lo (%.2f %.2f %.2f) hi (%.2f %.2f %.2f) at (%.2f %.2f %.2f) right (%.0f %.0f %.0f)"):format(#parts + 1, name,
        lo.x, lo.y, lo.z, hi.x, hi.y, hi.z, origin.x, origin.y, origin.z, right.x, right.y, right.z))
    end
    local p = { pos = origin + right * c.x + Y * c.y + fwd * c.z, size = Vec(math.max(hi.x - lo.x, 0.05), math.max(hi.y - lo.y, 0.05),
                math.max(hi.z - lo.z, 0.05)), right = right, up = Y, material = material, chunk = chunk or 0, model = m }
    for k, v in pairs(extra or {}) do p[k] = v end
    parts[#parts + 1] = p
    return #parts
  end
  local w, d = H.cols * H.grid, H.rows * H.grid
  local hx, hz = w / 2, d / 2
  local missing = {}
  local function need(id, name) if not id then missing[#missing + 1] = name end return id end
  -- Outer walls, going round: front (+z) left to right, right side front to back, back right to left, left back to front.
  -- front: windows, the front door in the middle room's first module; back: a window in every room, plain between
  local Wn, Pl, Dr = "ExteriorWall_GroundFloor_Window_01", "ExteriorWall_GroundFloor_01", "ExteriorWall_GroundFloor_Door_01"
  local front, back = {}, {}
  local doorAt = math.floor(H.cols / 2) + 1
  for i = 1, H.cols do
    front[i] = i == doorAt and Dr or Wn
    back[i] = (i % 2 == 1) and Wn or Pl
  end
  local side = {} -- the ends: a window in the middle module(s), plain at the corners
  for j = 1, H.rows do side[j] = (j == 1 or j == H.rows) and H.rows > 2 and Pl or Wn end
  -- Kees 2026-12-06 ("build it layer by layer ... walls, in-between walls, fake walls, steel beams ... like a real wooden
  -- house"): each outer wall module is three layers, inside out: plasterboard (L.board m, the model's inner face cut to
  -- it), a timber stud frame (plates top and bottom, a stud every L.studEvery m, studs either side of a window or door,
  -- a sill under a window, a steel lintel over each opening), and the brick leaf (the model's outer face cut to it).
  -- The leaf and the board go round the opening in four pieces, so nothing overlaps the window or door: it was one
  -- solid box over the opening before, whose pieces drew the window's triangles again when the window broke (the
  -- "duplicate window", Kees 2026-12-06). Layers bond where their faces touch: board to studs, studs to leaf.
  local L = H.layers
  local openings = { -- the hole in a module (m along it, m up), from its window's or door's own bounds
    ExteriorWall_GroundFloor_Window_01 = { insert = "Window_01" },
    ExteriorWall_GroundFloor_Door_01 = { insert = "Door_01", floor = true },
  }
  for _, op in pairs(openings) do
    local m = model(H.kit .. op.insert)
    if m then
      local lo, hi = models.bounds(m)
      op.s0, op.s1, op.y0, op.y1 = lo.x, hi.x, op.floor and 0 or lo.y, hi.y
    end
  end
  -- A box in a module's own frame (s along it, y up, t from its inside face out), the module's model cut to it.
  local function cutBox(m, o, dir, s0, s1, y0, y1, t0, t1, material, chunk, extra)
    local fwd = cross(dir, Y)
    local p = { pos = o + dir * ((s0 + s1) / 2) + Y * ((y0 + y1) / 2) + fwd * ((t0 + t1) / 2),
                size = Vec(s1 - s0, y1 - y0, t1 - t0), right = dir, up = Y, material = material, chunk = chunk or 0 }
    if m then
      local lo, hi = models.bounds(m)
      local shift = lo.x >= g - 0.01 and math.floor(lo.x / g + 0.01) * g or 0
      local c = (lo + hi) * 0.5 - Vec(shift, 0, 0)
      p.model, p.cut = m, { pos = o + dir * c.x + Y * c.y + fwd * c.z, right = dir, up = Y }
    end
    for k, v in pairs(extra or {}) do p[k] = v end
    parts[#parts + 1] = p
    return #parts
  end
  -- Round a hole: the pieces of a sheet (s 0..g, y 0..top) that leave the opening op free (no op: one piece).
  local function around(op, top, fn)
    if not op then fn(0, g, 0, top, true) return end
    fn(0, op.s0, 0, top, true)
    fn(op.s1, g, 0, top, true)
    if op.y0 > 0.05 then fn(op.s0, op.s1, 0, op.y0, true) end
    fn(op.s0, op.s1, op.y1, top, false)
  end
  -- The stud frame between t0 and t1 (plates, studs, a sill and a steel lintel round op), anchored at the bottom.
  local studModel = L.studModel and model(L.studModel) or nil
  local beamModel = L.beamModel and model(L.beamModel) or nil
  local function frame(o, dir, op, t0, t1)
    local top, pl, sw = L.height, L.plate, L.stud
    local function stud(s0, s1, y0, y1, grain, mat, mdl, ch)
      if s1 - s0 < 0.05 or y1 - y0 < 0.05 then return end
      local fwd = cross(dir, Y)
      local p = { pos = o + dir * ((s0 + s1) / 2) + Y * ((y0 + y1) / 2) + fwd * ((t0 + t1) / 2), size = Vec(s1 - s0, y1 - y0, t1 - t0),
                  right = dir, up = Y, material = mat or "timber", chunk = ch or L.studChunk, grain = grain, anchor = y0 < 0.01 }
      if mdl or studModel then p.model = mdl or studModel end
      parts[#parts + 1] = p
    end
    if op and op.floor then -- a door: the bottom plate stops at it
      stud(0, op.s0, 0, pl, "x"); stud(op.s1, g, 0, pl, "x")
    else
      stud(0, g, 0, pl, "x")
    end
    stud(0, g, top - pl, top, "x")
    local cuts = {}
    if op then
      local lintelTop = math.min(op.y1 + L.lintel, top - pl)
      stud(op.s0 - sw, op.s0, pl, op.y1, "y") -- the studs either side of it, up to the lintel
      stud(op.s1, op.s1 + sw, pl, op.y1, "y")
      stud(op.s0 - sw - L.bearing, op.s1 + sw + L.bearing, op.y1, lintelTop, "x", "steel", beamModel, 0) -- the steel lintel
      if not op.floor then stud(op.s0, op.s1, op.y0 - pl, op.y0, "x") end -- the sill
      cuts = { { op.s0 - sw - L.bearing, op.s1 + sw + L.bearing } }
    end
    for s = L.studEvery / 2, g - 0.01, L.studEvery do
      local a, b = s - sw / 2, s + sw / 2
      local clear = true
      for _, c in ipairs(cuts) do if b > c[1] - 0.05 and a < c[2] + 0.05 then clear = false end end
      if clear then stud(a, b, pl, top - pl, "y") end
    end
  end
  -- A window (Kees 2026-12-07 01:37: "the windows look horrible, blue blocks, not even in the wall; make the glass look
  -- like glass, with layers like Dutch insulated glass; use the Synty windows, transparent, no duplicate when it
  -- breaks"): the Synty window's frame as four bars round its glass (the model cut to each bar, so its glass triangles
  -- are never drawn), and the glass as its own see-through panes (shared.meteorHouseParts' third result, built as a
  -- structure of their own after the house: a structure is drawn see-through only when it is glass). H.glazing: how
  -- many panes, how thick, the gap between them. The glass sits in the frame's middle, in the wall.
  local glazing, windows = {}, {}
  local function windowInsert(name, o, dir)
    local m = model(H.kit .. name)
    if not m then return nil end
    local lo, hi = models.bounds(m)
    local fwd = cross(dir, Y)
    local c = (lo + hi) * 0.5
    -- the glass: the window's thinnest big island (its pane), else the middle 70 % of the window
    local gx0, gx1, gy0, gy1 = lo.x + (hi.x - lo.x) * 0.15, hi.x - (hi.x - lo.x) * 0.15, lo.y + (hi.y - lo.y) * 0.15, hi.y - (hi.y - lo.y) * 0.15
    local gz = c.z
    if models.islands then
      local best, bestArea = nil, 0
      for _, isl in ipairs(models.islands(m) or {}) do
        local sz = isl.size
        local area = sz.x * sz.y
        if sz.z < 0.03 and area > bestArea and area > 0.15 then best, bestArea = isl, area end
      end
      if best then
        -- (an island's size is along its own axes: the bigger side goes up the window's taller way, kept inside it)
        local a, b = math.max(best.size.x, best.size.y), math.min(best.size.x, best.size.y)
        local tall = (hi.y - lo.y) >= (hi.x - lo.x)
        local wg, hg = tall and b or a, tall and a or b
        wg = math.min(wg, hi.x - lo.x - 0.06)
        hg = math.min(hg, hi.y - lo.y - 0.06)
        local cx = math.max(lo.x + 0.03 + wg / 2, math.min(hi.x - 0.03 - wg / 2, best.pos.x))
        local cy = math.max(lo.y + 0.03 + hg / 2, math.min(hi.y - 0.03 - hg / 2, best.pos.y))
        gx0, gx1, gy0, gy1, gz = cx - wg / 2, cx + wg / 2, cy - hg / 2, cy + hg / 2, best.pos.z
      end
    end
    local function bar(x0, x1, y0, y1)
      if x1 - x0 < 0.02 or y1 - y0 < 0.02 then return end
      local bc = Vec((x0 + x1) / 2, (y0 + y1) / 2, c.z)
      parts[#parts + 1] = { pos = o + dir * bc.x + Y * bc.y + fwd * bc.z, size = Vec(x1 - x0, y1 - y0, math.max(hi.z - lo.z, 0.05)),
        right = dir, up = Y, material = "frame", chunk = 0, model = m, cut = { pos = o + dir * c.x + Y * c.y + fwd * c.z, right = dir, up = Y } }
    end
    -- G688 (BUILD 7686a7b72 hanging_pieces: two 1.41 kg rails over the glass stayed 1.5 m up, 6 s after the hold): the
    -- rail over the glass sat between the two sides, exactly as wide as the gap, so once loose it stayed wedged there in
    -- the air. Now the rails under and over the glass run the window's whole width (the sides stand between them, as a
    -- real frame's head and sill), so a loose top rail lies on the sides' tops; and their ends stop END short of the
    -- hole's edges, so with the sides gone it falls through instead of jamming between the walls. (Their bonds: their
    -- faces under and over still touch the sides, the sill and the lintel.)
    local END = 0.004
    local first = #parts + 1
    bar(lo.x, gx0, gy0, gy1); bar(gx1, hi.x, gy0, gy1)                 -- the sides, beside the glass only
    bar(lo.x + END, hi.x - END, lo.y, gy0); bar(lo.x + END, hi.x - END, gy1, hi.y) -- under and over the glass, full width
    local G = H.glazing or {}
    local n, thick, gap = G.panes or 2, G.thick or 0.006, G.gap or 0.016
    local span = n * thick + (n - 1) * gap
    -- G298 r5 / G688 (BUILD a00c71acb hanging_pieces: a loose 1.41 kg rail of a window still 1.58 m up 6 s after the
    -- hold, nothing under it within 0.3 m): the glass is anchored where it was built (it stays in its hole until hit),
    -- and the rail over it, loose once the wall round it is down, lies on the glass's top edge. Each window keeps which
    -- house parts are its frame and which glass parts are its panes: once a bar of its frame comes loose, its glass
    -- is let go too (the Think hook after the glass is built), so the two come down together.
    local win = { bars = {}, glass = {}, pos = o + dir * c.x + Y * c.y + fwd * c.z,
                  half = Vec(math.abs(dir.x) * (hi.x - lo.x) + math.abs(fwd.x) * (hi.z - lo.z), hi.y - lo.y,
                             math.abs(dir.z) * (hi.x - lo.x) + math.abs(fwd.z) * (hi.z - lo.z)) * 0.5 }
    for k = first, #parts do win.bars[k] = true end
    windows[#windows + 1] = win
    for k = 1, n do
      local t = gz - span / 2 + thick / 2 + (k - 1) * (thick + gap)
      glazing[#glazing + 1] = { pos = o + dir * ((gx0 + gx1) / 2) + Y * ((gy0 + gy1) / 2) + fwd * t,
        size = Vec(gx1 - gx0 - 0.004, gy1 - gy0 - 0.004, thick), right = dir, up = Y, material = H.glassMaterial or "glass",
        chunk = G.chunk or 0.25, anchor = true }
      win.glass[#win.glass + 1] = #glazing
    end
    return #parts
  end
  local function wallRun(list, start, dir)
    for i, name in ipairs(list) do
      local o = start + dir * ((i - 1) * g)
      local m = model(H.kit .. name)
      if not m then missing[#missing + 1] = name
      elseif not L then
        need(place(name, o, dir, "brick", H.wallChunk, { anchor = true }), name)
      else
        local op = openings[name]
        if op and not op.s0 then op = nil end
        around(op, L.height, function(s0, s1, y0, y1, ground) -- the plasterboard inside
          if s1 - s0 >= 0.05 and y1 - y0 >= 0.05 then cutBox(m, o, dir, s0, s1, y0, y1, -0.005, L.board, "plasterboard", H.innerChunk) end
        end)
        frame(o, dir, op, L.board, L.board + L.studDepth)
        around(op, L.height, function(s0, s1, y0, y1, ground) -- the brick leaf outside
          if s1 - s0 >= 0.05 and y1 - y0 >= 0.05 then
            cutBox(m, o, dir, s0, s1, y0, y1, L.board + L.studDepth, 0.205, "brick", H.wallChunk, { anchor = ground and y0 < 0.01 })
          end
        end)
      end
      -- the window or door in its opening (its box is its own bounds: in the hole, touching what is round it)
      -- (the front door: its leaf left out, H.frontDoor "open": you walk in, Kees 2026-12-06 10:25)
      if m and openings[name] and khy.option("house_inserts") ~= "off" and not (openings[name].floor and H.frontDoor == "open") then
        local door = openings[name].floor
        if door then need(place(openings[name].insert, o, dir, "frame", 0.4), openings[name].insert)
        else need(windowInsert(openings[name].insert, o, dir), openings[name].insert) end
      end
    end
  end
  wallRun(front, Vec(-hx, 0, hz), X)
  wallRun(side, Vec(hx, 0, hz), Z * -1)
  wallRun(back, Vec(hx, 0, -hz), X * -1)
  wallRun(side, Vec(-hx, 0, -hz), Z)
  -- corners (cut at the ground: the kit's modules reach a metre under it, for a house on bare earth)
  for _, c in ipairs({ { Vec(-hx, 0, hz), X }, { Vec(hx, 0, hz), Z * -1 }, { Vec(hx, 0, -hz), X * -1 }, { Vec(-hx, 0, -hz), Z } }) do
    local cm = model(H.kit .. "ExteriorWall_GroundFloor_Corner_01")
    if not cm then missing[#missing + 1] = "corner"
    elseif L then cutBox(cm, c[1], c[2], -0.24, 0, 0, L.height, 0, 0.24, "brick", 0, { anchor = true })
    else need(place("ExteriorWall_GroundFloor_Corner_01", c[1], c[2], "brick", 0, { anchor = true }), "corner") end
  end
  local noRoof = khy.option("house_roof") == "off" -- look in from above (tests)
  -- Floors and ceilings: one tile per module (each tile's own pivot is its corner at the front-left).
  for i = 0, H.cols - 1 do
    for j = 0, H.rows - 1 do
      local o = Vec(-hx + i * g, 0, -hz + (j + 1) * g)
      need(place("Interior_Floor_01", o, X, "wood", 0, { anchor = true }), "floor")
      if not noRoof then need(place("Interior_Ceiling_01", o, X, "drywall", H.innerChunk), "ceiling") end
    end
  end
  -- Inner walls between the rooms (living | kitchen and dining | bedroom), each with a door in front.
  local walls = {}
  for k = H.roomModules, H.cols - 1, H.roomModules do walls[#walls + 1] = -hx + k * g end
  shared.meteorHouseInnerWalls = walls
  -- Each in-between wall: plasterboard both sides (the model's faces cut to them) on a stud frame, a door in the front
  -- module (its opening as the outer door's: the kit's inner door module has no door piece to measure).
  local innerDoor = openings.ExteriorWall_GroundFloor_Door_01
  for _, x in ipairs(walls) do
    for k = 1, H.rows do
      local n = k == 1 and "InteriorWall_Door_01" or "InteriorWall_01"
      local o, dir = Vec(x, 0, hz - (k - 1) * g), Z * -1
      local m = model(H.kit .. n)
      if not m then missing[#missing + 1] = n
      elseif not L then need(place(n, o, dir, "drywall", H.innerChunk), n)
      else
        local op = k == 1 and innerDoor and innerDoor.s0 and innerDoor or nil
        local depth = L.innerDepth
        around(op, L.height, function(s0, s1, y0, y1)
          if s1 - s0 >= 0.05 and y1 - y0 >= 0.05 then
            cutBox(m, o, dir, s0, s1, y0, y1, -0.005, L.board, "plasterboard", H.innerChunk)
            cutBox(m, o, dir, s0, s1, y0, y1, depth - L.board, depth + 0.005, "plasterboard", H.innerChunk)
          end
        end)
        frame(o, dir, op, L.board, depth - L.board)
      end
    end
  end
  -- The roof: a gutter module along each long side, the two slopes meeting over the middle.
  -- Each is a slab H.roof.thick thick along the slope (the model's box corner to corner), the model cut to it.
  local roofModel = model(H.kit .. "Roof_Angled_Gutter_01")
  local function roof(o, r)
    if not roofModel then missing[#missing + 1] = "Roof_Angled_Gutter_01" return end
    local lo, hi = models.bounds(roofModel)
    local c = (lo + hi) * 0.5
    local f = cross(r, Y)
    local rise, run = hi.y - lo.y, hi.z - lo.z
    local slope = (Y * rise - f * run) / math.sqrt(rise * rise + run * run)
    local normal = cross(r, slope)
    if normal.y < 0 then normal = normal * -1 end
    local at = o + r * c.x + Y * c.y + f * c.z
    local len = math.sqrt(rise * rise + run * run)
    parts[#parts + 1] = { pos = at, size = Vec(hi.x - lo.x, H.roof.thick, len), right = r, up = normal,
      material = "roofing", chunk = H.roofChunk, model = roofModel, cut = { pos = at, right = r, up = Y } }
    -- A house deeper than two modules: the slope runs on to the ridge over the middle, the same module moved up its
    -- own slope by a module and cut to what is left (its gutter falls outside the cut).
    local extra = d / 2 - (-lo.z) -- m of run past the eave module's inner edge
    if extra > 0.01 then
      local inward = f * -1
      local rise1 = rise / run
      local L2 = extra * len / run
      local top1 = at + slope * (len / 2)
      parts[#parts + 1] = { pos = top1 + slope * (L2 / 2), size = Vec(hi.x - lo.x, H.roof.thick, L2), right = r, up = normal,
        material = "roofing", chunk = H.roofChunk, model = roofModel,
        cut = { pos = at + inward * (-lo.z) + Y * (rise1 * (-lo.z)), right = r, up = Y } }
    end
  end
  for i = 0, noRoof and -1 or H.cols - 1 do
    roof(Vec(-hx + i * g, 0, hz), X)
    roof(Vec(hx - i * g, 0, -hz), X * -1)
  end
  -- The gable ends: the kit has no gable piece, so the triangle under each end of the roof is filled with rows of
  -- the upper-floor wall's boards, each row as wide as the roof lets it be (cut out of the wall model, so it looks
  -- like the walls below it: what you see is what breaks).
  local upper = model(H.kit .. "ExteriorWall_UpperFloor_01")
  if not upper then missing[#missing + 1] = "ExteriorWall_UpperFloor_01" end
  local G = H.gable
  local function gable(start, dir)
    local fwd = cross(dir, Y)
    local ulo, uhi = models.bounds(upper)
    local uc = (ulo + uhi) * 0.5
    local thick = uhi.z - ulo.z
    local function cutAt(half) return { pos = start + dir * (half * (d / 2) + uc.x) + Y * (uc.y + G.base) + fwd * uc.z, right = dir, up = Y } end
    -- G724 (BUILD 6bf8a6347: "part 374's cut keeps none of its model's 4 triangles ... it draws as a plain box"): one
    -- wall module is g (2.5 m) wide and each half of the gable is d / 2 (3.75 m, the house 7.5 m deep since 6 Dec), so
    -- the boards past the module's end had nothing of it: plain boxes and gaps up by the ridge. Each board is now split
    -- where the modules meet and cut out of the module it lies in (counted from the gable's corner, as the walls
    -- below it are). KHY_OPTION_GABLE_MODULES=off: one module per half, as before.
    local byModule = khy.option("gable_modules") ~= "off"
    local function cutModule(k) return { pos = start + dir * (k * g + uc.x) + Y * (uc.y + G.base) + fwd * uc.z, right = dir, up = Y } end
    -- fn(sa, sb, cut) for each stretch of a..b in one module (the whole of it when off)
    local function eachModule(a, b, half, fn)
      if not byModule then fn(a, b, cutAt(half)) return end
      for k = math.floor(a / g + 0.001), math.ceil(b / g - 0.001) - 1 do
        local sa, sb = math.max(a, k * g), math.min(b, (k + 1) * g)
        if sb - sa >= 0.05 then fn(sa, sb, cutModule(k)) end
      end
    end
    -- under each slope a strip of boards along it (G.strip thick, square to the slope) ...
    local cosA = 1 / math.sqrt(1 + G.slope * G.slope)
    local drop = G.strip / cosA -- how far down the strip's lower edge is under the roof, straight down
    for half = 0, 1 do
      local sgn = half == 0 and 1 or -1
      local along = dir + Y * (G.slope * sgn)
      along = along / along:length()
      local normal = Y - along * along.y
      normal = normal / normal:length()
      -- the roof line over s m along the gable: up from the eave to the ridge in the middle, down again
      eachModule(half * d / 2, (half + 1) * d / 2, half, function(sa, sb, cut)
        local sMid = (sa + sb) / 2
        local yRoof = G.eave + G.slope * math.min(sMid, d - sMid)
        parts[#parts + 1] = { pos = start + dir * sMid + Y * yRoof - normal * (G.strip / 2) + fwd * uc.z,
          size = Vec((sb - sa) / cosA, G.strip, thick), right = along, up = normal, material = "brick", chunk = H.wallChunk,
          model = upper, cut = cut }
      end)
    end
    -- ... and below it rows of boards, each running out to the strip's lower edge (by the row's bottom, so no gap)
    local gTop = G.top + G.slope * (d / 2 - 2 * g / 2) -- (G.top is for a 5 m deep house)
    local rows = math.max(1, math.floor((gTop - G.base) / G.row + 0.5))
    local hr = (gTop - G.base) / rows
    for k = 0, rows - 1 do
      local y0 = G.base + k * hr
      local s0 = math.max(0, (y0 - (G.eave - drop)) / G.slope)
      for half = 0, 1 do
        local a, b = half == 0 and s0 or d / 2, half == 0 and d / 2 or d - s0
        if b - a >= 0.05 then
          eachModule(a, b, half, function(sa, sb, cut)
            parts[#parts + 1] = { pos = start + dir * ((sa + sb) / 2) + Y * (y0 + hr / 2) + fwd * uc.z, size = Vec(sb - sa, hr, thick),
              right = dir, up = Y, material = "brick", chunk = H.wallChunk, model = upper, cut = cut }
          end)
        end
      end
    end
  end
  if upper and not noRoof then
    gable(Vec(hx, 0, hz), Z * -1)
    gable(Vec(-hx, 0, -hz), Z)
  end
  -- The verges: the roof runs on past each gable by a strip of itself (cut out of the next module along), so the
  -- gable's boards sit under it like on a real house, not open to the sky.
  local gutter = model(H.kit .. "Roof_Angled_Gutter_01")
  if gutter and not noRoof then
    local glo, ghi = models.bounds(gutter)
    local gc = (glo + ghi) * 0.5
    local V = H.verge
    local function verge(o, r, atEnd)
      local f = cross(r, Y)
      local shift = atEnd and V.width or -V.width -- the module moved along so its edge lies past the gable
      local xs = atEnd and (g + V.width / 2) or (-V.width / 2)
      local rise, run = ghi.y - glo.y, ghi.z - glo.z
      local slope = (Y * rise - f * run) / math.sqrt(rise * rise + run * run)
      local normal = cross(r, slope)
      if normal.y < 0 then normal = normal * -1 end
      parts[#parts + 1] = { pos = o + r * xs + Y * gc.y + f * gc.z, size = Vec(math.sqrt(rise * rise + run * run), V.thick, V.width),
        right = slope, up = normal, material = "roofing", chunk = H.roofChunk, model = gutter,
        cut = { pos = o + r * (gc.x + shift) + Y * gc.y + f * gc.z, right = r, up = Y } }
    end
    verge(Vec(-hx, 0, hz), X, false)
    verge(Vec(hx - g, 0, hz), X, true)
    verge(Vec(hx, 0, -hz), X * -1, false)
    verge(Vec(-hx + g, 0, -hz), X * -1, true)
  end
  if #missing > 0 then return nil, "missing " .. table.concat(missing, ", ") end
  return parts, nil, glazing, windows
end

-- The furniture: each piece its own breakable (its model fitted to its box), where a family would have it.
local FURNITURE = {
  -- (z spread x1.5 for the 7.5 m deep house, Kees 2026-12-06 10:25) id (UUID), model, x, z (from the house's middle: where it should go; rooms.fit keeps it in the room holding that
  -- spot), material, against a wall. In the order they go in: what stands against the walls before what stands free.
  { "0981c981-013e-40ae-93cd-539d795a6241", "Couch_01", -5.8, -2.1, "furniture", true },
  { "4e284c86-5e56-49b7-b2f8-b20903c41885", "TVCabinet_01", -5.0, 3.0, "furniture", true },
  { "646af3b0-7655-4016-829e-b802976b9f75", "Bookshelf_01", -6.6, 1.5, "furniture", true },
  { "b0768a50-6834-4dc5-ad70-fef8ec691464", "CoffeeTable_01", -5.0, 0.4, "furniture" },
  { "4d29b679-f92b-4b3c-ae2f-7bd7fc796aab", "PotPlant_01", -3.2, -3.2, "plastic" },
  { "cdf085f7-a467-4851-bf7a-7e4ff8598827", "Lamp_01", -3.2, 2.8, "plastic" },
  { "abbf8e5c-373f-40ed-bf60-f9002bc2c79e", "Kitchen_Fridge_01", -1.2, -3.0, "appliance", true },
  { "85ab741f-3970-44c5-94ce-e1ca3d396da1", "Kitchen_Counter_01", 1.2, -3.0, "furniture", true },
  { "a74d7fe2-71e4-4a21-8ef0-341ac000ce11", "DiningTable_01", 0.0, 1.0, "furniture" },
  -- the chairs at the table's long sides (its box is 2.1 x 1.3 m: they stand clear of it, not in it)
  { "ba0b7847-d0be-499b-9da2-293dcff09d1f", "DiningChair_01", 0.0, -0.4, "furniture" },
  { "629e0b13-89a8-4e8d-9708-066c0a3f8201", "DiningChair_01", 0.0, 2.5, "furniture" },
  { "df60b668-5a46-4a71-9ce9-e21209b09155", "Bed_Double_01", 5.0, -1.4, "furniture", true },
  { "864873ac-ce92-4500-a82f-f32ab98c3908", "BedsideTable_01", 7.0, -3.2, "furniture", true },
  { "8b2dfab3-dda3-4a24-a288-bae1f638e4d6", "Wardrobe_01", 5.0, 3.0, "furniture", true },
}

-- Plasterboard for the inner walls and ceilings (light, weak, crumbles); roofing, frames, furniture and appliances:
-- as light as their boxes should be (most of a box round a window or a wardrobe is air).
shared.materialFamily = shared.materialFamily or {}
for name, def in pairs({ drywall = H.drywall, plasterboard = H.plasterboard, timber = H.timber, roofing = H.roofing, frame = H.frame, pane = H.pane, window_glass = H.window_glass, furniture = H.furniture, appliance = H.appliance }) do
  if materials and materials.define then
    local ok, why = materials.define { [name] = def }
    if not ok then print("meteor_house.lua: " .. name .. ": " .. tostring(why)) end
  end
  shared.materialFamily[name] = shared.materialFamily[name] or ((name == "drywall" or name == "plasterboard") and "stone" or name == "appliance" and "steel" or (name == "pane" or name == "window_glass") and "glass" or "wood")
end

local origin = placeOf()
local parts, why, glazing, windows = shared.meteorHouseParts()
if not parts then
  print("meteor_house.lua: the Synty house can't be built (" .. tostring(why) .. "): no meteorite house")
  return
end
-- K5 (Kees 2026-12-03: "the house needs its own concrete plate ... a rule for all the houses we generate"): every
-- generated house stands on a concrete slab (B.houseSlab: `margin` m past its walls all round, `thick` m), its own
-- breakable, and the house on its top.
local HS = B.houseSlab
if HS then
  local lo, hi = Vec(1e9, 0, 1e9), Vec(-1e9, 0, -1e9)
  for _, p in ipairs(parts) do
    local r = p.right or Vec(1, 0, 0)
    local f = Vec(-r.z, 0, r.x) -- across it, level
    local ex = math.abs(r.x) * p.size.x / 2 + math.abs(f.x) * p.size.z / 2
    local ez = math.abs(r.z) * p.size.x / 2 + math.abs(f.z) * p.size.z / 2
    lo = Vec(math.min(lo.x, p.pos.x - ex), 0, math.min(lo.z, p.pos.z - ez))
    hi = Vec(math.max(hi.x, p.pos.x + ex), 0, math.max(hi.z, p.pos.z + ez))
  end
  local size = Vec(hi.x - lo.x + 2 * HS.margin, HS.thick, hi.z - lo.z + 2 * HS.margin)
  local mid = origin + Vec((lo.x + hi.x) / 2, 0, (lo.z + hi.z) / 2) -- (the parts are placed from the house's origin)
  local slabPart = { pos = Vec(0, HS.thick / 2, 0), size = size, material = HS.material, chunk = HS.chunk, grain = "y" }
  local slabId, whyNot = breakable.structure { pos = mid, parts = { slabPart }, exact = true, fracture = true, cell = 0.08,
    smallest = HS.smallest, growth = HS.growth }
  if slabId then
    origin = origin + Vec(0, HS.thick, 0)
    shared.structures = shared.structures or {}
    shared.structures.meteorHouseSlab = { id = slabId, origin = mid, parts = { slabPart } }
    print(("meteor_house.lua: the house's concrete slab is down (%.1f x %.1f m, %.2f m thick)"):format(size.x, size.z, size.y))
  else
    print("meteor_house.lua: no slab: " .. tostring(whyNot))
  end
end
local jointed = shared.jointsOn and shared.joinParts and H.joints
local id, err = breakable.structure { pos = origin, parts = parts, exact = true, fracture = true, cell = 0.05,
                                      sturdiness = jointed and 1 or (H.sturdiness or 1) }
if not id then print("meteor_house.lua: " .. tostring(err)) return end
if shared.onWallLayers then shared.onWallLayers(id) end -- a building: the camera fade may fade it (00_tuning.lua)
if jointed then
  local made, byType = shared.joinParts(id, parts, H.joints, { spacing = H.jointSpacing, origin = origin })
  local out = {}
  for t, n in pairs(byType) do out[#out + 1] = t .. " " .. n end
  table.sort(out)
  print(("meteor_house.lua: %d joints tie the house together (%s)"):format(made, table.concat(out, ", ")))
end
local furniture = {}
-- The rooms, wall face to wall face (Kees 2026-12-01: "you also need to define your own walls"): the modules across,
-- an inner wall standing on the +x side of its grid line (its models reach innerWall.lo before it and innerWall.hi
-- past it), the outer walls' window frames frameIn into a room. Each inner wall's door is in its front module: the
-- floor a door's width either side of it there stays clear (ESTIMATE: the opening's middle third of the module).
-- rooms.fit (the engine's shared fitting, khy/RoomFit.h) puts each piece in by its box, turned if it only fits so,
-- and says which can't go in: nothing is ever placed into a wall (BUILD 2026-12-01: the 2.9 m TV cabinet stood 0.64 m
-- through a 2.3 m room's wall, and one prop more or less in the level threw its pieces 50-137 mm into it).
local innerWall, frameIn = { lo = 0, hi = 0.2 }, 0.14
for _, n in ipairs({ "InteriorWall_01", "InteriorWall_Door_01" }) do
  local m = models.load(H.kit .. n)
  if m then
    local lo, hi = models.bounds(m)
    innerWall.lo, innerWall.hi = math.min(innerWall.lo, lo.z), math.max(innerWall.hi, hi.z)
  end
end
do
  local m = models.load(H.kit .. "Window_01")
  if m then frameIn = math.max(frameIn, -select(1, models.bounds(m)).z) end
end
local only = khy.option("house_furniture") -- tests: "off", or "a-b" (only those of the list)
local fa, fb = (only or ""):match("^(%d+)-(%d+)$")
local g, w, d = H.grid, H.cols * H.grid, H.rows * H.grid
local roomList = {}
local rm = H.roomModules or 1
local nRooms = math.floor(H.cols / rm)
for room = 0, nRooms - 1 do
  local xa, xb = -w / 2 + room * rm * g, -w / 2 + math.min(H.cols, (room + 1) * rm) * g
  local x0 = xa + (room > 0 and innerWall.hi or frameIn)
  local x1 = xb - (room < nRooms - 1 and -innerWall.lo or frameIn)
  local r = { id = ({ "living room", "kitchen", "bedroom" })[room + 1] or ("room " .. (room + 1)), min = Vec(x0, 0, -d / 2 + frameIn), max = Vec(x1, 0, d / 2 - frameIn), keepClear = {} }
  for _, wx in ipairs({ xa, xb }) do -- the doors in the inner walls either side
    if wx > -w / 2 + 0.01 and wx < w / 2 - 0.01 then
      table.insert(r.keepClear, { min = Vec(wx - H.doorClear, 0, d / 2 - 1.95), max = Vec(wx + H.doorClear, 0, d / 2 - 0.6) })
    end
  end
  -- the front door's module: a walk in from it kept clear (1.4 m deep)
  local dx = -w / 2 + (math.floor(H.cols / 2) + 0.5) * g
  if dx > x0 and dx < x1 then table.insert(r.keepClear, { min = Vec(dx - 0.7, 0, d / 2 - 1.4), max = Vec(dx + 0.7, 0, d / 2) }) end
  -- What the level already stands in this room (the rubble by the left wall) is kept clear too: the furniture fits round it
  for _, fp in ipairs(shared.levelFootprints or {}) do
    local lo, hi = fp.min - origin, fp.max - origin
    if lo.x < r.max.x and hi.x > r.min.x and lo.z < r.max.z and hi.z > r.min.z then
      table.insert(r.keepClear, { min = Vec(lo.x, 0, lo.z), max = Vec(hi.x, 0, hi.z) })
      if khy.option("house_debug") == "1" then print(("meteor_house.lua: %s keeps clear of %s"):format(r.id, fp.name)) end
    end
  end
  roomList[#roomList + 1] = r
end
local items, modelOf = {}, {}
local turns = khy.option("house_turns") ~= "off" -- turned pieces need breakable.box's yaw (tests on an older engine: off)
for i, f in ipairs(only == "off" and {} or FURNITURE) do
  if not fa or (i >= tonumber(fa) and i <= tonumber(fb)) then
    local m = models.load(H.props .. f[2])
    if m then
      local lo, hi = models.bounds(m)
      modelOf[f[1]] = { m = m, size = hi - lo, name = f[2], material = f[5] or "wood" }
      items[#items + 1] = { id = f[1], size = hi - lo, at = Vec(f[3], 0, f[4]), againstWall = f[6] == true, turns = turns }
    end
  end
end
local placed = {} -- where each piece of furniture went (from the house's middle; tests/house_walk.lua)
local fitted = rooms and rooms.fit and rooms.fit { rooms = roomList, items = items, gap = H.furnitureGap, tight = H.tight, clearance = 0.03 }
if not fitted then print("meteor_house.lua: no rooms.fit in this build: the house stands empty") end
for _, p in ipairs(fitted and fitted.placed or {}) do
  local it = modelOf[p.id]
  if khy.option("house_debug") == "1" then
    print(("furniture %s in %s at (%.2f, %.2f) turned %d, %.2f x %.2f m"):format(it.name, p.room, p.pos.x, p.pos.z, p.quarter, it.size.x, it.size.z))
  end
  local fid = breakable.box { pos = origin + Vec(p.pos.x, it.size.y / 2 + 0.03, p.pos.z), size = it.size, yaw = p.yaw, model = it.m, material = it.material }
  if fid then
    furniture[#furniture + 1] = fid
    placed[#placed + 1] = { name = it.name, room = p.room, pos = p.pos, size = it.size, quarter = p.quarter }
  end
end
for _, r in ipairs(fitted and fitted.rejected or {}) do
  print(("meteor_house.lua: %s left out: %s"):format(modelOf[r.id] and modelOf[r.id].name or r.id, r.why))
end
shared.meteorHouse = { id = id, pos = origin, parts = #parts, furniture = furniture, smashed = false, layout = parts, placed = placed,
                       rooms = roomList, size = Vec(H.cols * H.grid, 0, H.rows * H.grid), door = (math.floor(H.cols / 2) + 0.5) * H.grid - H.cols * H.grid / 2 }
shared.structures = shared.structures or {}
shared.structures.meteorHouse = { id = id, origin = origin, parts = parts }
-- The window glass: its own structure (see-through), each pane held in its frame until it is hit.
local glassId
-- G906: the editor moved the house or its glass into the scene: this script's own hooks follow the scene's copy
-- (00_handover.lua swaps the shared ids and the furniture list)
hook.Add("BreakableHandover", "meteorHouse.id", function(from, to)
  if not (from and to and from[1] and to[1]) then return end
  if from[1] == id then id = to[1] end
  if from[1] == glassId then glassId = to[1] end
end)
if glazing and #glazing > 0 then
  local gid, gwhy = breakable.structure { pos = origin, parts = glazing, exact = true, fracture = true, cell = 0.05 }
  if gid then
    if shared.onWallLayers then shared.onWallLayers(gid) end -- its windows fade with its walls
    glassId = gid
    shared.meteorHouse.glass = gid
    shared.structures.meteorHouseGlass = { id = gid, origin = origin, parts = glazing }
    print(("meteor_house.lua: %d panes of window glass in (%d per window)"):format(#glazing, (H.glazing or {}).panes or 2))
    -- G298 r5: a window whose frame has a bar come loose lets its glass go (see windowInsert). Looked at every 10th
    -- frame, after the wreck's hold (the hold puts everything back to sleep): the loose pieces in the window's box, and
    -- which house part each came from.
    local open, tick = windows and #windows or 0, 0
    if open > 0 and carry and carry.inside and breakable.partOf and breakable.release then
      hook.Add("Think", "meteorHouse.windowGlass", function()
        tick = tick + 1
        local hold = shared.meteorHouse.holdUntil -- (nil until the meteorite's wreck is held; 0 with no meteorite)
        if tick % 10 ~= 0 or not hold or khy.time() <= hold then return end
        for wi, w in ipairs(windows) do
          if not w.done then
            local at, r = origin + w.pos, w.half + Vec(0.05, 0.05, 0.05)
            for _, p in ipairs(carry.inside(at - r, at + r) or {}) do
              local part = p.body and breakable.partOf(id, p.body, p.pos)
              if part and w.bars[part] then
                local freed = 0
                for _, k in ipairs(w.glass) do freed = freed + #(breakable.release(gid, k) or {}) end
                w.done, open = true, open - 1
                print(("meteor_house.lua: window %d: a bar of its frame came loose, its glass let go (%d piece(s))"):format(wi, freed))
                break
              end
            end
          end
        end
        if open <= 0 then hook.Remove("Think", "meteorHouse.windowGlass") end
      end)
    end
  else
    print("meteor_house.lua: no window glass: " .. tostring(gwhy))
  end
end
print(("meteor_house.lua: the Synty house stands (%d parts, %d pieces of furniture)"):format(#parts, #furniture))

-- The smash: a big heavy ball comes down at a slant onto the house (real physics: it breaks what it hits and goes
-- through), the wreck settles, then it is frozen as it lies, the ball taken away, scorch marks round where it hit.
if khy.option("meteor") == "off" then shared.meteorHouse.holdUntil = 0 return end
-- The bake run (H.bakeFire): the only time the house burns. The game loads what it saved.
local baking = khy.option("bake_wreck") == "1"
shared.meteorHouse.baking = baking
-- the bake runs about 80 s of fire: the sky stays at the start hour meanwhile (PC n133: day to a starry night in 90 s)
if baking and clock and clock.pause then clock.pause() end
local Bl = H.ball
local w, d = H.cols * H.grid, H.rows * H.grid
local land = origin + Vec(Bl.x * w, 0, Bl.z * d)
local from = land + (Bl.approach or Vec(-0.35, 1, 0.25)):normalized() * Bl.from
local dir = (land - from) / math.max((land - from):length(), 1e-3)
local stop = land + Vec(0, Bl.radius * (1 - (Bl.sink or 0)) + 0.05, 0) -- where it ends: on the floor inside, sunk in
local start = stop - dir * Bl.from
local length = Bl.from
local ball, t0, born, gone, crushed = nil, nil, nil, 0, 0
-- After the strike (or a baked wreck loaded): asleep and held asleep, scorch marks, (baking: the wall's fire), MeteorDown,
-- then (struck here, not loaded) the char: spread with the fire and saved when baking, all at once otherwise.
local function aftermath(at, fromBake)
local function sleepAll()
  local n = breakable.sleep(id)
  for _, fid in ipairs(furniture) do n = n + breakable.sleep(fid) end
  if glassId then n = n + breakable.sleep(glassId) end
  return n
end
local stopped = sleepAll()
-- ... and kept asleep for Bl.hold s: a piece the ball's going or a neighbour still settling nudges awake is put
-- straight back (PC 2026-11-30 at 60 fps: 15 pieces moving 25 frames after the freeze, the wreck giving from +76;
-- 400 -> 475 pieces). After that only a touch wakes it.
local holdUntil = khy.time() + (Bl.hold or 0)
shared.meteorHouse.holdUntil = holdUntil -- (G298 r5: the window glass waits for it)
hook.Add("Think", "meteorHouse.hold", function()
  if khy.time() > holdUntil then hook.Remove("Think", "meteorHouse.hold") return end
  sleepAll()
end)
-- burn marks: a big one on the ground where it ended, smaller ones round it on what is left
if decal and decal.place then
  -- on whatever is under where it ended (the wreck), and on the ground there
  local ground = Vec(at.x, origin.y + 0.02, at.z)
  local top = physics.raycast(Vec(at.x, origin.y + 9, at.z), Vec(0, -1, 0), 12)
  if top then decal.place("scorch", top.pos, { size = H.scorch.radius * 1.6, normal = top.normal, depth = 2.5, color = Vec(0.25, 0.22, 0.2) }) end
  decal.place("scorch", ground, { size = H.scorch.radius * 2.2, depth = 1.5, color = Vec(0.3, 0.26, 0.24) })
  decal.place("crack", ground, { size = H.scorch.radius * 1.4, angle = 0.7 })
  local seed = 11
  local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648; return seed / 2147483648 end
  for k = 1, H.scorch.count do
    local a = k / H.scorch.count * math.pi * 2 + rnd() * 0.5
    local r = H.scorch.radius * (0.4 + rnd() * 0.6)
    local p = ground + Vec(math.cos(a) * r, 0.3 + rnd() * 1.8, math.sin(a) * r)
    local hit = physics.raycast(p + Vec(0, 6, 0), Vec(0, -1, 0), 9)
    local on = hit and hit.pos or Vec(p.x, origin.y + 0.02, p.z)
    decal.place("scorch", on, { size = 0.8 + rnd() * 1.2, angle = rnd() * 6.28, normal = hit and hit.normal or Vec(0, 1, 0),
                                color = Vec(0.25, 0.22, 0.2), opacity = 0.85 })
  end
end
-- the side wall it came through: burn marks round the hole, on its outside face (rays back along its line, spread)
if decal and decal.place and H.scorch.wall then
  local side = Vec(-dir.z, 0, dir.x):normalized()
  local seed2 = 5
  local function rnd2() seed2 = (seed2 * 1103515245 + 12345) % 2147483648; return seed2 / 2147483648 end
  for _ = 1, H.scorch.wall do
    local off = side * ((rnd2() - 0.5) * 3.2) + Vec(0, (rnd2() - 0.4) * 2.2, 0)
    local hit = physics.raycast(at - dir * 6 + off, dir, 7)
    if hit and hit.normal:dot(dir) < -0.2 then
      decal.place("scorch", hit.pos, { size = 0.9 + rnd2() * 1.3, angle = rnd2() * 6.28, normal = hit.normal, depth = 0.6,
                                       color = Vec(0.18, 0.15, 0.13), opacity = 0.9 })
    end
  end
end
-- the wall it came through burns too, from outside (burn.lua's main fire is inside, round where it ended, and is
-- seen only through the hole): a small fire at the foot of the wall under the hole, flames up its face
if baking and H.scorch.wallFire and shared.burn and shared.burn.start and khy.option("burn") ~= "off" then
  local flat = Vec(dir.x, 0, dir.z):normalized()
  local p = Vec(at.x, origin.y, at.z)
  for _ = 1, 40 do
    if math.abs(p.x - origin.x) > w / 2 + 0.4 or math.abs(p.z - origin.z) > d / 2 + 0.4 then break end
    p = p - flat * 0.25
  end
  -- low: its flames are looked for from under the eaves, so they stand at the foot of the wall, not on the roof
  shared.burn.start { pos = p, radius = H.scorch.wallFire.radius, spots = H.scorch.wallFire.spots, high = 0.8, roof = 0.8 }
end
-- (burn.lua starts its own smoke with the fire and puts it out again; KHY_OPTION_BURN=off keeps this one running)
if baking and fx and fx.start and khy.option("burn") == "off" then shared.meteorSmoke = fx.start("smoke_column", Vec(at.x, origin.y + 0.5, at.z)) end
shared.meteorHouse.smashed = true
shared.meteorHouse.hit = at
print(("meteor_house.lua: smashed and frozen (%d pieces, %d bodies stopped)"):format(breakable.pieces(id), stopped))
hook.Run("MeteorDown", id, at)
if not fromBake then shared.meteorHouse.charFrom(at) end
end

-- G331 a baked wreck (Kees 2026-12-06 23:06: "the meteorite should disappear"; engine breakable.save / breakable.load):
-- with the file H.baked there (assets/baked/house_aftermath.json), the wreck is loaded asleep just as it was baked, instead of the strike being run
-- at every start (KHY_OPTION_BAKED=off runs the strike anyway). Bake it: the dev console's kd_bake after the strike,
-- or the editor (Inspector, a breakable's row: Wreck file + Bake wreck). The file holds, in this order: the slab, the
-- house, the window glass, the furniture (shared.meteorHouse.bakeIds()). Fire and scorch marks are not in it: they are
-- placed again (aftermath).
-- The char (breakable.char, in the pieces' colours: phones with decals off show it too). Baking: it spreads with the
-- fire from where the rock landed, a step every F.every s while the flames stand; once they are out the wreck is put to
-- sleep and saved (H.baked). Not baking (no baked file: the strike ran behind the cover): burnt as far at once.
local F = H.bakeFire or {}
local function charAll(at, r, amount)
  local n = 0
  for _, bid in ipairs(shared.meteorHouse.bakeIds()) do
    if bid ~= glassId then n = n + (breakable.char(bid, at, r, amount) or 0) end
  end
  return n
end
shared.meteorHouse.charFrom = function(at)
  if not breakable.char then return end
  local ground = Vec(at.x, origin.y + 0.8, at.z)
  if not baking then
    print(("meteor_house.lua: burnt at once (no fire): %d pieces"):format(charAll(ground, F.reach or 6, F.amount or 0.9)))
    return
  end
  local burn = (B.burn or {})
  local stands = khy.option("bake_quick") == "1" and (F.quick or 6) or (burn.seconds or 45) + (burn.fade or 14)
  local t0, last, total = khy.time(), -1, 0
  hook.Add("Think", "meteorHouse.bakeFire", function()
    local t = khy.time() - t0
    if t - last >= (F.every or 0.5) then
      last = t
      local r = (F.start or 4) + ((F.reach or 9) - (F.start or 4)) * math.min(1, t / math.max(stands, 1))
      -- the middle burns longest: amount grows with time toward F.amount
      total = total + charAll(ground, r, (F.amount or 0.9) * math.min(1, 0.35 + t / math.max(stands, 1)))
    end
    if t < stands then return end
    if khy.option("bake_quick") == "1" then
      if shared.burn and shared.burn.stopAll then shared.burn.stopAll() end -- out now (a quick bake)
    elseif shared.burn and shared.burn.count and shared.burn.count() > 0 then
      -- the last flames, out by F.outBy s after it stood its time (G766, BUILD 322e12fe7: 2 fires still burning at the
      -- run's end, no bake saved): what still burns then is put out, as a crew would
      if t < stands + (F.outBy or 30) then return end
      print(("meteor_house.lua: %d fires still burn %.0f s after the bake's fire time: put out"):format(shared.burn.count(), t - stands))
      if shared.burn.stopAll then shared.burn.stopAll() end
    end
    total = total + charAll(ground, F.reach or 9, F.amount or 0.9)
    hook.Remove("Think", "meteorHouse.bakeFire")
    local burnt = breakable.char(id)
    for _, bid in ipairs(shared.meteorHouse.bakeIds()) do breakable.sleep(bid) end
    local n, why = shared.meteorHouse.bake()
    local all = 0
    for _, bid in ipairs(shared.meteorHouse.bakeIds()) do all = all + (breakable.char(bid) or 0) end
    print(("meteor_house.lua: the fire is out after %.0f s: %d pieces burnt (the house %d), out to %.1f m; baked %s breakables to %s%s"):format(t, all, burnt,
      F.reach or 9, tostring(n), tostring(H.baked),
      n and "" or (" (not saved: " .. tostring(why) .. ")")))
    hook.Run("WreckBaked", n, H.baked)
  end)
end

-- The cover while a strike runs (H.cover): opened here at load (a ui doc belongs to the script that opens it)
local coverDoc
local function cover(on)
  if not H.cover then return end
  if on and not coverDoc and ui and ui.open then
    coverDoc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Caveat; color: #e9e4da; }
  /* past the edges: the page is the screen's safe area, and a phone showed the scene in a strip round it */
  #bg { position: absolute; left: -200dp; right: -200dp; top: -200dp; bottom: -200dp; background-color: #101114; }
  #t { position: absolute; left: 0; width: 100%; top: 46%; text-align: center; font-size: 34dp; }
</style></head><body><div id="bg"></div><div id="t">]] .. (H.cover.text or "") .. [[</div></body></rml>]])
    -- G755 (BUILD e9955afe5: the work order and money cards drew over "Getting the site ready"): the HUD's documents
    -- open after this one, and a tapped card comes forward (ui.front), so the cover is laid over them every frame
    if coverDoc and ui.front then
      hook.Add("Think", "meteorHouse.coverFront", function() if coverDoc then ui.front(coverDoc) end end)
    end
  elseif not on and coverDoc then
    hook.Remove("Think", "meteorHouse.coverFront")
    ui.close(coverDoc)
    coverDoc = nil
  end
end
-- (tests, G755) the cover is up: nothing of the game should show over it
shared.meteorHouse.covered = function() return coverDoc ~= nil end
local function bakeIds()
  local ids = {}
  local slab = shared.structures.meteorHouseSlab
  if slab then ids[#ids + 1] = slab.id end
  ids[#ids + 1] = id
  if glassId then ids[#ids + 1] = glassId end
  for _, fid in ipairs(furniture) do ids[#ids + 1] = fid end
  return ids
end
shared.meteorHouse.bakeIds = bakeIds
shared.meteorHouse.bake = function(name)
  if not breakable.save then return nil, "this engine has no breakable.save" end
  return breakable.save(bakeIds(), name or H.baked or "house_aftermath")
end
if not baking and H.baked and H.baked ~= "" and breakable.load and khy.option("baked") ~= "off" then
  local was = bakeIds()
  local ids, ms = breakable.load(H.baked)
  if ids and #ids == #was then
    for _, old in ipairs(was) do breakable.remove(old) end
    local k = 1
    local function nextId() k = k + 1; return ids[k - 1] end
    if shared.structures.meteorHouseSlab then shared.structures.meteorHouseSlab.id = nextId() end
    id = nextId()
    shared.meteorHouse.id, shared.structures.meteorHouse.id = id, id
    if glassId then
      glassId = nextId()
      shared.meteorHouse.glass, shared.structures.meteorHouseGlass.id = glassId, glassId
    end
    for i = 1, #furniture do furniture[i] = nextId() end
    if shared.onWallLayers then shared.onWallLayers(id); shared.onWallLayers(glassId) end -- walls fade, furniture never
    print(("meteor_house.lua: the baked wreck %s is in (%d breakables in %.0f ms, %d pieces burnt): no strike, no fire"):format(H.baked, #ids,
      tonumber(ms) or 0, breakable.char and breakable.char(id) or 0))
    aftermath(stop, true)
    return
  elseif ids then
    for _, nid in ipairs(ids) do breakable.remove(nid) end
    print(("meteor_house.lua: the baked wreck %s holds %d breakables, the house has %d: bake it again (kd_bake); the strike runs"):format(H.baked, #ids, #was))
  else
    print(("meteor_house.lua: no baked wreck (%s): the strike runs"):format(tostring(ms)))
  end
end
if baking then
  print("meteor_house.lua: baking the wreck: the strike, then the fire until it is out, then saved to " .. tostring(H.baked))
else
  cover(true)
  if coverDoc then print("meteor_house.lua: no baked wreck: the strike runs behind the cover (no fire; bake it: KHY_OPTION_BAKE_WRECK=1)") end
end

hook.Add("Think", "meteorHouse.smash", function()
  if not ball then
    born = born or khy.time()
    if khy.time() - born < Bl.wait then return end
    ball = physics.sphere { pos = start, radius = Bl.radius, density = Bl.density, velocity = dir * Bl.speed,
                            color = Vec(0.16, 0.13, 0.12), bounce = 0 }
    t0 = khy.time()
    print(("meteor_house.lua: the meteorite comes down (%.1f m across at %.0f m/s)"):format(Bl.radius * 2, Bl.speed))
    return
  end
  if not physics.valid(ball) then return end
  -- along its line: where it is now, and a crush every Bl.step m it went since the last frame
  local now = math.min(length, (khy.time() - t0) * Bl.speed)
  if gone < length then
    while crushed + Bl.step <= now do
      crushed = crushed + Bl.step
      local p = start + dir * crushed
      if math.abs(p.x - origin.x) < w / 2 + Bl.reach and math.abs(p.z - origin.z) < d / 2 + Bl.reach and p.y < origin.y + 6 then
        breakable.blast(p, Bl.reach, Bl.crush, Bl.push)
      end
    end
    gone = now
    if gone >= length and Bl.impact then
      local r = Bl.impact.share * math.max(w, d)
      local n = breakable.blast(stop, r, Bl.impact.crush, Bl.impact.push)
      print(("meteor_house.lua: the impact bursts %.1f m round where it lands (%d bonds)"):format(r, n or 0))
      -- The roof over the burst caves in (LIST/Kees 2026-12-06: "the roof caves in", half the house): each roof slab
      -- whose middle is within the burst comes off and drops in; the windows in reach fall in towards the rock, not
      -- out into a pile in front of the house.
      local caved, fell = 0, 0
      for k, p in ipairs(parts) do
        local at = origin + p.pos
        local flat = Vec(at.x - stop.x, 0, at.z - stop.z)
        if flat:length() < r then
          if p.material == "roofing" then
            breakable.release(id, k, Vec(0, -3, 0)); caved = caved + 1
          elseif p.material == "pane" then
            local inward = flat:length() > 0.01 and flat * (-1.5 / flat:length()) or Vec(0, 0, 0)
            breakable.release(id, k, inward + Vec(0, -1, 0)); fell = fell + 1
          end
        end
      end
      for k, p in ipairs(glassId and glazing or {}) do -- the glass in reach shatters in towards the rock
        local at = origin + p.pos
        local flat = Vec(at.x - stop.x, 0, at.z - stop.z)
        if flat:length() < r then
          local inward = flat:length() > 0.01 and flat * (-1.5 / flat:length()) or Vec(0, 0, 0)
          breakable.release(glassId, k, inward + Vec(0, -1, 0)); fell = fell + 1
        end
      end
      print(("meteor_house.lua: %d roof slabs cave in, %d window panes fall in"):format(caved, fell))
    end
    physics.setPosition(ball, start + dir * now)
    physics.setVelocity(ball, now < length and dir * Bl.speed or Vec(0, 0, 0))
  else
    physics.setPosition(ball, stop)
    physics.setVelocity(ball, Vec(0, 0, 0))
  end
  if khy.time() - t0 < Bl.settle then return end
  hook.Remove("Think", "meteorHouse.smash")
  local at = physics.valid(ball) and physics.position(ball) or land
  physics.remove(ball)
  if Bl.keep then -- the rock stays where it ended, in its crater: static, so nothing knocks it about
    shared.meteorRock = physics.sphere { pos = stop, radius = Bl.radius, static = true, color = Vec(0.16, 0.13, 0.12) }
  end
  aftermath(at)
  -- the cover comes off once the wreck has been held asleep (Bl.hold)
  local off = khy.time() + (Bl.hold or 0)
  hook.Add("Think", "meteorHouse.cover", function()
    if khy.time() < off then return end
    hook.Remove("Think", "meteorHouse.cover")
    cover(false)
  end)
end)
