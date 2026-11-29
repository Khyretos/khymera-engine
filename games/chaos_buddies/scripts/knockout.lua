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

local DEBUG = khy.option and khy.option("proof") == "knockout"
local downs = {}   -- who -> {at, body, why}
local bodies = {}  -- who -> model instance that has a ragdoll
local guard = {}   -- who -> time until they can't be knocked down again

local function ragdollFor(person)
  local body = person.body and person.body()
  if not body or not ragdoll then return nil end
  -- the body can lose its ragdoll while we still remember it (Kees 2026-11-27: then ragdoll.hit failed
  -- after the player was already set down, and they lay there for good): ask, and add it again
  if bodies[person.id] == body and not pcall(ragdoll.info, body) then bodies[person.id] = nil end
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

-- Hit-stop (CB 2026-11-26): the whole game holds still for a few frames when a hit lands, so the impact reads
-- before the body moves (as fighting games do). Counted in frames, so it is the same at any speed.
local stopFrames, stopWas = 0, 1
shared.cb.hitStop = function(frames)
  if not khy.timeScale or (frames or 0) <= stopFrames then return end
  if stopFrames == 0 then stopWas = khy.timeScale() end
  stopFrames = frames
  khy.timeScale(0.05)
end

-- A slap that does not knock you out (CB 2026-11-26, "the fun of CB is slaps and ragdolls"): the body takes it
-- in the powered ragdoll and its own steps catch it (a stagger), you have no input till it stands again, and
-- the feet follow the body as when knocked out. Too big a push falls anyway (ragdoll.hit says "fall").
local staggers = {} -- who -> {at, body}
shared.cb.stagger = function(who, from, push, why)
  local person = shared.cb.people and shared.cb.people[who]
  if not person or not person.playing() or downs[who] or staggers[who] then return false end
  if (guard[who] or 0) > khy.time() then return false end
  if shared.cb.protectedFor and shared.cb.protectedFor(who) > 0 then return false end
  local body = ragdollFor(person)
  if not body then return false end
  local me = person.pos()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or person.facing() * -1
  local k = math.min((push or 3) * (K.stagger_share or 0.45), K.stagger_max or 4.2)
  local r = ragdoll.hit(body, me + Vec(0, 1.35, 0), dir * k + Vec(0, 0.2, 0), { from = from })
  local reaction = r and r.reaction or "none"
  print(string.format("knockout: %s takes %s: %s (%.1f m/s at the %s)", who, tostring(why), reaction, k, r and r.part or "?"))
  if reaction == "fall" then
    person.down(true)
    downs[who] = { at = khy.time(), body = body, why = why }
    if person.loseGrip then person.loseGrip() end
    hook.Run("CbKnockedOut", who, why)
  elseif reaction == "stagger" or reaction == "flinch" then
    person.down(true)
    staggers[who] = { at = khy.time(), body = body }
  end
  shared.cb.hitStop((K.hitstop_frames or {})[1] or 3)
  return true
end
shared.cb.isStaggered = function(who) return staggers[who] ~= nil end

