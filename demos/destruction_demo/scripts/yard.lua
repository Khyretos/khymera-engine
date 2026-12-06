-- yard.lua: the recycling yard loop, in data (G303 G308 G311 G312). levels/yard.level.json (editor Level panel):
--   garage    pos = where a spawned vehicle stands            (props name)
--   computer  pos = the garage computer; E opens its list     (props name)
--   vehicle   a catalogue entry, not placed: kind, capacity (kg), bed "w h d", tilt (deg), tiltSpeed (deg/s, 8), tipForce (N.m), cost ($), color "r g b"
--   bin       pos; props name, size "w h d", prices "material=$ per kg,...", color. A bin pays only for the
--             materials in its prices ("bins that pay by material"); the rest stays in the bin, unpaid.
-- (vehicle prop tipForce, N.m, is the hinge motor's strength: a tipper with a big load needs about capacity x 2000.)
-- A vehicle has a chassis, a bed on a hinge, and a capacity: its sign shows the load (kg of pieces lying on the bed)
-- against the capacity and what the load is worth in the bins' best prices. E at the bed tips it; E again lowers it.
-- The load limit closes a lid over the bed when it is full (v.lid), so loading really stops. One copy of each kind (a second one is bought, not spawned). Driving is not here: it needs the Synty vehicle models
-- (vehicle.spawn); the vehicle stands where the garage computer put it and can be pushed by a tow of the bed's tilt.
-- Pieces are counted with breakable.flying(0, true) (every loose piece: pos, mass, breakable id); a breakable's material is
-- what this script was told when the demo built it (shared.yardMaterials[id], set by material_site.lua).

shared.yardMaterials = shared.yardMaterials or {}

local function nums(s) local t = {} for v in tostring(s or ""):gmatch("[-%d%.]+") do t[#t + 1] = tonumber(v) end return t end
local function vec3(s, d) local n = nums(s) return Vec(n[1] or d.x, n[2] or d.y, n[3] or d.z) end

local okLv, lv = pcall(blockout.read, "levels/yard.level.json")
if not (okLv and lv and lv.entities) then return end

local garages, computer, catalogue, bins, levels, upgrade = {}, nil, {}, {}, {}, nil
for _, e in ipairs(lv.entities) do
  local p = e.props or {}
  if e.class == "garage" then garages[#garages + 1] = e
  elseif e.class == "computer" then computer = e
  elseif e.class == "vehicle" then catalogue[#catalogue + 1] = p
  elseif e.class == "bin" then bins[#bins + 1] = e
  elseif e.class == "yardlevel" then levels[#levels + 1] = { level = tonumber(p.level) or (#levels + 2), cost = tonumber(p.cost) or 0, text = p.text or "" }
  elseif e.class == "upgrade" then upgrade = e end
end

-- prices: "wood=0.3,iron=1.2" ($ per kg), or "balance" / "balance:iron,wood" = the Kreative Destruction game's own
-- B.price table (shared.balance.price, 00_balance.lua; its payout also multiplies a size bonus, not done here) for
-- all or only the listed materials, so the yard slots into that game without a second price list.
local function priceTable(s)
  local t = {}
  if tostring(s or ""):sub(1, 7) == "balance" then
    local B = shared.balance
    local only = {}
    for m in tostring(s):sub(9):gmatch("%a+") do only[m] = true end
    for m, v in pairs(B and B.price or {}) do if next(only) == nil or only[m] then t[m] = v end end
    return t
  end
  for m, v in tostring(s or ""):gmatch("(%a+)=([%d%.]+)") do t[m] = tonumber(v) end
  return t
end

local function pieces()
  local ok, list = pcall(breakable.flying, 0, true)
  return ok and list or {}
end

-- ---- the yard's level (G312): a bin entity with prop level = n is built when the yard reaches level n; prop auto = 1
-- makes it a sorter that cashes itself out. "yardlevel" entities (level, cost, text) are the upgrade steps; the
-- "upgrade" entity is the office desk: E buys the next step if there is money (props money = starting money).
table.sort(levels, function(a, b) return a.level < b.level end)
local yardLevel = 1
local money = tonumber(upgrade and (upgrade.props or {}).money) or 0

-- ---- bins: a floor and four walls; the sign shows what lies in it and what it would pay
local binState, builtBin = {}, {}
local buildBin
local function buildBins()
  for i, e in ipairs(bins) do
    if not builtBin[i] and (tonumber((e.props or {}).level) or 1) <= yardLevel then buildBin(i, e) end
  end
end
buildBin = function(i, e)
  local p = e.props or {}
  local size = vec3(p.size, Vec(4, 1.6, 3))
  local c = vec3(p.color, Vec(0.4, 0.4, 0.4))
  local x, z = e.pos.x, e.pos.z
  physics.box { pos = Vec(x, 0.05, z), size = Vec(size.x, 0.1, size.z), color = c, static = true }
  for _, w in ipairs { { 0, 1, size.x, 0.2 }, { 0, -1, size.x, 0.2 } } do
    physics.box { pos = Vec(x, size.y / 2, z + w[2] * (size.z / 2)), size = Vec(size.x, size.y, 0.2), color = c, static = true }
  end
  for _, s in ipairs { 1, -1 } do
    physics.box { pos = Vec(x + s * (size.x / 2), size.y / 2, z), size = Vec(0.2, size.y, size.z), color = c, static = true }
  end
  builtBin[i] = true
  local b = { name = p.name or ("Bin " .. i), pos = e.pos, size = size, prices = priceTable(p.prices), auto = p.auto == "1" or p.auto == 1,
                  sign = sign and sign.add and sign.add { pos = Vec(x, size.y + 1.0, z), title = p.name or "Bin", text = "empty", reach = 20 } }
  binState[#binState + 1] = b
  if interact and interact.add then
    interact.add { pos = Vec(b.pos.x, 1.0, b.pos.z + b.size.z / 2 + 0.6), size = Vec(0.8, 1.2, 0.5), name = b.name, reach = 2.5,
                   actions = { { id = "cash", label = "Cash out the " .. b.name:lower() } },
                   on = function() shared.yard.cash(b) end }
  end
end

local function inside(b, pos)
  return math.abs(pos.x - b.pos.x) < b.size.x / 2 and math.abs(pos.z - b.pos.z) < b.size.z / 2 and pos.y < b.size.y + 1.5
end

-- what a bin holds: kg per material and the money the bin pays for it
local function binContents(b)
  local kg, total, unpaid, ids = {}, 0, 0, {}
  for _, pc in ipairs(pieces()) do
    if inside(b, pc.pos) then
      local m = shared.yardMaterials[pc.breakable] or "?"
      kg[m] = (kg[m] or 0) + pc.mass
      local price = b.prices[m]
      if price then total = total + pc.mass * price ids[pc.breakable] = true else unpaid = unpaid + pc.mass end
    end
  end
  return kg, total, unpaid, ids
end

shared.yard = { binContents = binContents, bins = binState, money = function() return money end, level = function() return yardLevel end }
shared.yard.cash = function(b)
  local _, total, _, ids = binContents(b)
  for id in pairs(ids) do pcall(breakable.remove, id) end
  money = money + total
  if total > 0 and callout and callout.show then
    callout.show("yard.cash." .. b.name, { pos = Vec(b.pos.x, 2.5, b.pos.z), name = string.format("+$%.0f", total), detail = "paid for what this bin takes", label = b.name })
  end
  return total
end
buildBins()

-- the office desk: E buys the next yard level (G312)
shared.yard.upgrade = function()
  local nxt
  for _, l in ipairs(levels) do if l.level > yardLevel then nxt = l break end end
  if not nxt then return "top" end
  if money < nxt.cost then return "poor", nxt end
  money = money - nxt.cost
  yardLevel = nxt.level
  buildBins()
  return "ok", nxt
end
if upgrade and interact and interact.add then
  local u = upgrade.pos
  physics.box { pos = Vec(u.x, 0.5, u.z), size = Vec(1.6, 1.0, 0.8), color = Vec(0.5, 0.35, 0.2), static = true }
  local deskSign = sign and sign.add and sign.add { pos = Vec(u.x, 2.2, u.z), title = "Yard office", text = "", reach = 20 }
  interact.add { pos = Vec(u.x, 1.2, u.z + 0.8), size = Vec(1.4, 1, 0.6), name = "Yard office", reach = 2.5,
                 actions = { { id = "upgrade", label = "Upgrade the yard" } },
                 on = function()
                   local r, nxt = shared.yard.upgrade()
                   local msg = r == "top" and "the yard is at its top level" or r == "poor" and string.format("level %d costs $%d; you have $%.0f", nxt.level, nxt.cost, money) or ("level " .. nxt.level .. ": " .. nxt.text)
                   callout.show("yard.office", { pos = Vec(u.x, 2.4, u.z), name = "Yard office", detail = msg, label = "office" })
                 end }
  hook.Add("Think", "yard.office", function()
    local nxt
    for _, l in ipairs(levels) do if l.level > yardLevel then nxt = l break end end
    if deskSign then
      sign.text(deskSign, string.format("Yard level %d, $%.0f", yardLevel, money), nxt and string.format("next: level %d for $%d: %s", nxt.level, nxt.cost, nxt.text) or "top level")
    end
  end)
end

-- an auto sorter (bin prop auto = 1) cashes itself out every few seconds: drive in, everything is taken out and paid
timer.Create("yard.sorters", 3, 0, function()
  for _, b in ipairs(binState) do if b.auto then shared.yard.cash(b) end end
end)

-- ---- vehicles: chassis + hinged bed, capacity, tip
local spawned = {}   -- kind -> vehicle
shared.yard.vehicles = spawned
local spawnVehicle
shared.yard.bringOut = function(kind) for _, e in ipairs(catalogue) do if e.kind == kind then local cost = tonumber(e.cost) or 0 if cost <= money then money = money - cost return spawnVehicle(e) end return false end end end
shared.yard.tip = function(kind)
  local v = spawned[kind]
  if not v then return end
  v.tipped = not v.tipped -- the bed then rises or sinks at v.tiltSpeed deg/s (Think below), not in one snap that would fling the load
end
local function best(kind) local m = 0 for _, b in ipairs(binState) do for _, v in pairs(b.prices) do m = math.max(m, v) end end return m end

function spawnVehicle(entry)
  local kind = entry.kind
  if spawned[kind] then return false end
  local garage
  for _, gg in ipairs(garages) do if not gg.used then garage = gg gg.used = true break end end
  if not garage then return false end -- every garage is taken (more garages come with the yard levels: add garage entities)
  local bed = vec3(entry.bed, Vec(2, 0.2, 3))
  local col = vec3(entry.color, Vec(0.5, 0.5, 0.5))
  local g = garage.pos
  local chassisLen = bed.z + 2.2
  local chassis = physics.box { pos = Vec(g.x, 0.75, g.z), size = Vec(bed.x + 0.2, 0.5, chassisLen), color = col * 0.8, static = true }
  physics.box { pos = Vec(g.x, 1.6, g.z + chassisLen / 2 - 0.9), size = Vec(bed.x + 0.2, 1.3, 1.6), color = col, static = true } -- cab
  for _, wx in ipairs { -1, 1 } do for _, wz in ipairs { -1, 1 } do
    physics.box { pos = Vec(g.x + wx * (bed.x / 2 + 0.15), 0.4, g.z + wz * (chassisLen / 2 - 0.9)), size = Vec(0.3, 0.8, 0.8), color = Vec(0.1, 0.1, 0.1), static = true }
  end end
  local rear = g.z - chassisLen / 2 + 0.05
  for _, s in ipairs { 1, -1 } do -- side rails (the bed's walls stay on the chassis)
    physics.box { pos = Vec(g.x + s * (bed.x / 2 + 0.05), 1.25, rear + bed.z / 2 + 0.1), size = Vec(0.1, 0.6, bed.z), color = col, static = true }
  end
  physics.box { pos = Vec(g.x, 1.25, rear + bed.z + 0.15), size = Vec(bed.x, 0.6, 0.1), color = col, static = true } -- headboard
  local bedBody = physics.box { pos = Vec(g.x, 1.1, rear + bed.z / 2 + 0.1), size = bed, color = col * 0.6, density = 300, friction = 0.15 }
  local hinge = physics.joint { type = "hinge", a = chassis, b = bedBody, pos = Vec(g.x, 1.0, rear), axis = Vec(1, 0, 0), min = 0, max = tonumber(entry.tilt) or 45 }
  local v = { kind = kind, tiltSpeed = tonumber(entry.tiltSpeed) or 8, tiltNow = 0, tipForce = tonumber(entry.tipForce) or 1000000, capacity = tonumber(entry.capacity) or 500, bed = bedBody, hinge = hinge, tipped = false, size = bed,
              centre = Vec(g.x, 1.4, rear + bed.z / 2 + 0.1), tilt = tonumber(entry.tilt) or 45,
              sign = sign and sign.add and sign.add { pos = Vec(g.x, 3.0, g.z), title = kind, text = "", reach = 25 } }
  -- the load limit stops loading: when the bed holds its capacity a red lid closes just over the load (a thin glass
  -- plate, static) so more pieces bounce off; it opens when the bed is tipped or the load falls to 90%.
  v.lid = physics.box { pos = Vec(g.x, -50, g.z), size = Vec(bed.x, 0.1, bed.z), color = Vec(1, 0.15, 0.1), glass = true, static = true }
  v.lidOn = false
  spawned[kind] = v
  if interact and interact.add then
    interact.add { pos = Vec(g.x, 1.3, rear - 0.6), size = Vec(1.2, 1.0, 0.6), name = kind .. " bed", reach = 2.5,
                   actions = { { id = "tip", label = "Tip / lower the bed" } },
                   on = function() shared.yard.tip(kind) end }
  end
  return true
end

-- What lies in a vehicle's bed column: `inBed` (below the bed's rim, or below the lid when it is closed), `above` (higher up
-- in the column, up to COLUMN m: on its way in, or lying on the lid) and the worth of the bed's load.
local COLUMN = 6
local function load(v)
  local inBed, above, worth, top = 0, 0, 0, 0
  local rim = v.lidOn and v.lidY or (v.centre.y + 0.5)
  for _, pc in ipairs(pieces()) do
    local d = pc.pos - v.centre
    if math.abs(d.x) < v.size.x / 2 + 0.15 and math.abs(d.z) < v.size.z / 2 + 0.15 and d.y > -0.5 and d.y < COLUMN then
      if pc.pos.y < rim then
        inBed = inBed + pc.mass
        top = math.max(top, pc.pos.y + (pc.radius or 0))
        local m = shared.yardMaterials[pc.breakable]
        for _, b in ipairs(binState) do if m and b.prices[m] then worth = worth + pc.mass * b.prices[m] break end end
      else
        above = above + pc.mass
      end
    end
  end
  return inBed, worth, top, above
end

-- the garage computer: one list, one press spawns the next kind that is not out yet
if computer and interact and interact.add then
  local c = computer.pos
  physics.box { pos = Vec(c.x, 0.5, c.z), size = Vec(1.0, 1.0, 0.6), color = Vec(0.2, 0.2, 0.25), static = true }
  physics.box { pos = Vec(c.x, 1.25, c.z), size = Vec(0.9, 0.5, 0.1), color = Vec(0.2, 0.7, 0.9), static = true }
  interact.add { pos = Vec(c.x, 1.2, c.z + 0.6), size = Vec(1, 1, 0.6), name = (computer.props or {}).name or "Garage computer", reach = 2.5,
                 actions = { { id = "spawn", label = "Bring out the next vehicle" } },
                 on = function()
                   for _, e in ipairs(catalogue) do
                     if not spawned[e.kind] then
                       if (tonumber(e.cost) or 0) > money and (tonumber(e.cost) or 0) > 0 then
                         callout.show("yard.pc", { pos = Vec(c.x, 2, c.z), name = e.kind, detail = string.format("costs $%s; you have $%.0f", e.cost, money), label = "computer" })
                       else
                         money = money - (tonumber(e.cost) or 0)
                         spawnVehicle(e)
                       end
                       return
                     end
                   end
                   callout.show("yard.pc", { pos = Vec(c.x, 2, c.z), name = "Garage", detail = "every vehicle is out (one copy each)", label = "computer" })
                 end }
end
if catalogue[1] and (catalogue[1].cost == "0" or catalogue[1].cost == 0) then spawnVehicle(catalogue[1]) end -- the free pickup stands in garage 1 from the start

hook.Add("Think", "yard.signs", function(dt)
  for _, v in pairs(spawned) do
    local goal = v.tipped and v.tilt or 0
    if v.tiltNow ~= goal then
      local step = v.tiltSpeed * (dt or 1 / 60)
      v.tiltNow = v.tiltNow < goal and math.min(goal, v.tiltNow + step) or math.max(goal, v.tiltNow - step)
      physics.motor(v.hinge, "position", v.tiltNow, v.tipForce)
    end
    local kg, worth, top, above = load(v)
    -- A hard cap: the lid closes as soon as the bed's load PLUS what is on its way in would pass the capacity, so the
    -- bed never holds more than capacity (kg is what is under the lid). It opens when the bed is tipped, or when the
    -- column holds no more than 90% of the capacity again. Capacity is the vehicle entity's prop (editable in the editor).
    local total = kg + above
    local want = not v.tipped and (total > v.capacity or (v.lidOn and total > v.capacity * 0.9))
    if want and not v.lidOn then
      v.lidY = math.max(v.centre.y + 0.5, top + 0.15)
      physics.setPosition(v.lid, Vec(v.centre.x, v.lidY, v.centre.z))
      v.lidOn = true
    elseif not want and v.lidOn then
      physics.setPosition(v.lid, Vec(v.centre.x, -50, v.centre.z))
      v.lidOn = false
    end
    v.loadKg = kg
    v.maxKg = math.max(v.maxKg or 0, kg)
    if sign and v.sign then sign.text(v.sign, v.kind .. (v.lidOn and " (FULL: closed)" or ""), string.format("load %.0f / %.0f kg, worth about $%.0f", kg, v.capacity, worth)) end
  end
  for _, b in ipairs(binState) do
    if sign and b.sign then
      local kg, total, unpaid = binContents(b)
      sign.text(b.sign, b.name, string.format("pays $%.0f%s", total, unpaid > 0 and string.format(", %.0f kg not taken", unpaid) or ""))
    end
  end
end)
