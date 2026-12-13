-- yard_dressing.lua: the level 1 yard dressed in Synty (G674, LIST 13 Dec: "the yard is a bare 120x50 m grey ground";
-- no blockout where Synty exists). When the yard is built (hook YardBuilt), levels/yard.level.json's dressing is put
-- down, all of it editable in the editor's Level panel (positions from the yard's offset, as yard.lua's):
--   fence     a straight run of fence panels from pos to props "to" (model, height m): the panels share the run
--             evenly (each stretched a little to fit); one hidden box along it stops you and the vehicles. Runs go
--             along x or z (a slanted run's box is left out, said so)
--   gate      an opening props "width" m wide across its yaw (0: along x): a post each side (post), and the gate's
--             two panels (panel) slid open along the fence's outside; sign: a board on the left post, facing out
--   dressing  one model (props model) at pos turned yaw; collide "1": a hidden box round it (its bounds)
-- Nothing drawn without the Synty pack (a missing model is named once; no stand-in box). KHY_OPTION_YARD_DRESSING=0:
-- the bare yard (the before). shared.yardDressing: what was placed (tests).

local B = shared.balance
local A = shared.assets
local OFF = (B.yard or {}).offset or Vec(300, 0, 180)
local placed = { fences = 0, panels = 0, gates = {}, models = 0, boxes = 0, missing = {}, list = {} }
shared.yardDressing = placed
if khy.option("yard_dressing") == "0" or not (models and A and blockout and blockout.read) then return end

local function nums(s) local t = {} for v in tostring(s or ""):gmatch("[-%d%.]+") do t[#t + 1] = tonumber(v) end return t end
local function W(p) return Vec(p[1] or p.x, p[2] or p.y, p[3] or p.z) + OFF end
local loaded = {}
local function model(name)
  if not name then return nil end
  if loaded[name] == nil then
    local path = A.path and A.path(name)
    loaded[name] = path and models.load(path) or false
    if not loaded[name] then
      placed.missing[#placed.missing + 1] = name
      print("yard_dressing.lua: no model " .. name .. " (the Synty pack?): left out")
    end
  end
  return loaded[name] or nil
end
local function boundsOf(m)
  local ok, lo, hi = pcall(models.bounds, m)
  if ok and lo and hi then return lo, hi end
  return Vec(-0.5, 0, -0.5), Vec(0.5, 1, 0.5)
end
-- a model's own point turned yaw degrees (the engine's: +Z to (sin, cos))
local function turn(v, yaw)
  local r = math.rad(yaw or 0)
  return Vec(v.x * math.cos(r) + v.z * math.sin(r), v.y, -v.x * math.sin(r) + v.z * math.cos(r))
end
local function put(name, pos, yaw, scale)
  local m = model(name)
  if not m then return nil end
  local inst = models.spawn(m, { pos = pos, yaw = yaw or 0, scale = scale, group = "Yard/Dressing" })
  placed.models = placed.models + 1
  return inst, m
end
-- a hidden box round a model put at pos turned yaw (a quarter turn swaps its x and z)
local function boxFor(m, pos, yaw)
  local lo, hi = boundsOf(m)
  local c, s = (lo + hi) * 0.5, hi - lo
  local quarter = math.floor(((yaw or 0) % 180) / 90 + 0.5) % 2 == 1
  local size = quarter and Vec(s.z, s.y, s.x) or s
  physics.box { pos = pos + turn(c, yaw), size = size, static = true, visible = false }
  placed.boxes = placed.boxes + 1
end

local function fence(e)
  local p = e.props or {}
  local a, b = W(e.pos), W(nums(p.to))
  local d = Vec(b.x - a.x, 0, b.z - a.z)
  local len = d:length()
  local m = model(p.model or "SM_Prop_Fence_Wire_01")
  if not m or len < 0.5 then return end
  local lo, hi = boundsOf(m)
  local L = math.max(0.5, hi.x - lo.x) -- (Synty's fence panels run along their x)
  local n = math.max(1, math.floor(len / L + 0.5))
  local step = len / n
  local dir = d * (1 / len)
  local yaw = math.deg(math.atan(-dir.z, dir.x)) -- the panel's +x along the run
  for i = 1, n do
    put(p.model or "SM_Prop_Fence_Wire_01", a + dir * (step * (i - 0.5)) - turn(Vec((lo.x + hi.x) / 2, 0, 0), yaw), yaw, Vec(step / L, 1, 1))
    placed.panels = placed.panels + 1
  end
  local h = tonumber(p.height) or (hi.y - lo.y)
  if math.abs(dir.x) > 0.999 or math.abs(dir.z) > 0.999 then
    local mid = (a + b) * 0.5
    local size = math.abs(dir.x) > 0.999 and Vec(len, h, 0.3) or Vec(0.3, h, len)
    physics.box { pos = Vec(mid.x, h / 2, mid.z), size = size, static = true, visible = false }
    placed.boxes = placed.boxes + 1
  else
    print(("yard_dressing.lua: the fence from %s to %s is slanted: no box along it"):format(tostring(a), tostring(b)))
  end
  placed.fences = placed.fences + 1
end

local function gate(e)
  local p = e.props or {}
  local mid, yaw, w = W(e.pos), e.yaw or 0, tonumber(p.width) or 8
  local across = turn(Vec(1, 0, 0), yaw) -- along the fence
  local out = turn(Vec(0, 0, -1), yaw) -- the way out of the yard (yaw 0: -z, the yard's south side)
  local posts = { mid - across * (w / 2), mid + across * (w / 2) }
  for _, at in ipairs(posts) do
    local inst, m = put(p.post or "SM_Prop_Fence_Concrete_Pillar_01", at, yaw)
    if inst then boxFor(m, at, yaw) end
  end
  -- its two panels slid open: each parked outside the fence beside its post, along it
  local pm = model(p.panel or "SM_Prop_Fence_Wire_01")
  if pm and p.open ~= "0" then
    local lo, hi = boundsOf(pm)
    local half = (hi.x - lo.x) / 2
    for k, at in ipairs(posts) do
      local side = k == 1 and -1 or 1
      put(p.panel or "SM_Prop_Fence_Wire_01", at + across * (side * (half + 0.3)) + out * 0.45, yaw)
    end
  end
  if p.sign then
    local sm = model(p.sign)
    if sm then
      put(p.sign, posts[1] + out * 0.3 + Vec(0, 1.2, 0), math.deg(math.atan(out.x, out.z)))
    end
  end
  placed.gates[#placed.gates + 1] = { name = p.name, mid = mid, width = w, across = across }
end

local function dressing(e)
  local p = e.props or {}
  local at, yaw = W(e.pos), e.yaw or 0
  local inst, m = put(p.model, at, yaw)
  if not inst then return end
  if p.collide ~= "0" then boxFor(m, at, yaw) end
  placed.list[#placed.list + 1] = { model = p.model, pos = at, yaw = yaw }
end

local done = false
hook.Add("YardBuilt", "yard_dressing", function()
  if done then return end
  done = true
  local ok, lv = pcall(blockout.read, "levels/yard.level.json")
  if not (ok and lv and lv.entities) then print("yard_dressing.lua: levels/yard.level.json can't be read: no dressing") return end
  for _, e in ipairs(lv.entities) do
    if e.class == "fence" then fence(e)
    elseif e.class == "gate" then gate(e)
    elseif e.class == "dressing" then dressing(e) end
  end
  print(("yard_dressing.lua: %d fence runs (%d panels), %d gates, %d models, %d hidden boxes%s"):format(placed.fences,
        placed.panels, #placed.gates, placed.models, placed.boxes,
        #placed.missing > 0 and (", missing: " .. table.concat(placed.missing, ", ")) or ""))
end)