-- lift (optional): m/s up as well (a blast throws the body up, TASKS 1.29); a slap lifts 1
shared.cb.knockOut = function(who, from, push, why, lift)
  local person = shared.cb.people and shared.cb.people[who]
  if not person or not person.playing() or downs[who] then return false end
  if (guard[who] or 0) > khy.time() then return false end
  if shared.cb.protectedFor and shared.cb.protectedFor(who) > 0 then return false end
  local body = ragdollFor(person)
  if not body then return false end
  local me = person.pos()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or person.facing() * -1
  -- From high on the chest and a little up (CB 2026-11-26): the body tips back over its feet as it flies, the
  -- limbs a beat behind the struck part (the push is that part's velocity change), instead of sliding flat.
  -- The hit first: if it fails, the player is never left down with nothing to stand them up again.
  local ok, why2 = pcall(ragdoll.hit, body, me + Vec(0, K.hit_height or 1.55, 0),
    dir * math.max((push or 6) * (K.launch_share or 0.75), 4) + Vec(0, lift or K.slap_lift or 2.2, 0), { fall = true, from = from })
  if not ok then
    print("knockout.lua: could not knock " .. who .. " down (" .. tostring(why2) .. ")")
    bodies[who] = nil
    return false
  end
  if shared.cb.dropCarried then shared.cb.dropCarried(who, dir * 2 + Vec(0, 2, 0)) end
  if person.loseGrip then person.loseGrip() end
  person.down(true)
  downs[who] = { at = khy.time(), body = body, why = why }
  shared.cb.hitStop((K.hitstop_frames or {})[2] or 6)
  -- The camera stays yours (Kees 2026-11-25 23:21: it never moves on its own): it follows the body, which
  -- Think keeps the feet on, and what is in the way is cut away round you. The old side camera held still
  -- while the body flew out of its view (cloud frame 2026-11-26, PROOF=c4throw: no player on screen).
  if camera.shake then camera.shake(0.8, 0.5) end
  print(string.format("knockout: %s knocked out by %s", who, tostring(why)))
  hook.Run("CbKnockedOut", who, why)
  return true
end

local function getUp(who, d)
  local person = shared.cb.people[who]
  downs[who] = nil
  guard[who] = khy.time() + K.protect_s
  if person then person.down(false) end
  if d and d.forced then ragdoll.remove(d.body); bodies[who] = nil end
  print(string.format("knockout: %s got up after %.1f s", who, khy.time() - (d and d.at or khy.time())))
  hook.Run("CbGotUp", who)
end

-- nil when the body has no ragdoll any more (ragdoll.info is an error then): they stand up below
local function infoOf(body)
  local ok, info = pcall(ragdoll.info, body)
  return ok and info or nil
end

hook.Add("Think", "cb.knockout", function()
  if stopFrames > 0 then
    stopFrames = stopFrames - 1
    if stopFrames == 0 then khy.timeScale(stopWas) end
  end
  for who, s in pairs(staggers) do
    local person = shared.cb.people[who]
    local info = infoOf(s.body)
    if info and info.physical and khy.time() - s.at < K.max_s then
      -- the steps carry you: the feet (and the camera) stay under the body (the capsule is placed, not
      -- simulated, while down: PlayerModule::setDown, so it doesn't shove its own ragdoll's legs)
      s.last = info.feet
      if person then person.teleport(info.feet) end
    elseif khy.time() - s.at > 0.1 then
      staggers[who] = nil
      if person and s.last then person.teleport(s.last) end -- where the body stands now
      if person and not downs[who] then person.down(false) end
      print(string.format("knockout: %s stands again after %.2f s", who, khy.time() - s.at))
    end
  end
  for who, d in pairs(downs) do
    local person = shared.cb.people[who]
    local info = infoOf(d.body)
    if info and info.physical then
      -- the feet (and the camera) stay with the body: they get up where it lies
      if person then person.teleport(info.feet) end
      if DEBUG and khy.time() >= (d.log or 0) then
        d.log = khy.time() + 0.5
        local p = person and person.pos() or Vec(0, 0, 0)
        print(string.format("knockout debug: %s %s feet %.2f %.2f %.2f player %.2f %.2f %.2f", who, info.state, info.feet.x, info.feet.y, info.feet.z, p.x, p.y, p.z))
      end
      if khy.time() - d.at > K.max_s + 4 then d.forced = true; getUp(who, d) end
    elseif khy.time() - d.at > 0.2 then
      getUp(who, d)
    end
  end
end)

-- A slap released on the sweet spot, any slap from the air, and a slide or
-- slide-jump slap knock you out (slap.lua passes {sweet, air, slide}; Kees's
-- voice notes, TASKS 1.33).
hook.Add("CbSlap", "cb.knockout.slap", function(from, dir, push, _, reach, who, how)
  if not (how and (how.sweet or how.air or how.slide)) then return end
  shared.cb.each(function(person)
    if person.id == who then return end
    local off = person.pos() + Vec(0, 1.1, 0) - from
    local flat = Vec(off.x, 0, off.z)
    local struck
    if how.hits then struck = how.hits[person.id] -- the hand touched them (hurtboxes.lua)
    else struck = flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.3 end
    if struck then
      local what = how.slide == "slide" and "a slide slap" or how.slide == "slidejump" and "a slide-jump slap"
        or how.sweet and "a sweet-spot slap" or "an air slap"
      shared.cb.knockOut(person.id, from, push, what)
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
