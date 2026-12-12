-- hurtboxes.lua: tight capsules on every body (players and the rival), so a slap only
-- lands where the hand really touches (2026-11-28, "flush with the body").
--
--   shared.cb.hurtboxes(id)            -> { {a = Vec, b = Vec, r = m, zone = "head"}, ... } or nil
--   shared.cb.touch(at, radius, skip)  -> {who, zone, at, normal} for the first body the sphere
--                                         touches (skip = the slapper's id), or nil
--   shared.cb.pushOut(at, radius, ids) -> `at` moved out of those bodies' capsules (so a hand
--                                         stops on the cheek instead of going into the head)
--
-- The rival is a model this game spawns, so its capsules ride its real bones every frame.
-- The players: their real bones (person.bone) when the body gives them, else their capsules
-- are the same mannequin measured standing (UAL Idle_Loop, 2026-11-28), turned with the body.
-- They fit a standing or walking player; a crouch or a jump is not followed.
-- A knocked-out (ragdolled) body has no capsules: knockout.lua owns it then.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}

-- Radii (m), as tight as the mannequin's surface: a hit only counts on the skin.
local R = {
  head = 0.095, neck = 0.05, chest = 0.125, belly = 0.115,
  upperarm = 0.05, forearm = 0.04, hand = 0.04, thigh = 0.075, calf = 0.055,
}
-- The capsules: bone to bone. Head and hands are short capsules along their bone.
local PARTS = {
  { "head",  "head", "headtop",       R.head },
  { "neck",  "neck_01", "head",       R.neck },
  { "chest", "spine_03", "chesttop",  R.chest },
  { "chest", "upperarm_l", "upperarm_r", R.upperarm + 0.01 }, -- the shoulders
  { "belly", "pelvis", "spine_03",    R.belly },
  { "arm",   "upperarm_l", "lowerarm_l", R.upperarm },
  { "arm",   "lowerarm_l", "hand_l",  R.forearm },
  { "hand",  "hand_l", "fingers_l",   R.hand },
  { "arm",   "upperarm_r", "lowerarm_r", R.upperarm },
  { "arm",   "lowerarm_r", "hand_r",  R.forearm },
  { "hand",  "hand_r", "fingers_r",   R.hand },
  { "leg",   "thigh_l", "calf_l",     R.thigh },
  { "leg",   "calf_l", "foot_l",      R.calf },
  { "leg",   "thigh_r", "calf_r",     R.thigh },
  { "leg",   "calf_r", "foot_r",      R.calf },
}

