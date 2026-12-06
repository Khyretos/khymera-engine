-- loadout.lua: tools are physical (Kees 2026-12-06 15:43, agreed 16:08; G313/G314). What you own (S.owned) hangs on
-- the base's tool wall (site_base.lua); what you carry (S.tools: the tool bar shows these) is on your belt, at most
-- B.loadout.belt small tools, and your back, at most B.loadout.back big ones (B.loadout.onBack). The magnet is always on
-- you (nails.lua) and doesn't count. The tool in your hands is drawn there (tools.lua, player.hold); the others are
-- drawn where they ride: on the hips or across the back.
-- shared.loadout = { where(id), counts(), fits(id) -> ok, why, take(id) -> ok, why, putBack(id) -> ok, why }
local B, S = shared.balance, shared.state
local L = B.loadout or {}

local function where(id) return (L.onBack or {})[id] and "back" or "belt" end
local function counts()
  local belt, back = 0, 0
  for id, on in pairs(S.tools or {}) do
    if on then if where(id) == "back" then back = back + 1 else belt = belt + 1 end end
  end
  return belt, back
end
-- Can you take this one too? (and if not, why: the player is told)
local function fits(id)
  if S.tools[id] then return false, "you already carry it" end
  local belt, back = counts()
  if where(id) == "back" then
    if back >= (L.back or 2) then return false, ("your back is full (%d big tools): hang one back first"):format(L.back or 2) end
  elseif belt >= (L.belt or 4) then
    return false, ("your belt is full (%d tools): hang one back first"):format(L.belt or 4)
  end
  return true
end

-- An older save carried everything it owned: keep the tool in your hands and as many others as fit.
local function trim()
  local keep = {}
  local order = { S.tool }
  for _, t in ipairs(B.tools or {}) do order[#order + 1] = t.id end
  local carried = S.tools
  S.tools = {}
  for _, id in ipairs(order) do
    if id and carried[id] and not S.tools[id] and fits(id) then S.tools[id] = true; keep[#keep + 1] = id end
  end
  for id in pairs(carried) do
    if not S.tools[id] then print("loadout.lua: the " .. id .. " goes back on the base's tool wall (no room on you)") end
  end
  if S.tool and not S.tools[S.tool] then S.tool = keep[1] end
end
trim()

local function clearBar(id)
  for i, v in pairs(S.hotbar or {}) do if v == id then S.hotbar[i] = nil end end
end
local function take(id)
  if not (S.owned and S.owned[id]) then return false, "you don't own it" end
  local ok, why = fits(id)
  if not ok then return false, why end
  S.tools[id] = true
  hook.Run("ToolCarried", id, true)
  if shared.tools and shared.tools.equip then shared.tools.equip(id) end
  return true
end
local function putBack(id)
  id = id or S.tool
  if not (id and S.tools[id]) then return false, "nothing to hang back" end
  S.tools[id] = nil
  clearBar(id)
  if S.tool == id then
    S.tool = nil
    local nextId
    for _, t in ipairs(B.tools or {}) do if S.tools[t.id] then nextId = t.id; break end end
    if nextId and shared.tools and shared.tools.equip then shared.tools.equip(nextId)
    elseif player.hold then player.hold(nil) end
  end
  hook.Run("ToolCarried", id, false)
  return true
end

-- Drawn where they ride: the carried tools not in your hands.
local loaded, drawn, longAxis = {}, {}, {}
local function modelOf(t)
  if loaded[t.id] == nil then
    local A = shared.assets
    local p = t.model:match("^models/") and t.model or (A and A.path and A.path(t.model))
    loaded[t.id] = (p and models.load(p)) or false
  end
  return loaded[t.id] or nil
end
-- Which of the model's own axes is its length (a handle may run along x, y or z): that one is laid along the way the
-- tool rides (down the thigh, across the back).
local function longOf(t, m)
  if not longAxis[t.id] then
    local lo, hi = models.bounds(m)
    local s = lo and hi and (hi - lo) or Vec(0, 1, 0)
    longAxis[t.id] = (s.x >= s.y and s.x >= s.z) and "x" or (s.z >= s.y and "z" or "y")
  end
  return longAxis[t.id]
end
-- forward and up for models.aim so the model's long axis points along `along` (its flat side towards `face`)
local function aimAlong(axis, along, face)
  if axis == "y" then return face, along end
  if axis == "z" then return along, face end
  return along:cross(face):normalized(), face -- x = y cross z: y = face, z = along x face
end
local function frameAt(bone, fallbackUp)
  local f = player.facing and player.facing() or Vec(0, 0, -1)
  f = Vec(f.x, 0, f.z)
  f = f:length() > 1e-3 and f:normalized() or Vec(0, 0, -1)
  local right = Vec(-f.z, 0, f.x)
  local at = player.bone and player.bone(bone) or nil
  return at or (player.position() + Vec(0, fallbackUp, 0)), right, f
end
hook.Add("Think", "loadout.draw", function()
  if not (player.position and models.aim) then return end
  local byId = shared.tools and shared.tools.byId or {}
  local want = {}
  local slot = { belt = 0, back = 0 }
  for _, t in ipairs(B.tools or {}) do
    if S.tools[t.id] and t.id ~= S.tool and byId[t.id] then
      local w = where(t.id)
      slot[w] = slot[w] + 1
      local s = (w == "back" and L.backSlots or L.beltSlots or {})[slot[w]]
      if s then want[t.id] = { w = w, s = s } end
    end
  end
  for id, d in pairs(drawn) do
    if not want[id] then models.remove(d); drawn[id] = nil end
  end
  local hip, right, fwd = frameAt("pelvis", 0.95)
  local chest = frameAt("spine_03", 1.35)
  for id, w in pairs(want) do
    local m = modelOf(byId[id])
    if m then
      drawn[id] = drawn[id] or models.spawn(m, { pos = hip, group = "player/loadout" })
      local s = w.s
      local base = w.w == "back" and chest or hip
      local pos = base + right * s[1] + Vec(0, s[2], 0) + fwd * s[3]
      -- belt: hanging handle down along the thigh; back: across the back, leaning `tilt` degrees to a side
      local a = math.rad(s[4] or 0)
      local along = w.w == "back" and (Vec(0, 1, 0) * math.cos(a) + right * math.sin(a)) or Vec(0, -1, 0)
      local face = w.w == "back" and fwd * -1 or right * (s[1] >= 0 and 1 or -1) -- flat against the back, or the thigh
      local f2, u2 = aimAlong(longOf(byId[id], m), along, face)
      models.aim(drawn[id], pos, f2, u2, L.scale or 1)
    end
  end
end)

shared.loadout = { where = where, counts = counts, fits = fits, take = take, putBack = putBack }
