-- yard.lua: the recycling yard, KD's place to sell a load (G303 G304 G308 G311 G312 G315 G327 G328 G329; Kees
-- 2026-12-06 15:13 "a recycling yard outside town ... bins, cash-out, the garage computer", 15:43 "the waiver gives you
-- free run of the yard", 22:15 "a sort map showing which material goes to which bin"). Ported from
-- demos/destruction_demo/scripts/yard.lua (the in-order worker's yard) onto KD's own money, prices and pieces: a bin
-- pays B.payFor (00_balance.lua, the skip's price) x its `pay` for the pieces it takes, into S.money.
--
-- Getting there (G304): your pickup. It stands on the town's road (and the yard's garage 1 once you are there): load
-- its bed, E "Drive to the yard" takes you and what lies in the bed there; E at the yard's pickup drives back. The
-- pickup is the foreman's gift when he leaves (S.vehicles.pickup); the yard needs the contractor's waiver (S.yardAccess).
--
-- What you can edit, and where: levels/yard.level.json in the editor's Level panel (a copy of the demo's file, made KD's):
--   ground    the yard's own floor: props size "w d"                 arrive  where you stand when you get there
--   bin       props name, size "w h d", color, level (built from that yard level), takes "all" (every material) or
--             "sorted" (only what the sort map sends to it), pay (x the skip's price), auto 1 (cashes itself out)
--   sortmap   material = bin name, default = the bin for the rest, label_<material> = what it is called
--   sortboard the sort map board (G329): props near (m: the map shows within this)
--   garage    a bay (props name, level); computer: E brings out the next vehicle; vehicle: a catalogue entry (kind,
--             capacity, bed, tilt, color; its price is B.vehicles' by kind); parking: the lot rule (G327)
--   upgrade   the office desk: E buys the next yard level (B.yardLevels, G317 prices)
--   crusher   a press over a bin (G328)
-- B.yard (00_balance.lua): where the yard is (offset), where the town's pickup stands.

-- the interact button's name in plain text: E on a keyboard, Interact on a phone (02_interact.lua)
local function useKey() return shared.interact and shared.interact.key and shared.interact.key() or "E" end
local B, S = shared.balance, shared.state
local Y = B.yard or {}
local OFF = Y.offset or Vec(300, 0, 180)

local function nums(s) local t = {} for v in tostring(s or ""):gmatch("[-%d%.]+") do t[#t + 1] = tonumber(v) end return t end
local function vec3(s, d) local n = nums(s) return Vec(n[1] or d.x, n[2] or d.y, n[3] or d.z) end
local function W(p) return Vec(p.x, p.y, p.z) + OFF end

local okLv, lv = pcall(blockout.read, "levels/yard.level.json")
if not (okLv and lv and lv.entities) then
  print("yard.lua: levels/yard.level.json can't be read: no yard")
  return
end

local garages, computer, catalogue, bins, upgrade, parking, sortmap, board, arrive, ground, paintshop, shopPc, repairBay = {}, nil, {}, {}, nil, nil, {}, nil, nil, nil, nil, nil, nil
for _, e in ipairs(lv.entities) do
  local p = e.props or {}
  if e.class == "garage" then garages[#garages + 1] = e
  elseif e.class == "computer" then computer = e
  elseif e.class == "vehicle" then catalogue[#catalogue + 1] = p
  elseif e.class == "bin" then bins[#bins + 1] = e
  elseif e.class == "upgrade" then upgrade = e
  elseif e.class == "parking" then parking = e
  elseif e.class == "sortmap" then sortmap = p
  elseif e.class == "sortboard" then board = e
  elseif e.class == "arrive" then arrive = e
  elseif e.class == "paintshop" then paintshop = e
  elseif e.class == "shop_computer" then shopPc = e
  elseif e.class == "repair" then repairBay = e
  elseif e.class == "ground" then ground = e end
end

shared.yard = shared.yard or {}
-- E spots (G338/G340): each offers itself to 02_interact.lua's one E every frame (the thing looked at wins, only its
-- prompt shows) instead of the engine's own interact zones, which answered E beside the rest and flickered.
local spots = {}
local function useSpot(o)
  spots[#spots + 1] = { key = "yard." .. #spots .. "." .. tostring(o.name), pos = o.pos, reach = o.reach or 2.5,
                        label = (o.actions and o.actions[1] and o.actions[1].label) or o.name, on = o.on }
end
local yard = shared.yard
S.yardLevel = S.yardLevel or 1

-- A vehicle's price and catalogue line in B.vehicles (G317): kind "Small tipper" is B's "small_tipper".
local function priceOf(kind)
  local key = tostring(kind):lower():gsub("%s+", "_")
  for _, v in ipairs(B.vehicles or {}) do if v.kind == key then return v.cost or 0 end end
  return 0
end

-- ---- the sort map (G329): which bin takes which material, and what a piece of it is called
yard.binFor = function(material) return sortmap[material] or sortmap.default end
yard.labelFor = function(material) return sortmap["label_" .. tostring(material)] or tostring(material) end
local binState = {}
yard.bins = binState
local function builtBin(name) for _, b in ipairs(binState) do if b.name == name then return b end end end
yard.sortMap = function()
  local out = {}
  for key, bin in pairs(sortmap) do
    if key ~= "default" and not key:find("^label_") then out[key] = { bin = bin, label = yard.labelFor(key), built = builtBin(bin) ~= nil } end
  end
  return out
end
-- Where a piece of this material pays now: its own bin when that is built, else the default (mixed) bin.
local function sortedTo(material)
  local want = yard.binFor(material)
  if want and builtBin(want) then return want end
  return sortmap.default
end
yard.sortedTo = sortedTo

-- ---- the yard's level (G312): bins and garages with prop level n come with yard level n; B.yardLevels are the steps
local function nextLevel()
  for _, l in ipairs(B.yardLevels or {}) do if l.level > S.yardLevel then return l end end
end

local function inside(b, pos)
  return math.abs(pos.x - b.pos.x) < b.size.x / 2 and math.abs(pos.z - b.pos.z) < b.size.z / 2 and pos.y < b.size.y + 1.5
end
local function takes(b, material)
  if b.all then return true end
  return sortedTo(material) == b.name
end
local function worth(b, p)
  local longest = math.max(p.size.x, p.size.y, p.size.z)
  if longest < B.dustSize or not takes(b, p.material) then return nil end
  return math.floor(B.payFor(p.mass, p.material, longest) * b.pay * 100 + 0.5) / 100
end
-- What a bin holds: its pieces, what it pays for them, and the kg it does not take (the wrong bin)
local function binContents(b)
  local list, total, unpaid = {}, 0, 0
  if not carry then return list, 0, 0 end
  for _, p in ipairs(carry.inside(b.pos - Vec(b.size.x / 2, 0, b.size.z / 2), b.pos + Vec(b.size.x / 2, b.size.y + 1.5, b.size.z / 2))) do
    local w = worth(b, p)
    if w then list[#list + 1] = p; total = total + w else unpaid = unpaid + p.mass end
  end
  return list, total, unpaid
end
yard.binContents = binContents
yard.cash = function(b)
  local list = binContents(b)
  local paid, kg = 0, 0
  for _, p in ipairs(list) do
    local w = worth(b, p)
    local mass = carry.take(p.body)
    if mass and w then
      paid, kg = paid + w, kg + mass
      S.xp = S.xp + mass * B.xpPerKg
      S.delivered = S.delivered + mass
      hook.Run("Paid", p, w, p.material, mass)
    end
  end
  S.money = S.money + paid
  if paid > 0 then
    if callout and callout.show then
      callout.show("yard.cash." .. b.name, { pos = b.pos + Vec(0, 2.5, 0), name = ("+$%.2f"):format(paid), detail = "paid by the " .. b.name:lower(), label = b.name })
    end
    hook.Run("PaidOut", paid)
    hook.Run("YardPaid", paid, kg) -- a haul paid out at the yard (container.lua counts them, G436)
  end
  return paid
end
yard.money = function() return S.money end
yard.level = function() return S.yardLevel end

local built = false
local buildBins, buildGarages

local function buildBin(e)
  local p = e.props or {}
  local size = vec3(p.size, Vec(4, 1.6, 3))
  local c = vec3(p.color, Vec(0.4, 0.4, 0.4))
  local at = W(e.pos)
  physics.box { pos = at + Vec(0, 0.05, 0), size = Vec(size.x, 0.1, size.z), color = c, static = true }
  for _, s in ipairs { 1, -1 } do
    physics.box { pos = at + Vec(0, size.y / 2, s * (size.z / 2)), size = Vec(size.x, size.y, 0.2), color = c, static = true }
    physics.box { pos = at + Vec(s * (size.x / 2), size.y / 2, 0), size = Vec(0.2, size.y, size.z), color = c, static = true }
  end
  local b = { name = p.name or ("Bin " .. (#binState + 1)), pos = at, size = size, color = c, all = p.takes == "all",
              pay = tonumber(p.pay) or 1, auto = p.auto == "1" or p.auto == 1 }
  b.sign = sign and sign.add and sign.add { pos = at + Vec(0, size.y + 1.0, 0), title = b.name, text = "", reach = 20 }
  binState[#binState + 1] = b
  do
    useSpot { pos = at + Vec(0, 1.0, size.z / 2 + 0.6), size = Vec(0.8, 1.2, 0.5), name = b.name, reach = 2.5,
                   actions = { { id = "cash", label = "Cash out the " .. b.name:lower() } },
                   on = function() yard.cash(b) end }
  end
  return b
end
local binMade = {}
buildBins = function()
  for i, e in ipairs(bins) do
    if not binMade[i] and (tonumber((e.props or {}).level) or 1) <= S.yardLevel then binMade[i] = buildBin(e) end
  end
end

-- ---- the parking lot (G327): painted bays; the same rule as tools/ci/check_yard_parking.py
local function parkingCheck()
  local errors = {}
  if not parking then return errors end
  local pp = parking.props or {}
  local lot = nums(pp.lot or "40 20")
  local gap, road, spare = tonumber(pp.gap) or 1, tonumber(pp.road) or 6, tonumber(pp.spare) or 2
  local w, d = 0, 0
  for _, v in ipairs(catalogue) do
    local bed = vec3(v.bed, Vec(2, 0.2, 3))
    w, d = math.max(w, bed.x + 0.6), math.max(d, bed.z + 2.2)
  end
  if #garages < #catalogue + spare then errors[#errors + 1] = #garages .. " garages for " .. #catalogue .. " vehicles + " .. spare .. " spare" end
  for _, g in ipairs(garages) do
    local name = (g.props or {}).name or "garage"
    if math.abs(g.pos.x - parking.pos.x) + w / 2 > lot[1] / 2 then errors[#errors + 1] = name .. ": the biggest vehicle sticks out of the lot sideways" end
    if g.pos.z - d / 2 < parking.pos.z - lot[2] / 2 or g.pos.z + d / 2 > parking.pos.z + lot[2] / 2 - road then
      errors[#errors + 1] = name .. ": the biggest vehicle leaves less than " .. road .. " m of road in the lot"
    end
  end
  table.sort(garages, function(a, b) return a.pos.x < b.pos.x end)
  for i = 2, #garages do
    if math.abs(garages[i].pos.z - garages[i - 1].pos.z) < 1 and garages[i].pos.x - garages[i - 1].pos.x < w + gap then
      errors[#errors + 1] = ((garages[i - 1].props or {}).name or "?") .. " and " .. ((garages[i].props or {}).name or "?") .. " are too close"
    end
  end
  return errors, w, d
end

-- ---- vehicles (G308 G311): chassis + bed on a hinge, capacity; one copy each. Stand-in boxes (the Synty trucks drive
-- later, vehicle.spawn). E at the bed tips it; E again lowers it.
local spawned = {}
yard.vehicles = spawned
local function spawnVehicle(entry)
  local kind = entry.kind
  if spawned[kind] then return false, "out already" end
  local garage
  for _, gg in ipairs(garages) do
    if not gg.used and (tonumber((gg.props or {}).level) or 1) <= S.yardLevel then garage = gg; break end
  end
  if not garage then return false, "every open bay is taken (more come with the yard levels)" end
  -- G437: a truck you can drive (fleet.lua), facing out of its bay (+z), the pickup left where it stands
  if shared.fleet and shared.fleet.spawn and kind ~= "Pickup" then
    local ok = shared.fleet.spawn(kind, W(garage.pos), 0, { tilt = tonumber(entry.tilt), tiltSpeed = tonumber(entry.tiltSpeed) }) -- (G305)
    if ok then
      garage.used = true
      spawned[kind] = { kind = kind, fleet = true }
      print(("yard.lua: the %s stands in %s, to drive"):format(kind, (garage.props or {}).name or "a bay"))
      return true
    end
  end
  garage.used = true
  local bed = vec3(entry.bed, Vec(2, 0.2, 3))
  local col = vec3(entry.color, Vec(0.5, 0.5, 0.5))
  local g = W(garage.pos)
  local len = bed.z + 2.2
  local chassis = physics.box { pos = Vec(g.x, 0.75, g.z), size = Vec(bed.x + 0.2, 0.5, len), color = col * 0.8, static = true }
  physics.box { pos = Vec(g.x, 1.6, g.z + len / 2 - 0.9), size = Vec(bed.x + 0.2, 1.3, 1.6), color = col, static = true } -- cab
  for _, wx in ipairs { -1, 1 } do for _, wz in ipairs { -1, 1 } do
    physics.box { pos = Vec(g.x + wx * (bed.x / 2 + 0.15), 0.4, g.z + wz * (len / 2 - 0.9)), size = Vec(0.3, 0.8, 0.8), color = Vec(0.1, 0.1, 0.1), static = true }
  end end
  local rear = g.z - len / 2 + 0.05
  for _, s in ipairs { 1, -1 } do
    physics.box { pos = Vec(g.x + s * (bed.x / 2 + 0.05), 1.25, rear + bed.z / 2 + 0.1), size = Vec(0.1, 0.6, bed.z), color = col, static = true }
  end
  physics.box { pos = Vec(g.x, 1.25, rear + bed.z + 0.15), size = Vec(bed.x, 0.6, 0.1), color = col, static = true } -- headboard
  local bedBody = physics.box { pos = Vec(g.x, 1.1, rear + bed.z / 2 + 0.1), size = bed, color = col * 0.6, density = 300, friction = 0.15 }
  local tilt = tonumber(entry.tilt) or 45
  local hinge = physics.joint { type = "hinge", a = chassis, b = bedBody, pos = Vec(g.x, 1.0, rear), axis = Vec(1, 0, 0), min = 0, max = tilt }
  local v = { kind = kind, tiltSpeed = tonumber(entry.tiltSpeed) or 8, tiltNow = 0, tipForce = tonumber(entry.tipForce) or 1000000,
              capacity = tonumber(entry.capacity) or 500, hinge = hinge, tipped = false, size = bed, tilt = tilt,
              centre = Vec(g.x, 1.4, rear + bed.z / 2 + 0.1), rear = Vec(g.x, 0, rear) }
  v.sign = sign and sign.add and sign.add { pos = Vec(g.x, 3.0, g.z), title = kind, text = "", reach = 25 }
  spawned[kind] = v
  if tilt > 0 then
    useSpot { pos = Vec(g.x, 1.3, rear - 0.6), size = Vec(1.2, 1.0, 0.6), name = kind .. " bed", reach = 2.5,
                   actions = { { id = "tip", label = "Tip / lower the bed" } },
                   on = function() v.tipped = not v.tipped end }
  end
  print(("yard.lua: the %s stands in %s"):format(kind, (garage.props or {}).name or "a bay"))
  return true
end
yard.tip = function(kind) local v = spawned[kind]; if v then v.tipped = not v.tipped end end
yard.catalogue, yard.priceOf, yard.at = catalogue, priceOf, W
yard.computerAt = function() return computer and W(computer.pos) or nil end
-- G303 (Kees 2026-12-12 19:53 "Computer stands in the yard close to the hut"): the tools computer (shop.lua) has its
-- place at the yard, beside the yard office (the level's "shop_computer"), once you have the yard (S.yardAccess): the
-- yard is built and it is put there when you come to town (town.lua) and when the yard is built. Before that (the
-- tutorial) it stands in the base hut. It stays yours to move (yard_kit.lua, 9): once you have put it somewhere it stays.
yard.shopAt = function() return shopPc and W(shopPc.pos) or nil end
yard.placeShop = function()
  local at = yard.shopAt()
  if not (at and S.yardAccess and shared.shop and shared.shop.moveTo) then return false end
  if shared.kit and shared.kit.placed and shared.kit.placed() then return false end -- you put it down yourself
  yard.build()
  shared.shop.moveTo(at)
  print(("yard.lua: the tools computer stands at the yard, by the office (%.0f, %.0f)"):format(at.x, at.z))
  return true
end
yard.bringOut = function(kind)
  for _, e in ipairs(catalogue) do
    if e.kind == kind then
      local cost = priceOf(kind)
      -- G537: a vehicle you pay for needs its certificate first (certificates.lua)
      local C = shared.certificates
      if cost > 0 and C and C.has and not C.has(kind) then return false, "get its certificate first" end
      -- G436: some unlock after hauls (container.lua)
      local left = shared.hauls and shared.hauls.left(kind) or 0
      if left > 0 then return false, ("%d more hauls to the yard first"):format(left) end
      if cost > S.money then return false, "costs $" .. cost end
      local ok, why = spawnVehicle(e)
      if ok then S.money = S.money - cost; hook.Run("ToolBought", "vehicle_" .. kind) end
      return ok, why
    end
  end
  return false, "no such vehicle"
end

-- What lies on a vehicle's bed: kg and what it would pay in the bins as they are sorted now
local function load(v)
  local kg, pay = 0, 0
  if not (carry and v) then return 0, 0 end
  -- a truck to drive (fleet / the real pickup: { kind, fleet = true }, no stand-in bed boxes): its own bed's pieces.
  -- (BUILD on 948658599 with the Synty art: yard.lua:301 v.size nil, the yard test stopped)
  local list
  if not (v.size and v.centre) then
    if v.kind == "Pickup" and shared.pickup and shared.pickup.load then list = shared.pickup.load() else list = {} end
  else
    local half = Vec(v.size.x / 2 + 0.15, 0, v.size.z / 2 + 0.15)
    list = carry.inside(v.centre - half - Vec(0, 0.5, 0), v.centre + half + Vec(0, 3, 0))
  end
  for _, p in ipairs(list) do
    kg = kg + p.mass
    local b = builtBin(sortedTo(p.material) or "")
    local w = b and worth(b, p)
    if w then pay = pay + w end
  end
  return kg, pay
end
yard.load = load

-- ---- the sort map board (G329): a board by the bins; within `near` m it opens a card: each material, what it is
-- called, and the bin it goes in (that bin's colour; "mixed bin until yard level n" while its own bin is not built)
local mapDoc, boardAt, boardNear
local function colorOf(c) return ("rgb(%d,%d,%d)"):format(math.floor(c.x * 255), math.floor(c.y * 255), math.floor(c.z * 255)) end
local function binLevel(name)
  for _, e in ipairs(bins) do if (e.props or {}).name == name then return tonumber((e.props or {}).level) or 1, e end end
end
-- One block per bin (by the yard level it comes with): its colour, its name, what goes in it; a bin not built yet says
-- where those go now. The last block: the default bin, "and anything else".
local function mapRml()
  local byBin, order = {}, {}
  for _, row in pairs(yard.sortMap()) do
    if not byBin[row.bin] then byBin[row.bin] = { built = row.built, labels = {} }; order[#order + 1] = row.bin end
    table.insert(byBin[row.bin].labels, row.label)
  end
  local def = sortmap.default
  if def and not byBin[def] then byBin[def] = { built = builtBin(def) ~= nil, labels = {} }; order[#order + 1] = def end
  table.sort(order, function(a, b)
    local la, lb = binLevel(a) or 99, binLevel(b) or 99
    if a == def then return true elseif b == def then return false end
    return la < lb or (la == lb and a < b)
  end)
  local out = {}
  for _, name in ipairs(order) do
    local g = byBin[name]
    table.sort(g.labels)
    local lvl, e = binLevel(name)
    local col = e and vec3((e.props or {}).color, Vec(0.4, 0.4, 0.4)) or Vec(0.4, 0.4, 0.4)
    local what = table.concat(g.labels, ", ")
    if name == def then what = what ~= "" and (what .. ", and anything else") or "anything else" end
    local later = g.built and "" or ('<div class="later">comes with yard level %d; until then: %s</div>'):format(lvl or 0, def or "?")
    out[#out + 1] = ('<div class="row%s"><div class="head"><span class="sw" style="background-color: %s;"></span>%s</div><div class="what">%s</div>%s</div>')
      :format(g.built and "" or " off", colorOf(col), name, what, later)
  end
  return table.concat(out)
end
-- (opened here, when the script loads, so the card is this script's whoever builds the yard: a test, the trip)
mapDoc = board and ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; }
  #map { position: absolute; left: 2%; bottom: 14%; width: 400dp; padding: 10dp 14dp; border-radius: 6dp;
         background-color: #f3efe2f0; color: #2a2620; font-size: 14dp; display: none; }
  #title { font-size: 19dp; font-weight: bold; margin-bottom: 4dp; }
  .row { display: block; margin-top: 5dp; }
  .off { color: #7d766a; }
  .head { display: block; font-weight: bold; font-size: 15dp; }
  .sw { display: inline-block; width: 14dp; height: 14dp; margin-right: 6dp; border-radius: 3dp; }
  .what { display: block; margin-left: 20dp; }
  .later { display: block; margin-left: 20dp; font-size: 12dp; color: #8a6a30; }
</style></head>
<body><div id="map"><div id="title">Sort map</div><div id="rows"></div></div></body></rml>]])
if mapDoc then
  ui.show(mapDoc, shared.hudShown())
  hook.Add("HudShown", "yard.map", function(on) ui.show(mapDoc, on) end)
end
local function buildBoard()
  if not board then return end
  boardAt = W(board.pos)
  boardNear = tonumber((board.props or {}).near) or 6
  physics.box { pos = boardAt + Vec(-0.9, 1.0, 0), size = Vec(0.1, 2.0, 0.1), color = Vec(0.3, 0.3, 0.32), static = true }
  physics.box { pos = boardAt + Vec(0.9, 1.0, 0), size = Vec(0.1, 2.0, 0.1), color = Vec(0.3, 0.3, 0.32), static = true }
  physics.box { pos = boardAt + Vec(0, 1.7, 0), size = Vec(2.0, 1.1, 0.06), color = Vec(0.92, 0.9, 0.82), static = true }
  if sign and sign.add then sign.add { pos = boardAt + Vec(0, 2.55, 0), title = (board.props or {}).name or "Sort map", text = "which bin takes what", reach = 25 } end
end
local mapOpen, mapShown = false, ""
yard.mapOpen = function() return mapOpen end
yard.boardAt = function() return boardAt end -- tests (yard_rows.lua)
yard.garages = function() -- tests (yard_rows.lua, G327): each bay's name, level, place, taken
  local out = {}
  for _, g in ipairs(garages) do out[#out + 1] = { name = (g.props or {}).name or "garage", level = tonumber((g.props or {}).level) or 1, pos = W(g.pos), used = g.used } end
  return out
end
yard.mapRml = mapRml

-- ---- the office desk (G312): E buys the next yard level
yard.upgrade = function()
  local nxt = nextLevel()
  if not nxt then return "top" end
  if S.money < nxt.cost then return "poor", nxt end
  S.money = S.money - nxt.cost
  S.yardLevel = nxt.level
  buildBins()
  hook.Run("YardLevel", S.yardLevel)
  hook.Run("ToolBought", "yard_level_" .. S.yardLevel)
  return "ok", nxt
end
local deskSign
local function buildDesk()
  if not upgrade then return end
  local u = W(upgrade.pos)
  physics.box { pos = u + Vec(0, 0.5, 0), size = Vec(1.6, 1.0, 0.8), color = Vec(0.5, 0.35, 0.2), static = true }
  deskSign = sign and sign.add and sign.add { pos = u + Vec(0, 2.2, 0), title = "Yard office", text = "", reach = 20 }
  do
    useSpot { pos = u + Vec(0, 1.2, 0.8), size = Vec(1.4, 1, 0.6), name = "Yard office", reach = 2.5,
                   actions = { { id = "upgrade", label = "Upgrade the yard" } },
                   on = function()
                     local r, nxt = yard.upgrade()
                     local msg = r == "top" and "the yard is at its top level"
                       or r == "poor" and ("level %d costs $%d; you have $%.0f"):format(nxt.level, nxt.cost, S.money)
                       or ("level %d: %s"):format(nxt.level, nxt.adds or "")
                     if callout and callout.show then callout.show("yard.office", { pos = u + Vec(0, 2.4, 0), name = "Yard office", detail = msg, label = "office" }) end
                   end }
  end
end

-- ---- the garage computer (G308): the next vehicle that is not out yet, for its price
local function buildComputer()
  if not computer then return end
  local c = W(computer.pos)
  physics.box { pos = c + Vec(0, 0.5, 0), size = Vec(1.0, 1.0, 0.6), color = Vec(0.2, 0.2, 0.25), static = true }
  physics.box { pos = c + Vec(0, 1.25, 0), size = Vec(0.9, 0.5, 0.1), color = Vec(0.2, 0.7, 0.9), static = true }
    useSpot { pos = c + Vec(0, 1.2, 0.6), size = Vec(1, 1, 0.6), name = (computer.props or {}).name or "Garage computer", reach = 2.5,
                 actions = { { id = "spawn", label = "Vehicles: certificates and buying" } },
                 on = function()
                   -- G537: the vehicle shop (certificates.lua), its own screen
                   if shared.certificates and shared.certificates.open then shared.certificates.open(); return end
                   for _, e in ipairs(catalogue) do
                     if not spawned[e.kind] then
                       local ok, why = yard.bringOut(e.kind)
                       if callout and callout.show then
                         callout.show("yard.pc", { pos = c + Vec(0, 2, 0), name = e.kind, label = "computer",
                           detail = ok and "it waits in its bay" or ("%s; you have $%.0f"):format(tostring(why), S.money) })
                       end
                       return
                     end
                   end
                   if callout and callout.show then callout.show("yard.pc", { pos = c + Vec(0, 2, 0), name = "Garage", detail = "every vehicle is out (one copy each)", label = "computer" }) end
                 end }
end

-- ---- the paint stand (G448): E paints your pickup and aanhanger in the next company colours (company.lua, B.company)
local function buildPaintStand()
  if not (paintshop and shared.company and shared.company.next) then return end
  local p = W(paintshop.pos)
  local name = (paintshop.props or {}).name or "Paint stand"
  physics.box { pos = p + Vec(0, 0.45, 0), size = Vec(1.2, 0.9, 0.6), color = Vec(0.35, 0.36, 0.38), static = true }
  -- three tins on it: the scheme's colours (B.company), set again when it changes
  local tins = {}
  local function tinColours()
    local s = shared.company.scheme() or {}
    return { s.main or Vec(0.55, 0.56, 0.5), s.secondary or Vec(0.3, 0.3, 0.32), s.tertiary or Vec(0.85, 0.85, 0.82) }
  end
  for i, c in ipairs(tinColours()) do
    tins[i] = physics.box { pos = p + Vec(-0.4 + (i - 1) * 0.4, 1.02, 0), size = Vec(0.24, 0.24, 0.24), color = c, static = true }
  end
  local function signText() local s = shared.company.scheme() or {}; return s.name or "" end
  local ps = sign and sign.add and sign.add { pos = p + Vec(0, 2.0, 0), title = name, text = signText(), reach = 20 }
  hook.Add("CompanyPaint", "yard.paintstand", function()
    if ps and sign.text then sign.text(ps, name, signText()) end
    for i, c in ipairs(tinColours()) do
      if tins[i] and physics.setColor then physics.setColor(tins[i], c) end
    end
  end)
  useSpot { pos = p + Vec(0, 1.0, 0.7), size = Vec(1.2, 1, 0.6), name = name, reach = 2.5,
            actions = { { id = "paint", label = "Paint your vehicles" } },
            on = function()
              local ok, s = shared.company.next()
              local msg = ok and ("your vehicles are %s now"):format(s.name or s.key) or tostring(s)
              if callout and callout.show then callout.show("yard.paint", { pos = p + Vec(0, 2.3, 0), name = name, detail = msg, label = "paint" }) end
            end }
end

-- ---- the repair bay (G438): a pad with a sign; E mends your pickup (care.lua), towing it in when it is not on the pad
local function buildRepairBay()
  if not (repairBay and shared.care and shared.care.repair) then return end
  local p = W(repairBay.pos)
  local name = (repairBay.props or {}).name or "Repair bay"
  physics.box { pos = p + Vec(0, 0.01, 0), size = Vec(4.5, 0.02, 7.5), color = Vec(0.3, 0.42, 0.55), static = true }
  -- the tool chest: the Synty tool cabinet (G635 list, Kees 2026-12-13 "Synty assets everywhere"); a red box without the pack
  if shared.place then
    shared.place("SM_Prop_ToolCabinet_01", p + Vec(-3.0, 0, -2.2), 0, { pack = "POLYGON_Town", stand = Vec(0.9, 1.2, 0.6), color = Vec(0.75, 0.2, 0.15) })
  end
  if sign and sign.add then sign.add { pos = p + Vec(-3.0, 2.2, -2.2), title = name, text = useKey() .. ": repair your pickup", reach = 25 } end
  yard.repairAt = function() return p, repairBay.yaw or 90 end
  useSpot { pos = p + Vec(-3.0, 1.0, -1.5), size = Vec(1.0, 1.2, 0.6), name = name, reach = 2.5,
            actions = { { id = "repair", label = "Repair your pickup" } },
            on = function()
              local ok, msg = shared.care.repair(p, repairBay.yaw or 90)
              if callout and callout.show then callout.show("yard.repair", { pos = p + Vec(-3.0, 2.4, -2.2), name = name, detail = tostring(msg), label = "repair" }) end
            end }
end

-- ---- the crusher (G328): a press over a bin; E presses, at the bottom: dust, a crunch, and the bin is paid out
local crushers = {}
yard.crushers = crushers
local function buildCrushers()
  for _, e in ipairs(lv.entities) do
    if e.class == "crusher" then
      local p = e.props or {}
      local at = W(e.pos)
      local c = { at = at, name = p.name or "Crusher", bin = p.bin, top = tonumber(p.height) or 3.6, press = tonumber(p.press) or 1.1,
                  hold = tonumber(p.hold) or 0.5, rise = tonumber(p.rise) or 1.8, dust = p.dust or "dust,smoke,puff",
                  dustScale = tonumber(p.dust_scale) or 2, sound = p.sound or "event:impact.stone", volume = tonumber(p.volume) or 2, phase = "idle", t = 0 }
      local sz = vec3(p.size, Vec(4, 1.6, 3))
      local col = vec3(p.color, Vec(0.85, 0.7, 0.15))
      for _, sx in ipairs { -1, 1 } do for _, sy in ipairs { -1, 1 } do
        physics.box { pos = at + Vec(sx * (sz.x / 2 + 0.3), (c.top + 1.2) / 2, sy * (sz.z / 2 + 0.3)), size = Vec(0.4, c.top + 1.2, 0.4), color = col * 0.7, static = true }
      end end
      physics.box { pos = at + Vec(0, c.top + 1.3, 0), size = Vec(sz.x + 1.0, 0.5, sz.z + 1.0), color = col * 0.7, static = true }
      c.plate = physics.box { pos = at + Vec(0, c.top, 0), size = Vec(sz.x - 0.3, 0.3, sz.z - 0.3), color = col, static = true }
      c.rod = physics.box { pos = at + Vec(0, c.top + 0.6, 0), size = Vec(0.3, 1.2, 0.3), color = col * 0.5, static = true }
      c.snd = audio and audio.sound and audio.sound(c.sound) or nil
      do
        useSpot { pos = at + Vec(0, 1.0, sz.z / 2 + 1.2), size = Vec(0.9, 1.2, 0.5), name = c.name, reach = 2.5,
                       actions = { { id = "press", label = "Press the " .. (c.bin or "bin"):lower() } },
                       on = function() if c.phase == "idle" then c.phase, c.t = "down", 0 end end }
      end
      crushers[#crushers + 1] = c
    end
  end
end

-- ---- your pickup: parked on the town's road; the yard's own stands in garage 1. E drives you and the bed's load.
local TOWN_PICKUP = Y.townPickup or { pos = Vec(184, 0, 9), bed = Vec(2, 0.2, 3) }
local townBed -- { centre, size } of the town pickup's bed
-- G661: Leo hands you the pickup's keys at the yard (yard_intro.lua), not the foreman as he leaves
local function leoGives()
  local o = khy.option("yard_intro")
  if o == "off" or S.yardIntroDone or (B.yardIntro or {}).givesPickup == false then return false end
  return not (khy.proofRun and khy.proofRun()) or o == "1" or o == "on" -- (G654: not in a test or proof run unless asked)
end
local function hasPickup() return (S.vehicles and S.vehicles.pickup) or (S.foremanGone and not leoGives()) end
local function bedPieces(centre, size)
  if not carry then return {} end
  local half = Vec(size.x / 2 + 0.1, 0, size.z / 2 + 0.1)
  return carry.inside(centre - half - Vec(0, 0.4, 0), centre + half + Vec(0, 3, 0))
end
-- Move what lies in one bed to the other (picked up and put down where it lay, relative to the bed)
local function carryLoad(fromC, fromSize, toC)
  local moved, kg = 0, 0
  if carry.held and carry.held() then carry.drop() end
  for _, p in ipairs(bedPieces(fromC, fromSize)) do
    if carry.pickUp(p.body) and carry.place(toC + (p.pos - fromC) + Vec(0, 0.1, 0)) then moved = moved + 1; kg = kg + p.mass end
  end
  return moved, kg
end

local function buildGround()
  local M = audio and audio.materials() or {}
  local gp = ground and W(ground.pos) or OFF + Vec(-6, 0, -72)
  local gs = nums(ground and (ground.props or {}).size or "120 50")
  physics.box { pos = gp + Vec(0, -0.25, 0), size = Vec(gs[1] or 120, 0.5, gs[2] or 50), color = Vec(0.42, 0.40, 0.36), material = M.Stone or 0, static = true }
  -- G674: grass round it, `skirt` m out each side, so the yard does not float in the void before town 1 (whose ground
  -- reaches here) is built (BUILD on 2059f887c, seen from above). 2 cm under the yard's floor and town 1's grass (both
  -- top 0): where they lie it is hidden under them, no two tops fighting.
  -- (Not with KHY_OPTION_TOWN_LAYOUT=old: the old town's verge and pond lie there, under 0.)
  local sk = Y.skirt or 80
  if sk > 0 and khy.option("town_layout") ~= "old" then
    physics.box { pos = gp + Vec(0, -0.27, 0), size = Vec((gs[1] or 120) + 2 * sk, 0.5, (gs[2] or 50) + 2 * sk), color = Vec(0.48, 0.62, 0.28),
                  material = M.Grass or M.Stone or 0, static = true }
  end
end

local function realPickup()
  if shared.pickup and shared.pickup.spawn then shared.pickup.spawn() end
  return shared.pickup and shared.pickup.id and shared.pickup.id() ~= nil
end
local function build()
  if built then return end
  built = true
  buildGround()
  buildBins()
  local errors, w, d = parkingCheck()
  for _, g in ipairs(garages) do
    local at = W(g.pos)
    physics.box { pos = Vec(at.x, 0.02, at.z), size = Vec(w or 3, 0.04, d or 6), color = Vec(0.35, 0.36, 0.38), static = true }
  end
  yard.parkingErrors = errors
  if #errors == 0 then print(("yard.lua: parking check: every vehicle fits (%d bays for %d vehicles)"):format(#garages, #catalogue))
  else for _, e in ipairs(errors) do print("yard.lua: parking check FAILED: " .. e) end end
  buildDesk()
  buildComputer()
  buildPaintStand()
  buildRepairBay()
  buildCrushers()
  buildBoard()
  for _, e in ipairs(catalogue) do -- the free pickup, garage 1 (a stand-in: not when your real one drives, pickup.lua)
    if priceOf(e.kind) == 0 and not (e.kind == "Pickup" and (leoGives() or realPickup())) then spawnVehicle(e) end
  end
  print(("yard.lua: the yard stands at (%.0f, %.0f): %d bins at yard level %d"):format(OFF.x, OFF.z, #binState, S.yardLevel))
  hook.Run("YardBuilt")
end
yard.build = build

local function arriveAt()
  local a = arrive and W(arrive.pos) or (OFF + Vec(-30, 0, -62))
  return a, arrive and vec3((arrive.props or {}).facing, Vec(0, 0, -1)) or Vec(0, 0, -1)
end
yard.arriveAt = arriveAt -- where you stand coming in, and your facing (yard_intro.lua puts Leo there)
-- Go to the yard: build it the first time; you stand at its arrive spot (by the pickup when you came in it)
yard.enter = function(byPickup)
  if not S.yardAccess then
    print("yard.lua: no yard without the contractor's waiver (S.yardAccess)")
    return false, "sign the contractor's waiver first"
  end
  build()
  yard.placeShop()
  local at, facing = arriveAt()
  local v = byPickup and spawned.Pickup
  if v then at, facing = v.rear + Vec(-1.8, 0, 0), Vec(1, 0, 0) end
  player.teleport(at, facing)
  yard.here = true
  print("yard.lua: you are at the yard")
  hook.Run("YardEntered")
  return true
end

-- The trip (G304): town pickup -> yard pickup and back, with the load
yard.townBed = function() return townBed end -- tests
yard.trip = function(to)
  if not hasPickup() then return false, "no pickup yet" end
  if to == "yard" then
    if not S.yardAccess then return false, "sign the contractor's waiver first" end
    build()
    local v = spawned.Pickup
    local moved, kg = 0, 0
    if v and townBed then moved, kg = carryLoad(townBed.centre, townBed.size, v.centre) end
    yard.enter(true)
    print(("yard.lua: drove to the yard with %d pieces, %.0f kg"):format(moved, kg))
    hook.Run("YardTrip", "yard", moved, kg)
    return true, moved, kg
  end
  local v = spawned.Pickup
  local moved, kg = 0, 0
  if v and townBed then moved, kg = carryLoad(v.centre, v.size, townBed.centre) end
  if shared.buildTown then shared.buildTown() end
  -- beside your pickup where it parks (town 1: on the street where you arrive, pickup.lua), else the old town's spot
  local home, hy
  if shared.pickup and shared.pickup.home then home, hy = shared.pickup.home() end
  if home and not townBed then
    local r = math.rad(hy or 0)
    player.teleport(home + Vec(math.cos(r), 0, -math.sin(r)) * 2.4, Vec(math.sin(r), 0, math.cos(r)))
  else
    player.teleport(TOWN_PICKUP.pos + Vec(0, 0, 2.4), Vec(0, 0, -1))
  end
  yard.here = false
  print(("yard.lua: drove to town with %d pieces, %.0f kg"):format(moved, kg))
  hook.Run("YardTrip", "town", moved, kg)
  return true, moved, kg
end

-- The pickup on the town's road (built with the town): a parked stand-in with a bed you load, E drives
local function buildTownPickup()
  if townBed or realPickup() then return end -- the real one drives (pickup.lua); this stand-in is for without it
  local p, bed = TOWN_PICKUP.pos, TOWN_PICKUP.bed or Vec(2, 0.2, 3)
  local col = Vec(0.2, 0.45, 0.8)
  -- along the road (+x): the cab at +x, the bed behind it
  local len = bed.z + 2.2
  physics.box { pos = p + Vec(0, 0.75, 0), size = Vec(len, 0.5, bed.x + 0.2), color = col * 0.8, static = true }
  physics.box { pos = p + Vec(len / 2 - 0.9, 1.6, 0), size = Vec(1.6, 1.3, bed.x + 0.2), color = col, static = true }
  for _, wx in ipairs { -1, 1 } do for _, wz in ipairs { -1, 1 } do
    physics.box { pos = p + Vec(wx * (len / 2 - 0.9), 0.4, wz * (bed.x / 2 + 0.15)), size = Vec(0.8, 0.8, 0.3), color = Vec(0.1, 0.1, 0.1), static = true }
  end end
  local rear = p.x - len / 2 + 0.05
  local centre = Vec(rear + bed.z / 2 + 0.1, 1.4, p.z)
  physics.box { pos = Vec(centre.x, 1.1, p.z), size = Vec(bed.z, bed.y, bed.x), color = col * 0.6, static = true }
  for _, s in ipairs { 1, -1 } do
    physics.box { pos = Vec(centre.x, 1.25, p.z + s * (bed.x / 2 + 0.05)), size = Vec(bed.z, 0.6, 0.1), color = col, static = true }
  end
  physics.box { pos = Vec(rear + bed.z + 0.15, 1.25, p.z), size = Vec(0.1, 0.6, bed.x), color = col, static = true }
  townBed = { centre = centre, size = Vec(bed.z, bed.y, bed.x) }
  townBed.sign = sign and sign.add and sign.add { pos = p + Vec(0, 3.0, 0), title = "Your pickup", text = "", reach = 25 }
  do
    useSpot { pos = p + Vec(len / 2 - 0.9, 1.2, -(bed.x / 2 + 0.6)), size = Vec(1.0, 1.2, 0.6), name = "Your pickup", reach = 2.6,
                   actions = { { id = "drive", label = "Drive to the yard" } },
                   on = function()
                     local ok, why = yard.trip("yard")
                     if not ok and callout and callout.show then callout.show("yard.trip", { pos = p + Vec(0, 2.4, 0), name = "Your pickup", detail = why, label = "pickup" }) end
                   end }
  end
  print(("yard.lua: your pickup is parked on the town's road at (%.0f, %.0f)"):format(p.x, p.z))
end
hook.Add("TownBuilt", "yard.pickup", function() if hasPickup() then buildTownPickup() end end)
hook.Add("YardBuilt", "yard.pickupBack", function()
  local v = spawned.Pickup
  if not v then return end
  useSpot { pos = v.rear + Vec(-1.8, 1.2, 1.5), size = Vec(0.6, 1.2, 1.0), name = "Your pickup", reach = 2.6,
                 actions = { { id = "drive", label = "Drive to town" } },
                 on = function() yard.trip("town") end }
end)
-- The foreman's goodbye gives you the pickup (G322: "basic hammer, magnet, free pickup"); with G661 Leo does, at the yard
hook.Add("ForemanBye", "yard.pickupGift", function(step)
  if step == "gone" and not leoGives() then
    S.vehicles = S.vehicles or {}
    S.vehicles.pickup = true
    if shared.town and #shared.town > 0 then buildTownPickup() end
  end
end)
hook.Add("TownEntered", "yard.pickupHere", function() if hasPickup() then buildTownPickup() end end)
hook.Add("TownEntered", "yard.shop", function() yard.placeShop() end) -- after town.lua took it along (G303)
-- KHY_OPTION_YARD=1 starts at the yard (to try it without the trip)
hook.Add("Init", "yard.option", function()
  if khy.option("yard") == "1" then timer.Simple(0.1, function() S.yardAccess = true; yard.enter() end) end
end)
hook.Add("PlayMode", "yard", function(mode) if mode == "yard" then yard.enter() end end)

-- Every frame: beds tilt, signs say what lies where, auto sorters cash out, the press moves, the map opens near its board
local sortClock = 0
local bottomY = 0.4
hook.Add("Think", "yard", function(dt)
  dt = dt or 1 / 60
  if shared.interact then
    for _, s in ipairs(spots) do
      shared.interact.offer(s.key, s.pos, s.reach, s.label)
      if shared.interact.pressed(s.key) then s.on() end
    end
  end
  if townBed and townBed.sign and sign then
    local kg = 0
    for _, p in ipairs(bedPieces(townBed.centre, townBed.size)) do kg = kg + p.mass end
    sign.text(townBed.sign, "Your pickup", ("load %.0f / 500 kg: %s at the door drives to the yard"):format(kg, useKey()))
  end
  if not built then return end
  for _, v in pairs(spawned) do
    if not v.fleet then -- (a truck to drive has its own: fleet.lua)
      local goal = v.tipped and v.tilt or 0
      if v.tiltNow ~= goal then
        local step = v.tiltSpeed * dt
        v.tiltNow = v.tiltNow < goal and math.min(goal, v.tiltNow + step) or math.max(goal, v.tiltNow - step)
        physics.motor(v.hinge, "position", v.tiltNow, v.tipForce)
      end
      local kg, pay = load(v)
      if sign and v.sign then sign.text(v.sign, v.kind, ("load %.0f / %.0f kg, pays about $%.2f sorted"):format(kg, v.capacity, pay)) end
    end
  end
  for _, b in ipairs(binState) do
    if sign and b.sign then
      local _, total, unpaid = binContents(b)
      sign.text(b.sign, b.name, ("pays $%.2f%s"):format(total, unpaid > 0 and (", %.0f kg belongs in another bin"):format(unpaid) or ""))
    end
  end
  sortClock = sortClock + dt
  if sortClock >= 3 then
    sortClock = 0
    for _, b in ipairs(binState) do if b.auto then yard.cash(b) end end
  end
  for _, c in ipairs(crushers) do
    if c.phase ~= "idle" then
      c.t = c.t + dt
      local y = c.top
      if c.phase == "down" then
        local k = math.min(1, c.t / c.press)
        y = c.top - (c.top - bottomY) * k * k
        if k >= 1 then
          c.phase, c.t = "hold", 0
          for name in tostring(c.dust):gmatch("[^,%s]+") do
            if fx and fx.play and fx.play(name, c.at + Vec(0, 1.7, 0), { scale = c.dustScale, floor = 1.6 }) then break end
          end
          if c.snd and audio.play then audio.play(c.snd, { pos = c.at + Vec(0, 1, 0), volume = c.volume }) end
          local paid = 0
          for _, b in ipairs(binState) do if b.name == c.bin then paid = paid + yard.cash(b) end end
          print(("yard.lua: the crusher pressed the %s, paid $%.2f"):format(c.bin or "?", paid))
        end
      elseif c.phase == "hold" then
        y = bottomY
        if c.t >= c.hold then c.phase, c.t = "up", 0 end
      else
        local k = math.min(1, c.t / c.rise)
        y = bottomY + (c.top - bottomY) * k
        if k >= 1 then c.phase = "idle" end
      end
      physics.setPosition(c.plate, c.at + Vec(0, y, 0))
      physics.setPosition(c.rod, c.at + Vec(0, y + 0.75, 0))
    end
  end
  if mapDoc and boardAt then -- (boardAt: the board is built)
    local p = player.position()
    local near = Vec(p.x - boardAt.x, 0, p.z - boardAt.z):length() <= boardNear
    if near then
      local rml = mapRml()
      if rml ~= mapShown then mapShown = rml; ui.rml(mapDoc, "rows", rml) end
    end
    if near ~= mapOpen then
      mapOpen = near
      ui.property(mapDoc, "map", "display", near and "block" or "none")
    end
  end
  if deskSign and sign then
    local nxt = nextLevel()
    sign.text(deskSign, ("Yard level %d, $%.2f"):format(S.yardLevel, S.money),
      nxt and ("next: level %d for $%d: %s"):format(nxt.level, nxt.cost, nxt.adds or "") or "top level")
  end
end)
