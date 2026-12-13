-- _throw.lua: one throw for everything thrown by hand (Kees 9 Dec: "any throwable like a grenade or C4 ... should have
-- the charging arc ... you start from like 50 centimeters from you ... into a big arch, like a regular arch"; Y drops an
-- item as a small throw from the hand, held Y throws it far, "same as the crate").
--   shared.cb.throwVel(person, k)          -> velocity: k 0 lands about START_M ahead, k 1 the long throw (FULL_M)
--   shared.cb.throwFrom(person)            -> where the hand lets go
--   shared.cb.throwPath(from, vel, radius, drop) -> points, hit ("wall", "ground" or nil): the flight, gravity, walls turn it
--     (drop: it falls on after a wall, to the ground)
--   shared.cb.throwShow(person, k)         -> draws the arc while charging (throw_arc.lua, player 1); k nil hides it
--   shared.cb.throwK(t)                    -> the charge 0..1 after holding t s (past the tap)
--   shared.cb.throwCharges()               -> true while throws still charge (CHARGE 1, the 9 Dec way)
--   shared.cb.throwAiming(person)          -> true while LT (aim) is held: the throw goes to the crosshair
-- G538 (Kees 10 Dec 21:51: "instead of charging to the throw ... a regular arc ... four or five meters away ... when
-- you're aiming with LT, you should see the aiming arc, and then ... throwing it in the aiming arc"): with CHARGE 0 a
-- throw (any k over 0) lands STANDARD_M ahead, or, while aiming, where the crosshair points (up to AIM_MAX_M); a tap of
-- the drop button (k 0) still lets an item go half a metre ahead (START_M).
-- Inspector > Game settings > Throws.
shared.cb = shared.cb or {}
local K = tune.table("throws", {
  START_M = 0.5, -- m ahead the shortest throw lands (a tap; the arc starts here while charging)
  FULL_M = 12, -- m ahead the full throw lands on flat ground
  CHARGE_S = 0.9, -- s held past the tap for the full throw
  ANGLE = 42, -- degrees up the throw leaves the hand
  CHARGE = 0, -- 1: held longer throws further (the 9 Dec way); 0: one standard throw, LT aims it (G538)
  STANDARD_M = 4.5, -- m ahead a throw lands without aiming (G538: "four or five meters")
  AIM_MAX_M = 16, -- m: the farthest an aimed throw goes
  AIM_ANGLE_MAX = 70, -- degrees: an aimed throw up at a roof leaves steeper, up to this
}, "Throws")
shared.cb.throwCharges = function() return K.CHARGE == 1 end
-- shared.cb.proofAim[pid]: LT held in a proof run (zz_vn1212.lua KHY_OPTION_PROOF=g538 only)
shared.cb.throwAiming = function(person)
  if shared.cb.proofAim and shared.cb.proofAim[person.id] then return true end
  return person.held ~= nil and person.held("aim") == true
end
local GRAVITY = 9.81

shared.cb.throwK = function(t)
  local tap = shared.cb.tapS and shared.cb.tapS() or 0.1
  if t < tap then return 0 end
  return math.min(1, (t - tap) / math.max(0.05, K.CHARGE_S))
end

local function flatFacing(person)
  local f = person.facing()
  f = Vec(f.x, 0, f.z)
  return f:length() > 0.01 and f:normalized() or Vec(0, 0, 1)
end
shared.cb.throwFrom = function(person) return person.pos() + Vec(0, 1.3, 0) + flatFacing(person) * 0.35 end

-- The speed at angle a that covers d m flat and rise m up (negative: down): d = v cos a t, rise = v sin a t - g t^2 / 2.
-- nil when that angle can't get there (too steep a rise).
local function speedFor(d, rise, a)
  local c = math.cos(a)
  local den = 2 * c * c * (d * math.tan(a) - rise)
  if den <= 1e-3 then return nil end
  return math.sqrt(GRAVITY * d * d / den)
end
-- Where the crosshair points (the first thing the camera's ray meets, or AIM_MAX_M along it), within AIM_MAX_M of `from`
local function aimTarget(person, from)
  if not person.eye then return nil end
  local eye, dir = person.eye()
  if not eye or not dir then return nil end
  local hit = physics.raycast(eye + dir * 0.5, dir, 80)
  local at = hit and hit.pos or (eye + dir * (K.AIM_MAX_M + 4))
  local flat = Vec(at.x - from.x, 0, at.z - from.z)
  local d = flat:length()
  if d > K.AIM_MAX_M then at = Vec(from.x, at.y, from.z) + flat * (K.AIM_MAX_M / d) end
  return at
end
-- The aimed throw (G538): from the hand to the crosshair, at ANGLE or steeper for a target up high
shared.cb.throwAt = function(person, from)
  from = from or shared.cb.throwFrom(person)
  local at = aimTarget(person, from)
  if not at then return nil end
  local flat = Vec(at.x - from.x, 0, at.z - from.z)
  local d = math.max(0.3, flat:length())
  local way = flat:length() > 0.01 and flat:normalized() or flatFacing(person)
  local rise = at.y - from.y
  for deg = K.ANGLE, math.max(K.ANGLE, K.AIM_ANGLE_MAX), 4 do
    local a = math.rad(deg)
    local v = speedFor(d, rise, a)
    if v then return way * (v * math.cos(a)) + Vec(0, v * math.sin(a), 0), at end
  end
  return nil
end

-- The speed that lands a throw at angle a from height h on flat ground d m ahead: d = v cos a * t, 0 = h + v sin a t - g t^2 / 2.
shared.cb.throwVel = function(person, k)
  if K.CHARGE ~= 1 and (k or 0) > 0 then
    -- one throw (G538): aimed with LT, else the standard one
    if shared.cb.throwAiming(person) then
      local v = shared.cb.throwAt(person)
      if v then return v end
    end
    k = (K.STANDARD_M - K.START_M) / math.max(0.1, K.FULL_M - K.START_M)
  end
  local d = K.START_M + (K.FULL_M - K.START_M) * math.max(0, math.min(1, k or 0))
  local a = math.rad(K.ANGLE)
  local h = 1.3
  local c, s = math.cos(a), math.sin(a)
  local den = 2 * c * c * (d * math.tan(a) + h)
  local v = den > 1e-3 and math.sqrt(GRAVITY * d * d / den) or 2
  return flatFacing(person) * (v * c) + Vec(0, v * s, 0)
end

-- drop (optional): a thing that falls (a dropped or thrown item): a wall knocks it back a little and it falls on to the
-- ground, never stopping in the air at the wall (Kees 10 Dec 17:01: "dropping items ... makes them suspend in the air")
shared.cb.throwPath = function(from, vel, radius, drop)
  radius = radius or 0.1
  local pts, last, hit = { from }, from, nil
  for _ = 1, 240 do
    vel = vel + Vec(0, -GRAVITY / 60, 0)
    local flat = Vec(vel.x, 0, vel.z)
    local d = flat:length() / 60
    if d > 1e-4 then
      local w = physics.raycast(last, flat:normalized(), d + radius)
      if w and not drop then hit = "wall"; pts[#pts + 1] = w.pos; break end
      if w then
        hit = "wall"
        last = w.pos - flat:normalized() * (radius + 0.02)
        pts[#pts + 1] = last
        vel = Vec(-vel.x * 0.25, math.min(vel.y, 0), -vel.z * 0.25)
        flat = Vec(vel.x, 0, vel.z)
      end
    end
    local to = last + vel / 60
    if vel.y <= 0 then
      local g = physics.raycast(last, Vec(0, -1, 0), math.abs(vel.y / 60) + radius + 0.02)
      if g then pts[#pts + 1] = Vec(to.x, g.pos.y + radius, to.z); hit = "ground"; break end
    end
    last = to
    pts[#pts + 1] = to
  end
  return pts, hit
end

shared.cb.throwShow = function(person, k, from, vel)
  if not person.n or not shared.cb.throwArc then return end -- each player on this screen in their own view (G744)
  if not k then shared.cb.throwArc.set(nil, nil, person.n); return end
  local pts, hit = shared.cb.throwPath(from or shared.cb.throwFrom(person), vel or shared.cb.throwVel(person, k), 0.1)
  shared.cb.throwArc.set(pts, hit, person.n)
end
