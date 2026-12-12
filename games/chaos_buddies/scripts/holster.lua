-- holster.lua: an item you have but don't hold sits on your body (2026-11-28): a
-- small one on the hip, a long or bulky one on the back. That is the item you put away
-- (G, a crate in your arms, or a slap: slap.lua puts it away while you slap) and the
-- one in your other slot (R swaps).
--
-- Player 1's two-handed tool (the sledgehammer) put away goes on the back by the engine
-- (player.stow, TASKS 1.21); this file shows all the rest, for both players.
--
-- A long or bulky item on the back rides the body's chest (Kees 2026-12-09: "the bazooka is static, even though you're
-- moving, and it should be like bolted to your back ... actually moving with the back, aligned with the back"): its frame
-- is read each frame from the body's bones (models.bonePosition: spine_01, spine_03, neck_01 and the clavicles), so it
-- leans, twists and bobs with the run as the sledgehammer does. Without a body (no bones read) it falls back to the feet
-- and facing at standing back height. A hip item follows the feet and facing (the mannequin's hip height, as in
-- hurtboxes.lua), flush against the skin. Everything hides while you are knocked out or sliding.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local items = assert(shared.cb.file("items"))
shared.cb = shared.cb or {}

-- Where each item goes: "hip" or "back". An item not listed: by size (longer than 0.45 m: back).
local PLACE = {
  pistol = "hip", grenade = "hip", c4 = "hip",
  smg = "back", shotgun = "back", bazooka = "back", sledgehammer = "back", drone = "back",
}
-- The spots on the mannequin, from its feet: x to its left, y up, z forward (hurtboxes.lua).
local HIP = { weapon = { x = -0.175, y = 0.96, z = 0.0 }, tool = { x = 0.19, y = 0.96, z = 0.0 } } -- right / left hip
local BACK_Z = -0.17 -- the back's skin (the chest capsule's back)
-- On the bones (Inspector > Game settings > Holster): from spine_03, the back's skin behind it and how far down the
-- item's middle sits; the slant across the back (right hip up to left shoulder).
local H = tune.table("holster", {
  BACK_SKIN = 0.13, -- m behind spine_03 to the skin of the back
  BACK_DOWN = 0.12, -- m below spine_03 the item's middle sits
  SLANT = 0.55,     -- how far the item leans toward the left shoulder (0 straight up)
}, "Holster")
-- The back's frame from the body's bones: the chest point, up the spine, to the body's left, forward; nil without bones.
local function backFrame(person)
  local inst = person.body and person.body()
  if not (inst and models.bonePosition) then return nil end
  local function bp(n) local ok, v = pcall(models.bonePosition, inst, n); return ok and v or nil end
  local chest, low, neck, cl, cr = bp("spine_03"), bp("spine_01"), bp("neck_01"), bp("clavicle_l"), bp("clavicle_r")
  if not (chest and low and neck and cl and cr) then return nil end
  local up = neck - low
  if up:length() < 0.05 then return nil end
  up = up:normalized()
  local left = cl - cr
  left = left - up * left:dot(up)
  if left:length() < 0.02 then return nil end
  left = left:normalized()
  return chest, up, left, left:cross(up)
end

-- The hips' frame from the body's bones (G576, Kees 10 Dec 22:23: "the tools are not really attached to the hips ... so that
-- they sway along with the hips"): where the feet would be under the pelvis as it bobs and sways (the pelvis at its rest
-- height PELVIS_Y over them), and the way the hips face (from the thighs); nil without bones.
local PELVIS_Y = 0.96
local function hipFrame(person)
  local inst = person.body and person.body()
  if not (inst and models.bonePosition) then return nil end
  local function bp(n) local ok, v = pcall(models.bonePosition, inst, n); return ok and v or nil end
  local pelvis, tl, tr = bp("pelvis"), bp("thigh_l"), bp("thigh_r")
  if not (pelvis and tl and tr) then return nil end
  local left = Vec(tl.x - tr.x, 0, tl.z - tr.z)
  if left:length() < 0.02 then return nil end
  left = left:normalized()
  return pelvis - Vec(0, PELVIS_Y, 0), Vec(-left.z, 0, left.x)
end

local loaded = {}
local function modelOf(key)
  if loaded[key] == nil then
    local it = items[key] or {}
    loaded[key] = (it.model and models.load(it.model)) or (it.standin and models.load(it.standin)) or false
  end
  return loaded[key] or nil
end

local function placeOf(key)
  if PLACE[key] then return PLACE[key] end
  local m = modelOf(key)
  if not m then return "hip" end
  local a, b = models.bounds(m)
  local size = b - a
  return math.max(size.x, size.y, size.z) > 0.45 and "back" or "hip"
end

-- Puts the model so its box's middle is at `at`, its +Z along fwd and +Y toward up.
local function aimBox(inst, m, at, fwd, up)
  local a, b = models.bounds(m)
  local c = (a + b) * 0.5
  local y = (up - fwd * up:dot(fwd)):normalized()
  local x = y:cross(fwd)
  models.aim(inst, at - x * c.x - y * c.y - fwd * c.z, fwd, y)