-- The mannequin standing, from its feet: x to its left, y up, z forward (measured from the
-- rival's model playing Idle_Loop, facing +Z).
local STAND = {
  head = Vec(-0.025, 1.514, 0.027), neck_01 = Vec(-0.020, 1.435, 0.002),
  spine_03 = Vec(-0.008, 1.269, -0.044), pelvis = Vec(0.002, 0.869, -0.088),
  upperarm_l = Vec(0.191, 1.382, -0.002), lowerarm_l = Vec(0.284, 1.128, -0.047), hand_l = Vec(0.330, 0.873, 0.037),
  upperarm_r = Vec(-0.171, 1.393, -0.123), lowerarm_r = Vec(-0.218, 1.149, -0.239), hand_r = Vec(-0.279, 0.898, -0.153),
  thigh_l = Vec(0.077, 0.888, -0.019), calf_l = Vec(0.134, 0.528, 0.147), foot_l = Vec(0.195, 0.103, 0.127),
  thigh_r = Vec(-0.096, 0.888, -0.060), calf_r = Vec(-0.197, 0.504, -0.116), foot_r = Vec(-0.162, 0.104, -0.267),
}

-- The points past the last bones: the top of the head (the head bone is at the skull's
-- base, the face is above it) and the fingers (the hand bone is the wrist).
local function extend(bones)
  local h, n = bones.head, bones.neck_01
  -- the chest's top: below the neck, so the chest capsule's round end stays under the collarbones
  if n and bones.spine_03 then bones.chesttop = bones.spine_03 + (n - bones.spine_03) * 0.45 end
  if h and n then
    local up = (h - n):length() > 0.01 and (h - n):normalized() or Vec(0, 1, 0)
    bones.headtop = h + up * 0.15
    bones.head = h + up * 0.075 -- the capsule starts at the jaw, not inside the neck
  end
  for _, s in ipairs({ "l", "r" }) do
    local w, e = bones["hand_" .. s], bones["lowerarm_" .. s]
    if w and e and (w - e):length() > 0.01 then bones["fingers_" .. s] = w + (w - e):normalized() * 0.1 end
  end
  return bones
end

local function build(bones)
  local out = {}
  for _, p in ipairs(PARTS) do
    local a, b = bones[p[2]], bones[p[3]]
    if a and b then out[#out + 1] = { a = a, b = b, r = p[4], zone = p[1] } end
  end
  return out
end

local BONES = { "head", "neck_01", "spine_03", "pelvis", "upperarm_l", "lowerarm_l", "hand_l",
  "upperarm_r", "lowerarm_r", "hand_r", "thigh_l", "calf_l", "foot_l", "thigh_r", "calf_r", "foot_r" }
local function playerBoxes(person)
  if shared.cb.isDown and shared.cb.isDown(person.id) then return nil end
  -- the real bones when the body gives them (player.bone): a crouch, a jump, a slide all count (Kees 9 Dec 20:20)
  if person.bone then
    local bones = {}
    for _, b in ipairs(BONES) do
      local p = person.bone(b)
      if p then bones[b] = p end
    end
    if bones.head and bones.pelvis and bones.foot_l and bones.foot_r then return build(extend(bones)) end
  end
  local feet, f = person.pos(), person.facing()
  f = Vec(f.x, 0, f.z)
  if f:length() < 0.01 then return nil end
  f = f:normalized()
  local left = Vec(f.z, 0, -f.x)
  local bones = {}
  for name, v in pairs(STAND) do bones[name] = feet + left * v.x + Vec(0, v.y, 0) + f * v.z end
  return build(extend(bones))
end

local function rivalBoxes()
  local inst = shared.cb.rivalBody
  if not inst or not (models.valid == nil or models.valid(inst)) then return nil end
  local bones = {}
  for _, b in ipairs(BONES) do
    local ok, p = pcall(models.bonePosition, inst, b)
    if ok and p then bones[b] = p end
  end
  if not bones.head then return nil end
  return build(extend(bones))
end

shared.cb.hurtboxes = function(id)
  if id == "rival" then return rivalBoxes() end
  local person = shared.cb.people and shared.cb.people[id]
  if person and person.playing() then return playerBoxes(person) end
  return nil
end

-- The nearest point to p on the segment a..b.
local function closest(p, a, b)
  local ab = b - a
  local len2 = ab:dot(ab)
  if len2 < 1e-8 then return a end
  local t = math.max(0, math.min(1, (p - a):dot(ab) / len2))
  return a + ab * t
end
shared.cb.closestOnSegment = closest

local function everyone(skip)
  local ids = {}
  if shared.cb.each then
    shared.cb.each(function(person) if person.id ~= skip then ids[#ids + 1] = person.id end end)
  end
  if skip ~= "rival" and shared.cb.rival and shared.cb.rival() then ids[#ids + 1] = "rival" end
  return ids
end

-- The first body a sphere (at, radius) touches. Touching several parts at once (a palm on
-- the cheek brushes the shoulder too), the head counts first, then the deepest touch.
local RANK = { head = 3, neck = 2 }
shared.cb.touch = function(at, radius, skip)
  local best
  for _, id in ipairs(everyone(skip)) do
    for _, box in ipairs(shared.cb.hurtboxes(id) or {}) do
      local c = closest(at, box.a, box.b)
      local off = at - c
      local d = off:length()
      local depth = box.r + radius - d
      local rank = RANK[box.zone] or 1
      if depth >= 0 and (not best or rank > best.rank or (rank == best.rank and depth > best.depth)) then
        local n = d > 1e-4 and off * (1 / d) or Vec(0, 1, 0)
        best = { who = id, zone = box.zone, at = c + n * box.r, normal = n, depth = depth, rank = rank }
      end
    end
  end
  return best
end

-- The body part nearest a point (G569, Kees 10 Dec: "slap hits feel unreliable"): {who, zone, gap} with gap the metres
-- from the point to that part's skin (below 0: inside it), or nil with nobody about. For the slap's miss line.
shared.cb.nearestBody = function(at, skip)
  local best
  for _, id in ipairs(everyone(skip)) do
    for _, box in ipairs(shared.cb.hurtboxes(id) or {}) do
      local gap = (at - closest(at, box.a, box.b)):length() - box.r
      if not best or gap < best.gap then best = { who = id, zone = box.zone, gap = gap } end
    end
  end
  return best
end

-- The closest points of the segments p0..p1 and q0..q1: returns the point on each.
local function segSeg(p0, p1, q0, q1)
  local d1, d2, r = p1 - p0, q1 - q0, p0 - q0
  local a, e, f = d1:dot(d1), d2:dot(d2), d2:dot(r)
  local s, t
  if a < 1e-8 and e < 1e-8 then return p0, q0 end
  if a < 1e-8 then s, t = 0, math.max(0, math.min(1, f / e))
  else
    local c = d1:dot(r)
    if e < 1e-8 then t, s = 0, math.max(0, math.min(1, -c / a))
    else
      local b = d1:dot(d2)
      local den = a * e - b * b
      s = den > 1e-8 and math.max(0, math.min(1, (b * f - c * e) / den)) or 0
      t = (b * s + f) / e
      if t < 0 then t, s = 0, math.max(0, math.min(1, -c / a))
      elseif t > 1 then t, s = 1, math.max(0, math.min(1, (b - c) / a)) end
    end
  end
  return p0 + d1 * s, q0 + d2 * t
end
-- A shot's line (from, dir, len) against one body's capsules (Kees 9 Dec 20:20: headshots, exact):
-- {zone, at, along} for the part it passes through nearest the gun, or nil when it misses the skin.
-- The rival's capsules ride its real bones; a player's are the standing mannequin turned with the body.
shared.cb.shotHit = function(id, from, dir, len)
  local best
  local to = from + dir * len
  for _, box in ipairs(shared.cb.hurtboxes(id) or {}) do
    local onRay, onBone = segSeg(from, to, box.a, box.b)
    if (onRay - onBone):length() <= box.r then
      local along = (onRay - from):dot(dir)
      if not best or along < best.along then best = { zone = box.zone, at = onRay, along = along } end
    end
  end
  return best
end

-- `at` moved out of the capsules of `ids`, so a sphere of `radius` rests on the skin.
shared.cb.pushOut = function(at, radius, ids)
  for _ = 1, 2 do
    for _, id in ipairs(ids) do
      for _, box in ipairs(shared.cb.hurtboxes(id) or {}) do
        local c = closest(at, box.a, box.b)
        local off = at - c
        local d = off:length()
        local want = box.r + radius
        if d < want then
          local n = d > 1e-4 and off * (1 / d) or Vec(0, 1, 0)
          at = c + n * want
        end
      end
    end
  end
  return at
end
