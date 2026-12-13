-- tool_haul.lua: your tools travel in the pickup (G662, Kees 13 Dec 06:12 story v2: "take tools from the tool shed into the
-- pickup, drive to the first house"; early on you have no tool upgrade or tool vehicle, so the barrow and the tools ride in
-- the pickup's bed).
--
-- When Leo hands you the pickup's keys at the yard (yard_intro.lua, hook "PickupGiven"), the tools you own go into the
-- yard's tool shed: they leave your belt and your hands (the magnet stays on you). The shed stands across from your pickup
-- (B.toolHaul.shed); each tool lies on its bench as a real piece you pick up and carry (carry.lua: it is a loose breakable
-- that wears the tool's own model and does not break). Put them in the pickup's bed: they lie there and ride along as the
-- bed's load (G449). At the first house, take them out and put them down anywhere near the house (B.toolHaul.dropRadius m
-- of it): each one is back on your belt as you let go of it near there (or on the base's tool wall, when your belt is full).
--
-- The first house: B.toolHaul.to = "town1" (level 2 is town 1, Kees story v2: its first lot, the one marked first in
-- levels/town1.layout.json, down the yard avenue from the yard) or "base" (the base office at the tutorial site).
-- Town 1 is built as the tools are all in the bed (you are about to drive there), when it is not yet.
-- Saved: S.toolHaul = { stage = "shed" | "loaded" | "done", tools = {id, ...}, carried = {id = true}, tool }. The pieces are not
-- saved: a game loaded before "done" lays them on the shed's bench again.
-- Hooks: "ToolHaul" (stage, n): "shed" as the tools go in, "loaded" when every one lies in the bed, "unloaded" per tool
-- put down at the house (n left), "done".
-- KHY_OPTION_TOOL_HAUL=0: the before (the tools stay on you when Leo gives the keys). Proof: tests/tool_haul.lua.
if khy.option("tool_haul") == "0" then return end
if not (breakable and breakable.box and carry and carry.inside and materials and materials.define) then return end

local B, S, A = shared.balance, shared.state, shared.assets
B.toolHaul = B.toolHaul or {
  shed = { model = "SM_Bld_GardenShed_01", pack = "POLYGON_Town", at = Vec(-5.5, 0, 3.0), -- (across, -, ahead) from where you come in
           stand = Vec(2.3, 2.4, 2.5), color = Vec(0.5, 0.38, 0.26) },
  bench = { ahead = 1.9, size = Vec(2.0, 0.75, 0.6), color = Vec(0.45, 0.33, 0.22) }, -- in front of the shed's door side
  to = "town1",         -- the first house: "town1" (town 1's first lot) or "base" (site_base.lua, the tutorial site)
  houseAt = Vec(-10, 0, -2), -- to = "base" without the base office (no Synty pack): where site.level.json puts the office
  dropRadius = 14,      -- m from the first house: a tool put down within it is unloaded
  every = 0.25,         -- s between looks at where the tools lie
  density = { min = 200, max = 12000 }, -- kg/m3 a tool's box is given so it weighs its tool (headMass + 1 kg handle)
}
local H = B.toolHaul
if B.save and B.save.keys then
  local have = false
  for _, k in ipairs(B.save.keys) do if k == "toolHaul" then have = true end end
  if not have then table.insert(B.save.keys, "toolHaul") end
end

local pieces = {} -- breakable id -> tool id (the pieces lying about now)
local shedSpot, benchTop, shedSign
local function log(fmt, ...) print("tool_haul.lua: " .. fmt:format(...)) end
local function byId(id) return shared.tools and shared.tools.byId and shared.tools.byId[id] end
local function materialOf(id) return "tool_" .. id end
local function toolOf(material) return type(material) == "string" and material:match("^tool_(.+)$") or nil end

-- The yard's frame: where you come in, the way you face, its right
local function frame()
  local y = shared.yard
  local a, facing = nil, nil
  if y and y.arriveAt then a, facing = y.arriveAt() end
  if not a then return nil end
  local fw = Vec(facing.x, 0, facing.z):normalized()
  return a, fw, Vec(fw.z, 0, -fw.x)
end

-- The tool shed, built once at the yard
local function buildShed()
  if shedSpot then return true end
  local a, fw, side = frame()
  if not a then return false end
  local sh = H.shed
  shedSpot = a + side * sh.at.x + fw * sh.at.z
  -- it faces you as you come in, its yaw in quarter turns (shared.place turns models by quarters)
  local yaw = math.floor(math.deg(math.atan(-fw.x, -fw.z)) / 90 + 0.5) * 90
  if shared.place then shared.place(sh.model, shedSpot, yaw, { pack = sh.pack, stand = sh.stand, color = sh.color, group = "yard/toolshed" }) end
  local b = H.bench
  local at = shedSpot - fw * ((sh.stand.z / 2) + b.ahead)
  physics.box { pos = at + Vec(0, b.size.y / 2, 0), size = b.size, yaw = yaw, static = true, color = b.color }
  benchTop = { pos = at + Vec(0, b.size.y, 0), along = side, yaw = yaw }
  if sign and sign.add then shedSign = sign.add { pos = shedSpot + Vec(0, 3.0, 0), title = "Tool shed", text = "", reach = 30 } end
  log("the tool shed stands at (%.0f, %.0f), its bench at (%.0f, %.0f)", shedSpot.x, shedSpot.z, at.x, at.z)
  return true
end

-- A tool as a piece you carry: a loose breakable in the tool's model, one piece (chunk past its size), weighing the tool.
local defined = {}
local function spawnPiece(id, pos)
  local t = byId(id)
  if not t then return nil end
  local model
  if t.model then
    local path = t.model:match("^models/") and t.model or (A and A.path(t.model))
    model = path and models.load(path) or nil
  end
  local size, mid = Vec(0.45, 0.06, 0.14), Vec(0, 0, 0)
  if model then
    local lo, hi = models.bounds(model)
    if lo and hi then size, mid = hi - lo, (lo + hi) * 0.5 end
  end
  size = Vec(math.max(size.x, 0.03), math.max(size.y, 0.03), math.max(size.z, 0.03))
  local mat = materialOf(id)
  if not defined[mat] then
    local kg = (t.headMass or 1) + 1.0
    local dens = math.max(H.density.min, math.min(H.density.max, kg / (size.x * size.y * size.z)))
    local ok, why = materials.define { [mat] = { like = "steel", label = t.name or id, density = dens } }
    if not ok then log("%s: %s", mat, tostring(why)) return nil end
    shared.materialFamily = shared.materialFamily or {}
    shared.materialFamily[mat] = "steel"
    defined[mat] = true
  end
  local b, why = breakable.box { pos = Vec(pos.x + mid.x, pos.y + size.y * 0.5 + 0.01, pos.z + mid.z), size = size, model = model,
                                 material = mat, chunk = 20, arm = 600, strength = 1e6, seed = #pieces + 1 }
  if not b then log("the %s stays in the shed: %s", id, tostring(why)) return nil end
  pieces[b] = id
  return b
end

local function layOut()
  if not (S.toolHaul and benchTop) then return end
  local list = S.toolHaul.tools or {}
  for i, id in ipairs(list) do
    local off = (i - (#list + 1) / 2) * (H.bench.size.x / math.max(1, #list))
    spawnPiece(id, benchTop.pos + benchTop.along * off)
  end
  log("%d tools lie on the shed's bench: %s", #list, table.concat(list, ", "))
end

-- The keys: your tools go into the shed
local function begin()
  if S.toolHaul then return end
  local list = {}
  for _, t in ipairs(B.tools or {}) do
    if S.owned and S.owned[t.id] then list[#list + 1] = t.id end
  end
  local carried = {}
  for id, on in pairs(S.tools or {}) do if on then carried[id] = true end end
  S.toolHaul = { stage = "shed", tools = list, carried = carried, tool = S.tool }
  S.tools, S.tool = {}, nil
  if player.hold then player.hold(nil) end
  hook.Run("ToolsChanged")
  if buildShed() then layOut() end
  log("your tools are in the yard's tool shed: carry them to your pickup's bed")
  hook.Run("ToolHaul", "shed", #list)
end
hook.Add("PickupGiven", "tool_haul", function() begin() end)
-- a game loaded before the tools were put down at the house: the shed and its bench again
local function resume()
  if not (S.toolHaul and S.toolHaul.stage ~= "done") or next(pieces) then return end
  if buildShed() then layOut() end
end
hook.Add("YardBuilt", "tool_haul", resume)
hook.Add("YardEntered", "tool_haul", resume)

-- Where the first house is
local function house()
  if H.to == "town1" then
    local L = shared.town1 and shared.town1.layout
    if not (L and L.lots and L.origin) then return nil end
    for _, lot in ipairs(L.lots) do
      if lot.first then return Vec(L.origin[1] + lot.pos[1], L.origin[2], L.origin[3] + lot.pos[2]) end
    end
    return nil
  end
  return shared.base and shared.base.pos or H.houseAt
end
shared.toolHaul = { house = house, pieces = function() return pieces end, shed = function() return shedSpot, benchTop end }

-- A tool put down at the house: back on your belt (or the base's tool wall when the belt is full)
local function unload(body, id)
  carry.take(body)
  for b, t in pairs(pieces) do if t == id then pieces[b] = nil break end end
  local fits = shared.loadout and shared.loadout.fits and shared.loadout.fits(id)
  if fits ~= false then S.tools[id] = true end
  local left = 0
  for _ in pairs(pieces) do left = left + 1 end
  log("the %s is out at the house: %s (%d left)", id, S.tools[id] and "on your belt" or "on the base's tool wall", left)
  hook.Run("ToolHaul", "unloaded", left)
  if left == 0 then
    local prev = S.toolHaul.tool
    S.toolHaul.stage = "done"
    hook.Run("ToolsChanged")
    if prev and S.tools[prev] and shared.tools and shared.tools.equip then shared.tools.equip(prev) end
    log("every tool is out at the first house")
    hook.Run("ToolHaul", "done", 0)
  end
end

local clock = 0
hook.Add("Think", "tool_haul", function(dt)
  local st = S.toolHaul
  if not st or st.stage == "done" or not next(pieces) then return end
  clock = clock + (dt or 0.016)
  if clock < (H.every or 0.25) then return end
  clock = 0
  -- in the bed (pickup.lua's own count, the pieces lying in it)
  local inBed, bedSet = 0, {}
  if shared.pickup and shared.pickup.load then
    for _, p in ipairs((shared.pickup.load())) do
      if toolOf(p.material) then inBed = inBed + 1; bedSet[p.body] = true end
    end
  end
  local riding = shared.pickup and shared.pickup.riding and shared.pickup.riding()
  local total = #(st.tools or {})
  -- (while you drive the bed's pieces ride as one load, not loose: counted before you get in)
  if st.stage == "shed" and total > 0 and inBed >= total then
    st.stage = "loaded"
    if H.to == "town1" and not (shared.town and #shared.town > 0) and shared.buildTown then shared.buildTown() end
    log("all %d tools are in the pickup's bed: drive to the first house", total)
    hook.Run("ToolHaul", "loaded", total)
  end
  if shedSign and sign and sign.text then
    sign.text(shedSign, "Tool shed", st.stage == "shed" and ("your tools: %d of %d in the pickup's bed"):format(inBed, total) or "")
  end
  -- out at the house: lying near it, not in the bed, not in your hands
  local h = house()
  if not h or riding then return end
  local r = H.dropRadius or 14
  local held = carry.held and carry.held()
  for _, p in ipairs(carry.inside(h - Vec(r, 3, r), h + Vec(r, 6, r))) do
    local id = toolOf(p.material)
    if id and not bedSet[p.body] and not (held and held.body == p.body) then unload(p.body, id) end
  end
end)
