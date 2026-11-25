-- luacheck: read globals cb
-- knockout.lua: knocked out (Kees 2026-11-24 22:05, design/05 "Slaps and
-- ragdolls" and "Flying wall stones"). A sweet-spot or air slap or a wall stone
-- flying fast drops a person as a ragdoll: they let go of what they carry,
-- lie a moment and get up by themselves. It takes no health.
--
--   shared.cb.knockOut(who, from, push, why) -> true when it knocked them down
--   shared.cb.isDown(who)                    -> true while they are down
--   hook "CbKnockedOut" (who, why) and "CbGotUp" (who)
--
-- The body is the engine's powered ragdoll (ragdoll.*), on the player's own
-- animated body. While it lies there the player takes no move or jump input
-- (person.down) and their feet follow the body, so they get up where they
-- fell. Numbers: data/match.json "knockout".

local match = cb.data("match") or {}
local K = match.knockout or { stone_mps = 6, max_s = 2, protect_s = 1.5 }
shared.cb = shared.cb or {}

local DEBUG = kke.option and kke.option("proof") == "knockout"
local downs = {}   -- who -> {at, body, why}
local bodies = {}  -- who -> model instance that has a ragdoll
local guard = {}   -- who -> time until they can't be knocked down again

local function ragdollFor(person)
  local body = person.body and person.body()
  if not body or not ragdoll then return nil end
  if bodies[person.id] ~= body then
    local ok, why = ragdoll.add(body, { mass = 75, tuning = "knockout" }) -- ragdoll/knockout.ragdoll.json: up again in about a second
    if not ok then
      print("knockout.lua: no ragdoll for " .. person.id .. " (" .. tostring(why) .. ")")
      return nil
    end
    bodies[person.id] = body
  end
  return body
end

shared.cb.isDown = function(who) return downs[who] ~= nil end

-- lift (optional): m/s up as well (a blast throws the body up, TASKS 1.29); a slap lifts 1
shared.cb.knockOut = function(who, from, push, why, lift)
  local person = shared.cb.people and shared.cb.people[who]
  if not person or not person.playing() or downs[who] then return false end
  if (guard[who] or 0) > kke.time() then return false end
  if shared.cb.protectedFor and shared.cb.protectedFor(who) > 0 then return false end
  local body = ragdollFor(person)
  if not body then return false end
  local me = person.pos()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or person.facing() * -1
  if shared.cb.dropCarried then shared.cb.dropCarried(who, dir * 2 + Vec(0, 2, 0)) end
  if person.loseGrip then person.loseGrip() end
  person.down(true)
  ragdoll.hit(body, me + Vec(0, 1.3, 0), dir * math.max((push or 6) * 0.6, 4) + Vec(0, lift or 1, 0), { fall = true, from = from })
  downs[who] = { at = kke.time(), body = body, why = why }
  if who == "p1" then
    -- player 1's camera swings out to the side of the fall and watches the
    -- body fly, land and get up (the walk camera sat low behind a body that
    -- fell toward it, or under it: frames 2026-11-24 showed only a red blob)
    local land = me + dir * 1.8
    local side = Vec(-dir.z, 0, dir.x)
    if (camera.position() - land):dot(side) < 0 then side = side * -1 end -- the side it already looks from
    local eye = land + side * 5.5 + Vec(0, 2.6, 0)
    local clear = camera.clear -- not inside a wall or its pieces
    if clear then eye = clear(land + Vec(0, 1.0, 0), eye, { radius = 0.2, rays = 6 }) or eye end
    downs[who].eye, downs[who].look = eye, land + Vec(0, 0.4, 0)
    camera.hold(eye, downs[who].look, { blend = 0.35 })
  end
  if camera.shake then camera.shake(0.8, 0.5) end
  print(string.format("knockout: %s knocked out by %s", who, tostring(why)))
  hook.Run("CbKnockedOut", who, why)
  return true
end

local function getUp(who, d)
  local person = shared.cb.people[who]
  downs[who] = nil
  guard[who] = kke.time() + K.protect_s
  if person then person.down(false) end
  if d and d.forced then ragdoll.remove(d.body); bodies[who] = nil end
  if d and d.eye then camera.release() end
  print(string.format("knockout: %s got up after %.1f s", who, kke.time() - (d and d.at or kke.time())))
  hook.Run("CbGotUp", who)
end

hook.Add("Think", "cb.knockout", function()
  for who, d in pairs(downs) do
    local person = shared.cb.people[who]
    local info = ragdoll.info(d.body)
    if info and info.physical then
      -- the feet (and the camera) stay with the body: they get up where it lies
      if person then person.teleport(info.feet) end
      if DEBUG and kke.time() >= (d.log or 0) then
        d.log = kke.time() + 0.5
        local p = person and person.pos() or Vec(0, 0, 0)
        print(string.format("knockout debug: %s %s feet %.2f %.2f %.2f player %.2f %.2f %.2f", who, info.state, info.feet.x, info.feet.y, info.feet.z, p.x, p.y, p.z))
      end
      if kke.time() - d.at > K.max_s + 4 then d.forced = true; getUp(who, d) end
    elseif kke.time() - d.at > 0.2 then
      getUp(who, d)
    end
  end
end)

-- A slap released on the sweet spot, or any slap from the air, knocks you
-- out (slap.lua passes {sweet, air}; Kees's voice notes, TASKS 1.33).
hook.Add("CbSlap", "cb.knockout.slap", function(from, dir, push, _, reach, who, how)
  if not (how and (how.sweet or how.air)) then return end
  shared.cb.each(function(person)
    if person.id == who then return end
    local off = person.pos() + Vec(0, 1.1, 0) - from
    local flat = Vec(off.x, 0, off.z)
    if flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 then
      shared.cb.knockOut(person.id, from, push, how.sweet and "a sweet-spot slap" or "an air slap")
    end
  end)
end)

-- A wall stone that hits a person fast. The engine runs "BreakableHit"
-- (pos, velocity, h) when a breakable piece of at least 4 m/s and 15 J hits
-- a physics character (h = {character, speed, mass, energy, breakable}).
-- Our own floor: stone_mps in match.json. The person is whoever stands
-- nearest the hit (within 1.2 m of their middle).
hook.Add("BreakableHit", "cb.knockout.stone", function(pos, velocity, h)
  local speed = (h and h.speed) or (velocity and velocity:length()) or 0
  if speed < K.stone_mps then return end
  local best, bestD = nil, 1.2
  shared.cb.each(function(person)
    local d = (person.pos() + Vec(0, 0.9, 0) - pos):length()
    if d < bestD then best, bestD = person, d end
  end)
  if best then
    local back = velocity and velocity:length() > 0.01 and velocity:normalized() or Vec(0, 0, 1)
    shared.cb.knockOut(best.id, pos - back, math.min(speed, 12), "a flying stone")
  end
end)
