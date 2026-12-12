-- gloves.lua: gloves (G553, Kees 2026-12-10 21:56: "fists should be like gloves that you can equip ... items ... bought
-- from the shop with crates"; data/items.json "gloves": 2 normal + 1 blue crate for now). Bought at the computer like any
-- item (the shop's Fists tab), taken from the pad: worn, not held, so the weapon and the tool stay. While worn the slaps
-- push and hurt slap_x (1.5) times as much (slap.lua, shared.cb.gloveX) and a glove sits on each hand. Knocked out with
-- "Drop items on death" on, they fall off with the rest (items.lua dropAll).
--   shared.cb.wearGloves(person, key), shared.cb.takeOffGloves(pid) -> key or nil, shared.cb.gloveX(pid) -> x
-- Tunables: Inspector > Game settings > Gloves.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local items = shared.cb.file and shared.cb.file("items") or {}
local K = tune.table("gloves", {
  SIZE = 0.16, -- m: a glove's longest side on the hand
  OUT = 0.06,  -- m past the hand bone, toward the fingers
}, "Gloves")

local worn = {} -- pid -> { key, insts = {left, right} }
local model = {}
local function modelOf(key)
  if model[key] == nil then
    local it = items[key] or {}
    model[key] = (it.model and models.load(it.model)) or false
  end
  return model[key] or nil
end
local function fit(m)
  local lo, hi = models.bounds(m)
  local d = hi - lo
  return K.SIZE / math.max(0.01, d.x, d.y, d.z)
end

shared.cb.gloveX = function(pid)
  local w = worn[pid]
  return w and ((items[w.key] or {}).slap_x or 1.5) or 1
end
shared.cb.wearing = function(pid) return worn[pid] and worn[pid].key or nil end
shared.cb.takeOffGloves = function(pid)
  local w = worn[pid]
  if not w then return nil end
  for _, inst in ipairs(w.insts) do pcall(models.remove, inst) end
  worn[pid] = nil
  print(string.format("gloves: %s took the %s off", pid, w.key))
  return w.key
end
shared.cb.wearGloves = function(person, key)
  if worn[person.id] and worn[person.id].key == key then return end
  shared.cb.takeOffGloves(person.id)
  local w = { key = key, insts = {} }
  local m = modelOf(key)
  if m then
    local s = fit(m)
    w.scale = s
    for i = 1, 2 do w.insts[i] = models.spawn(m, { pos = person.pos(), scale = s, group = "Gloves" }) end
  end
  worn[person.id] = w
  print(string.format("gloves: %s wears the %s (slaps x%.1f)", person.id, key, shared.cb.gloveX(person.id)))
end

-- a glove on each hand: at the hand bone, a little toward the fingers, turned with the forearm
hook.Add("Think", "cb.gloves", function()
  for pid, w in pairs(worn) do
    local person = shared.cb.people and shared.cb.people[pid]
    local body = person and person.body and person.body()
    if body and models.bonePosition and #w.insts == 2 then
      for i, side in ipairs({ "l", "r" }) do
        local okH, hand = pcall(models.bonePosition, body, "hand_" .. side)
        local okA, arm = pcall(models.bonePosition, body, "lowerarm_" .. side)
        if okH and hand then
          local along = (okA and arm) and (hand - arm) or Vec(0, -1, 0)
          along = along:length() > 0.001 and along:normalized() or Vec(0, -1, 0)
          local yaw = math.deg(math.atan(along.x, along.z))
          models.move(w.insts[i], hand + along * K.OUT, yaw, w.scale) -- (the scale again, or the fitted size is lost)
        end
      end
    end
  end
end)
hook.Add("MatchOver", "cb.gloves", function() for pid in pairs(worn) do shared.cb.takeOffGloves(pid) end end)
