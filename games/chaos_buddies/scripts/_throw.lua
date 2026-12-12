-- _throw.lua: one throw for everything thrown by hand (Kees 9 Dec: "any throwable like a grenade or C4 ... should have
-- the charging arc ... you start from like 50 centimeters from you ... into a big arch, like a regular arch"; Y drops an
-- item as a small throw from the hand, held Y throws it far, "same as the crate").
--   shared.cb.throwVel(person, k)          -> velocity: k 0 lands about START_M ahead, k 1 the long throw (FULL_M)
--   shared.cb.throwFrom(person)            -> where the hand lets go
--   shared.cb.throwPath(from, vel, radius, drop) -> points, hit ("wall", "ground" or nil): the flight, gravity, walls turn it
--     (drop: it falls on after a wall, to the ground)
--   shared.cb.throwShow(person, k)         -> draws the arc while charging (throw_arc.lua, player 1); k nil hides it
--   shared.cb.throwK(t)                    -> the charge 0..1 after holding t s (past the tap)
-- Inspector > Game settings > Throws.
shared.cb = shared.cb or {}
local K = tune.table("throws", {
  START_M = 0.5, -- m ahead the shortest throw lands (a tap; the arc starts here while charging)
  FULL_M = 12, -- m ahead the full throw lands on flat ground
  CHARGE_S = 0.9, -- s held past the tap for the full throw
  ANGLE = 42, -- degrees up the throw leaves the hand
}, "Throws")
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

-- The speed that lands a throw at angle a from height h on flat ground d m ahead: d = v cos a * t, 0 = h + v sin a t - g t^2 / 2.
shared.cb.throwVel = function(person, k)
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
  if person.n ~= 1 or not shared.cb.throwArc then return end
  if not k then shared.cb.throwArc.set(nil); return end
  local pts, hit = shared.cb.throwPath(from or shared.cb.throwFrom(person), vel or shared.cb.throwVel(person, k), 0.1)
  shared.cb.throwArc.set(pts, hit)
end
