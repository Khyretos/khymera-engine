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
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local match = shared.cb.file("match") or {}
local K = match.knockout or { stone_mps = 6, max_s = 2, protect_s = 1.5 }
shared.cb = shared.cb or {}

local DEBUG = khy.option and khy.option("proof") == "knockout"
local downs = {}   -- who -> {at, body, why}
local bodies = {}  -- who -> model instance that has a ragdoll
local guard = {}   -- who -> time until they can't be knocked down again

-- Who goes down (G567, Kees 10 Dec 22:15-22:23): explosions and wall debris drop you; a slap only when it lands on the face
-- and is charged (a sweet spot, from the air, a slide) or is the HEAD_SLAPS-th quick one on the face in HEAD_WINDOW_S
-- seconds; any other slap is a hit and a stagger; shots never drop you; the pieces of a slapped crate never do. Getting up
-- you can't be hurt for UP_GUARD_S (as at the spawn) so you have time to react.
local RULES = tune.table("knockoutRules", {
  HEAD_SLAPS = 5,     -- quick slaps on the face in a row that drop you
  HEAD_WINDOW_S = 4,  -- s those must come within
  UP_GUARD_S = 1.0,   -- s you can't be hurt after getting up
  SHOT_MAX = 1.2,     -- m/s at most a shot pushes the body (it stays standing)
}, "Knock-downs")
local headSlaps = {} -- who -> {times}
shared.cb.shotMaxMps = function() return RULES.SHOT_MAX end -- (the rival's shot stagger too: rival.lua, G567)
-- shared.cb.slapVerdict(who, how) -> why (text) when this slap on `who` drops them, else nil. how: CbSlap's (sweet, air,
-- slide, zone, hits). Without hurt boxes (no zone known) the old rule: a sweet-spot, air or slide slap drops you.
-- The rival and the buddies ask it too (rival.lua, ally.lua).
shared.cb.slapVerdict = function(who, how)
  how = how or {}
  local charged = how.sweet or how.air or how.slide
  local touched = how.hits ~= nil and how.zone ~= nil -- (a body with no hurt boxes, a buddy: no zone, the old rule)
  if not touched then
    if not charged then return nil end
    return how.slide == "slide" and "a slide slap" or how.slide == "slidejump" and "a slide-jump slap"
      or how.sweet and "a sweet-spot slap" or "an air slap"
  end
  if how.zone ~= "head" then return nil end -- the body: a hit and a stagger
  if charged then return "a slap in the face" end
  local now = khy.time()
  local list = headSlaps[who] or {}
  headSlaps[who] = list
  list[#list + 1] = now
  while #list > 0 and now - list[1] > RULES.HEAD_WINDOW_S do table.remove(list, 1) end
  if #list >= RULES.HEAD_SLAPS then
    headSlaps[who] = nil
    return string.format("%d slaps in the face", RULES.HEAD_SLAPS)
  end
  return nil
end
-- shared.cb.upGuard(who) -> s left in which they can't be hurt (just got up)
local upGuard = {}
shared.cb.upGuard = function(who) return math.max(0, (upGuard[who] or 0) - khy.time()) end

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

-- Hit-stop: the engine's impact feedback now (scripts/_impact.lua, data/impact.json), with the shake and speed lines.

-- A slap that does not knock you out (CB 2026-11-26, "the fun of CB is slaps and ragdolls"): the body takes it
-- in the powered ragdoll and its own steps catch it (a stagger), you have no input till it stands again, and
-- the feet follow the body as when knocked out. Too big a push falls anyway (ragdoll.hit says "fall").
local staggers = {} -- who -> {at, body}
-- noFall: it never goes down (a shot, G567: Kees 10 Dec 22:15 "weapon shots should not ragdoll you"): a smaller push, braced
shared.cb.stagger = function(who, from, push, why, noFall)
  local person = shared.cb.people and shared.cb.people[who]
  if not person or not person.playing() or downs[who] or staggers[who] then return false end
  if (guard[who] or 0) > khy.time() then return false end
  if shared.cb.protectedFor and shared.cb.protectedFor(who) > 0 then return false end
  local body = ragdollFor(person)
  if not body then return false end
  local me = person.pos()
  local dir = Vec(me.x - from.x, 0, me.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or person.facing() * -1
  local k = math.min((push or 3) * (K.stagger_share or 0.45), noFall and RULES.SHOT_MAX or K.stagger_max or 4.2)
  local r = ragdoll.hit(body, me + Vec(0, 1.35, 0), dir * k + Vec(0, 0.2, 0), { from = from, brace = noFall and 1 or nil })
  local reaction = r and r.reaction or "none"
  -- (online: a stagger that falls goes to the other PCs as a fall, online.lua "cb.ko"; a stagger that stands does not,
  -- BUILD dry run 008071e25: the friend's body stood in a T-pose after the slaps)
  if reaction == "fall" and not noFall and shared.cb.netKO then shared.cb.netKO(who, Vec(0, 1.35, 0), dir * k + Vec(0, 0.2, 0), { fall = true, from = from }) end
  print(string.format("knockout: %s takes %s: %s (%.1f m/s at the %s)", who, tostring(why), reaction, k, r and r.part or "?"))
  if reaction == "fall" and not noFall then
    person.down(true)
    downs[who] = { at = khy.time(), body = body, why = why }
    if person.loseGrip then person.loseGrip() end
    hook.Run("CbKnockedOut", who, why)
  elseif reaction == "stagger" or reaction == "flinch" then
    person.down(true)
    staggers[who] = { at = khy.time(), body = body }
  end
  shared.cb.impact("cb_stagger", person.pos() + Vec(0, 1.4, 0), nil, math.min(1, (push or 4) / 8), who)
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
  local shove = dir * math.max((push or 6) * (K.launch_share or 0.75), 4) + Vec(0, lift or K.slap_lift or 2.2, 0)
  local ok, why2 = pcall(ragdoll.hit, body, me + Vec(0, K.hit_height or 1.55, 0), shove, { fall = true, from = from })
  if not ok then
    print("knockout.lua: could not knock " .. who .. " down (" .. tostring(why2) .. ")")
    bodies[who] = nil
    return false
  end
  if shared.cb.netKO then shared.cb.netKO(who, Vec(0, K.hit_height or 1.55, 0), shove, { fall = true, from = from }) end
  if shared.cb.dropCarried then shared.cb.dropCarried(who, dir * 2 + Vec(0, 2, 0)) end
  if person.loseGrip then person.loseGrip() end
  person.down(true)
  downs[who] = { at = khy.time(), body = body, why = why }
  shared.cb.impact("cb_knockout", me + Vec(0, 1.4, 0), dir * -1, math.min(1, 0.5 + (push or 6) / 16), who) -- shake, impact frames, speed lines
  -- The camera stays yours (Kees 2026-11-25 23:21: it never moves on its own): it follows the body, which
  -- Think keeps the feet on, and what is in the way is cut away round you. The old side camera held still
  -- while the body flew out of its view (cloud frame 2026-11-26, PROOF=c4throw: no player on screen).
  print(string.format("knockout: %s knocked out by %s", who, tostring(why)))
  hook.Run("CbKnockedOut", who, why)
  return true
end

local function getUp(who, d)
  local person = shared.cb.people[who]
  downs[who] = nil
  guard[who] = khy.time() + K.protect_s
  upGuard[who] = khy.time() + RULES.UP_GUARD_S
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

-- Slaps: slap.lua asks shared.cb.slapVerdict (above) for each person its hand struck and knocks them out or staggers them.

-- A wall stone that hits a person fast. The engine runs "BreakableHit"
-- (pos, velocity, h) when a breakable piece of at least 4 m/s and 15 J hits
-- a physics character (h = {character, speed, mass, energy, breakable}).
-- Our own floor: stone_mps in match.json. The person is whoever stands
-- nearest the hit (within 1.2 m of their middle).
hook.Add("BreakableHit", "cb.knockout.stone", function(pos, velocity, h)
  local speed = (h and h.speed) or (velocity and velocity:length()) or 0
  if speed < K.stone_mps then return end
  if h and shared.cb.isCrateShard and shared.cb.isCrateShard(h.breakable) then return end -- (a slapped crate's pieces: G567)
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