end

-- One item on a body: where and how it sits.
local function pose(inst, m, key, slot, feet, f, n, person)
  local left = Vec(f.z, 0, -f.x)
  local a, b = models.bounds(m)
  local size = b - a
  local where = placeOf(key)
  if where == "hip" then
    -- hanging down the outside of the thigh, barrel down, its flat side on the hip; on the hips' own frame when the body
    -- has bones, so it bobs and sways with them
    local hf, hfwd = nil, nil
    if person then hf, hfwd = hipFrame(person) end
    if hf then feet, f, left = hf, hfwd, Vec(hfwd.z, 0, -hfwd.x) end
    local s = HIP[slot] or HIP.weapon
    local side = s.x < 0 and -1 or 1
    local out = size.x * 0.5 + 0.005 -- half its thickness: flush
    local at = feet + left * (s.x + side * out) + Vec(0, s.y - size.z * 0.5, 0) + f * s.z
    if key == "c4" or key == "grenade" then
      -- a pouch: flat on the hip, upright
      at = feet + left * (s.x + side * (size.y * 0.5 + 0.005)) + Vec(0, s.y - 0.04, 0) + f * (s.z + 0.04)
      aimBox(inst, m, at, f, left * side)
    else
      aimBox(inst, m, at, Vec(0, -1, 0), f)
    end
  elseif person and backFrame(person) then
    -- bolted to the back: on the chest's frame, so it moves with the body
    local chest, up, bl, fwd = backFrame(person)
    if key == "drone" then
      local at = chest - up * H.BACK_DOWN - fwd * (H.BACK_SKIN + size.y * 0.5 + 0.01)
      aimBox(inst, m, at, up, fwd * -1)
    else
      local diag = (up + bl * H.SLANT):normalized()
      local at = chest - up * H.BACK_DOWN - fwd * (H.BACK_SKIN + size.x * 0.5 + 0.01 + (n - 1) * 0.06)
      aimBox(inst, m, at, diag, diag:cross(fwd))
    end
  elseif key == "drone" then
    -- flat on the back, like a backpack
    local at = feet + Vec(0, 1.18, 0) + f * (BACK_Z - size.y * 0.5 - 0.01)
    aimBox(inst, m, at, Vec(0, 1, 0), f * -1)
  else
    -- across the back, from the right hip up to the left shoulder; muzzle or head up
    local diag = (Vec(0, 1, 0) + left * 0.55):normalized()
    local at = feet + Vec(0, 1.12, 0) + f * (BACK_Z - size.x * 0.5 - 0.01 - (n - 1) * 0.06)
    local across = diag:cross(f) -- in the back's plane, square to the diagonal
    aimBox(inst, m, at, diag, across)
  end
end

local shown = {} -- "p1.weapon" -> {inst, key}
local function show(id, key, slot, feet, f, n, person)
  local s = shown[id]
  if s and s.key ~= key then models.remove(s.inst); shown[id] = nil; s = nil end
  local m = modelOf(key)
  if not m then return end
  if not s then
    s = { inst = models.spawn(m, { pos = feet }), key = key }
    -- part of the character's kit: the camera's see-through never fades it (G576, Kees 10 Dec 22:23: "the SMG on the back is
    -- semi-transparent ... it's part of the character's equipment")
    if s.inst and models.seeThrough then models.seeThrough(s.inst, false) end
    shown[id] = s
  end
  pose(s.inst, m, key, slot, feet, f, n, person)
end
local function hide(id)
  if shown[id] then models.remove(shown[id].inst); shown[id] = nil end
end

hook.Add("Think", "cb.holster", function()
  local seen = {}
  if shared.cb.each and shared.cb.slots then
    shared.cb.each(function(person)
      local b = shared.cb.slots(person.id)
      if not b then return end
      if shared.cb.isDown and shared.cb.isDown(person.id) then return end
      if person.slide and person.slide() then return end
      local feet, f = person.pos(), person.facing()
      f = Vec(f.x, 0, f.z)
      if f:length() < 0.01 then return end
      f = f:normalized()
      local backs = 0
      for _, slot in ipairs({ "weapon", "tool" }) do
        local rec = b[slot]
        local inHand = rec and b.active == slot and not b.stowed
        -- the engine already has player 1's two-handed tool on the back
        local engineHas = rec and b.active == slot and b.stowed and person.stowed and person.stowed()
        if rec and not inHand and not engineHas then
          if placeOf(rec.key) == "back" then backs = backs + 1 end
          local id = person.id .. "." .. slot
          show(id, rec.key, slot, feet, f, math.max(1, backs), person)
          seen[id] = true
        end
      end
    end)
  end
  for id in pairs(shown) do if not seen[id] then hide(id) end end
end)
