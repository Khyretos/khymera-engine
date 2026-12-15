-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- rival.lua: the blue rival, a simple AI opponent for the MVP (docs/SPEC.md
-- section 3 row 13, TASKS 1.11, DECISIONS D15 and D22).
--
-- What it does, as a loop of plain states:
--   fetch    walk to the nearest loose crate (the red pad's too: it steals)
--   carry    bring it to the blue pad at carry speed and put it down
--   buy      when the blue pad pays for C4, order it at the blue computer
--   plant    walk to the red base, stick the C4 on a column, walk away
--   wait     set it off, then back to fetch
--   stunned  a slap, a blast or a shot knocks it back and it drops its crate;
--            a big hit (stone, blast, knock-out slap) drops it as a ragdoll
-- It slaps you when you walk past it carrying a crate (you drop it).
--
-- Its body is the mannequin in team blue, walked along the navmesh by this
-- script (nav.path + nav.move), not by crowd.*. Walls are nav obstacles that
-- go when the wall part is gone.
-- Numbers: the RIVAL table below (speeds, reach, how long things take).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

-- KHY_OPTION_RIVAL=0: no rival (proof runs, a quiet base to test in).
if khy.option and khy.option("rival") == "0" then
  print("rival.lua: off (KHY_OPTION_RIVAL=0)")
  return
end
-- The match setup screen (setup.lua) can leave the CPU out (two players, or practice alone).
if shared.cb and shared.cb.setup and shared.cb.setup.cpus == 0 then
  print("rival.lua: off (match setup: no CPU)")
  return
end

local items = assert(shared.cb.file("items"))
shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("rival.lua: no bases yet (arena.lua failed?)")
  return
end

local DEBUG = khy.option and khy.option("rival_debug") == "1" -- KHY_OPTION_RIVAL_DEBUG=1: where it walks, 4 times a second
local RIVAL = {
  speed = 3.4,          -- m/s, a jog
  carry = 0.75,         -- speed share while carrying (data/crates.json carry_speed[2])
  reach = 1.1,          -- picks up / puts down within this
  slap_reach = 1.5,     -- slaps a player carrying a crate this close
  slap_every = 3.0,     -- seconds between its slaps
  think = 0.25,         -- seconds between decisions
  stun = 1.4,           -- seconds it is knocked out of its plan by a big hit
  repath = 1.0,         -- seconds between new paths to a moving goal
  skip_crate = 20,      -- seconds it leaves a crate alone that it couldn't get within reach of
  buy = "c4",           -- what it saves for (items.json key)
  retreat = 9,          -- metres it walks away from its own C4
  steal_every = 25,
  throw_m = 7,          -- throws its C4 from this close, when the way is clear     -- seconds between crates taken from your pad (loose crates first)
}
local crateData = shared.cb.file("crates") or {}
RIVAL.carry = (crateData.carry_speed or {})[2] or RIVAL.carry

local ME = (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue") -- (G693: red when cb_team put player 1 on blue)
local FOE = ME == "blue" and "red" or "blue"
local home, enemy = bases[ME], bases[FOE]
-- ---------------------------------------------------------------- navmesh (navmesh.lua builds it and its walls)
local blockers = shared.cb.navBlockers
local navInfo = shared.cb.navInfo
if not blockers then
  print("rival.lua: no navmesh (navmesh.lua failed?), the rival stays home")
  return
end
local function wallsInAt() return shared.cb.navWallsInAt() end
-- Your door (D42): a wall in its navmesh while it is shut, so it can only
-- come in through an open door or a hole it blew. Its own door it opens as
-- it reaches it and shuts behind itself.
local foeDoor
timer.Create("cb.rival.doors", 0.3, 0, function()
  local door = shared.cb.door
  if not door then return end
  local shut = not door.isOpen(FOE)
  if shut and not foeDoor then
    local d = bases[FOE].door
    foeDoor = nav.obstacle { pos = d.pos, size = Vec(math.max(d.size.x, 0.8), d.size.y, math.max(d.size.z, 0.8)) }
  elseif not shut and foeDoor then
    nav.remove(foeDoor)
    foeDoor = nil
  end
end)

-- ---------------------------------------------------------------- body
local model = models.load("assets/animations/UAL1_Standard.fbx")
local clips = {}
if model then
  for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
  -- (the walk and jog strides measured now, at load, not on its first step: shared.cb.stepRate)
  if shared.cb and shared.cb.stepRate then
    for _, n in ipairs({ "Walk_Loop", "Jog_Fwd_Loop" }) do if clips[n] then shared.cb.stepRate(model, clips[n], 1) end end
  end
end
local pos = nav.nearest(home.spawn) or home.spawn
-- `yaw` is its heading (0 = +Z). UAL's mannequin faces -Z in its file, so it
-- is drawn turned by models.front (Kees 2026-11-24: it ran backwards).
local FRONT = model and models.front(model) or 0
local yaw = home.gate.out.x > 0 and 90 or -90
local inst = model and models.spawn(model, { pos = pos, yaw = yaw + FRONT }) or nil
-- team blue the way the players get theirs (src/TeamColor.h): the body's colour replaced, not tinted (a tint
-- multiplies the mannequin's orange and read brown, clips 2026-11-29); a body without those materials takes it all over
-- (the blue team's own colours, _colours.lua: the lobby's "Other team's colour")
local MAIN, TRIM = Vec(0.12, 0.34, 0.92), Vec(0.22, 0.22, 0.24)
if shared.cb and shared.cb.teamColour then MAIN, TRIM = shared.cb.teamColour("blue") end
if inst and models.color then
  local okMain = pcall(models.color, inst, "M_Main", MAIN)
  if okMain then pcall(models.color, inst, "M_Joints", TRIM) else pcall(models.color, inst, nil, MAIN) end
end
shared.cb = shared.cb or {}
shared.cb.rivalBody = inst -- protect_look.lua fades it while the rival is protected

-- Its solid body (bug: players walked straight through it): a character
-- capsule (character.spawn, the controller the players use) that players
-- bump into. The navmesh walk below still decides where it goes; the capsule
-- is steered there each frame and `pos` is read back from it, so someone in
-- the way stops it. It goes while the body is a ragdoll (down or staggered)
-- and comes back when it stands, once nobody stands on that spot.
-- Rays (shots, slaps, ground checks) pass through it, so hits work as before.
local BODY = { radius = 0.3, height = 1.8, maxStep = 1.0, maxSpeed = 12, lead = 0.2 }
local capsule = nil
local stuckFor = 0
local parkTo = nil -- rivalPark (another script) put it here: the capsule jumps there next frame
local solidAt = nil -- where the capsule's feet are this frame, nil while it has none (shared.cb.rival().body)
local losHidden = false -- not drawn: out of player 1's character's sight (los.lua)
local drawnAt = nil -- where its model was put this frame (shared.cb.rival().drawn: the proof of a smooth walk)
-- KHY_OPTION_RIVAL_SMOOTH=0: drawn at the physics body as it was before (old vs new, zz_proof.lua rivalsmooth)
local SMOOTH = khy.option("rival_smooth") ~= "0"
local function someoneOn(p, r)
  local found = false
  if shared.cb.each then
    shared.cb.each(function(person)
      local o = person.pos() - p
      if Vec(o.x, 0, o.z):length() < r then found = true end
    end)
  end
  return found
end
local function bodyOn()
  if capsule or not character then return end
  if someoneOn(pos, BODY.radius * 2 + 0.1) then return end -- wait: don't stand up inside a player
  capsule = character.spawn { pos = pos, radius = BODY.radius, height = BODY.height, solid = true }
  stuckFor = 0
end
local function bodyOff()
  if capsule and character.valid(capsule) then character.remove(capsule) end
  capsule = nil
end
bodyOn()
local playing, playingRate
-- (a walk or run's rate kept to its move, shared.cb.stepRate: changed in place, models.speed, no restart)
local function play(name, speed)
  if not inst then return end
  speed = speed or 1
  if playing == name then
    if playingRate and math.abs(speed - playingRate) > 0.04 and models.speed then models.speed(inst, speed); playingRate = speed end
    return
  end
  local clip = clips[name] or clips.Idle_Loop
  if clip then models.play(inst, clip, true, speed) end
  playing, playingRate = name, speed
end
play("Idle_Loop")

-- ---------------------------------------------------------------- walking
-- ended: the path is walked to its last corner (or there was none). The goal
-- can still be out of reach there (PC 2026-11-28: a crate the mesh doesn't come
-- within reach of; it stood at the path's end from 20 s to 420 s).
local path, corner, goal, pathAt, ended = nil, 2, nil, 0, false
local pathLinks = nil -- nav.path's corner numbers where a jump link starts (it ends at the next corner)
local function goTo(p)
  goal = p
  pathAt = khy.time()
  local why
  path, why, pathLinks = nav.path(pos, p)
  if type(pathLinks) ~= "table" then pathLinks = nil end
  corner = 2
  ended = not path or #path < 2
  if DEBUG and not path then
    local a = nav.nearest(pos)
    print(string.format("rival debug: no path from %.2f %.2f to %.2f %.2f (%s); nearest mesh to it %s", pos.x, pos.z, p.x, p.z,
      tostring(why), a and string.format("%.2f %.2f %.2f", a.x, a.y, a.z) or "none"))
  end
end
local function stop() path, goal, ended = nil, nil, false end
local function near(p, r) local o = p - pos; return Vec(o.x, 0, o.z):length() < (r or RIVAL.reach) end

local carrying = nil -- crate id
-- Its plan is a state machine (Fetch, Carry, Buy, Break, Plant, Wait, Stunned) saved as animation/rival.fsm.json, so
-- it shows in the editor's State Machine panel and the arrows can be changed there (a save is picked up while it
-- runs). This script does each state's work and sends the events; the file says where each event goes.
local PLAN = fsm.create("rival")
local state, until_ = "fetch", 0 -- state: the plan's state in lower case (synced after every event)
local target = nil     -- crate id, or a point
local waitUntil, nextHit = 0, 0
local knock = Vec(0, 0, 0)
local ragdolled = false -- ragdoll.add done on its body
local downAt = nil      -- khy.time() it went down as a ragdoll, nil while up
local staggering = false -- downAt is a stagger, not a knock-down: a knock-down may still come (G567: the 5th face slap)
local nextSlap = 0
local hint = nil       -- a speech bubble over its head: what it says (only now and then, G591)
local marker = nil     -- the skull over its head while you look at it (G591)

-- For filmed proofs only (zz_proof.lua): stand here, facing `face`, for `seconds`.
local parkedUntil = 0
local reactUntil = 0 -- a hit clip plays (a flinch): the walk leaves the body alone till then
shared.cb.rivalPark = function(p, face, seconds)
  pos = nav.nearest(p) or p
  parkTo = pos -- the solid body goes too, in this script's own frame hook (only it may move its character)
  if face then yaw = math.deg(math.atan(face.x, face.z)) end
  parkedUntil = khy.time() + (seconds or 10)
end

local doorWaitFrom, doorWaitSaid -- (its door: waiting out of the leaf's way since, said so)
local function walk(dt)
  -- knock-back first: it slides along the mesh like a walk
  if knock:length() > 0.05 then
    pos = nav.move(pos, pos + knock * dt) or pos
    knock = knock * math.max(0, 1 - 4 * dt)
  end
  if khy.time() < reactUntil then return end
  if state == "stunned" then return play("Idle_Loop") end
  if khy.time() < parkedUntil then return play("Idle_Loop") end -- a proof put it somewhere (rivalPark)
  -- a new path to a goal now and then (it moves, doors open); standing at the end of one, only when the goal
  -- is somewhere else (the fresh path from there was one corner long and the end flickered off every second)
  local off = goal and Vec(goal.x - pos.x, 0, goal.z - pos.z):length() or 0
  if goal and (not ended or off > 0.5) and khy.time() - pathAt > RIVAL.repath then goTo(goal) end
  local c = path and path[corner]
  if not c then return play("Idle_Loop") end
  local to = Vec(c.x - pos.x, 0, c.z - pos.z)
  -- a corner counts as passed only when it is reached: passing it early cut
  -- the corner, the next leg then ran straight into the wall's end and it
  -- stuck at its house door (cloud check 2026-11-24). The body still sweeps
  -- round, as its yaw eases after the walk (below).
  -- a jump link starts at the corner before this one: when it stands at that corner, it hops to the link's far end
  if pathLinks and corner >= 2 then
    for _, startAt in ipairs(pathLinks) do
      if startAt == corner - 1 and path[corner - 1] then
        local from = path[corner - 1]
        if Vec(from.x - pos.x, 0, from.z - pos.z):length() < 0.6 then
          print(string.format("rival: hops %s the ledge at %.1f %.1f (y %.1f to %.1f)", c.y > from.y and "up" or "down", from.x, from.z, from.y, c.y))
          pos = Vec(c.x, c.y, c.z)
          if corner < #path then corner = corner + 1 else ended = true end
          return
        end
      end
    end
  end
  local last = corner >= #path
  -- (the last step is cut to the corner, so it lands on it; a few cm off it,
  -- the next leg ran into the gate jamb: 1 s stuck at its gate door)
  if to:length() < (last and 0.25 or 0.02) then
    if last then ended = true else corner = corner + 1 end -- stays on the last corner (it ran past: corner 4 of 3)
    return
  end
  local dir = to:normalized()
  local speed = RIVAL.speed * (carrying and RIVAL.carry or 1)
  local was = pos
  -- its own door swinging open toward it: it waits out of the leaf's way (door.lua waitAt; Kees 15 Dec 22:17)
  local step = pos + dir * math.min(speed * dt, to:length())
  local door = shared.cb.door
  if door and door.waitAt then
    local wait, why = door.waitAt(ME, pos, step, carrying)
    if wait then
      doorWaitFrom = doorWaitFrom or khy.time()
      if khy.time() - doorWaitFrom < door.waitS() then
        if not doorWaitSaid then doorWaitSaid = true; print("rival: " .. why) end
        return play(carrying and "Idle_Loop" or "Idle_Loop")
      end
    else
      doorWaitFrom, doorWaitSaid = nil, nil
    end
  end
  pos = nav.move(pos, step) or pos
  -- a corner right on the mesh edge it can't quite reach: take it as passed
  if not last and to:length() < 0.3 and (pos - was):length() < 0.002 then corner = corner + 1 end
  local want = math.deg(math.atan(dir.x, dir.z))
  local turn = ((want - yaw + 540) % 360) - 180
  yaw = yaw + turn * math.min(1, 10 * dt)
  local name = carrying and "Walk_Loop" or "Jog_Fwd_Loop"
  play(name, shared.cb.stepRate and shared.cb.stepRate(model, clips[name], speed) or 1) -- (feet at the move's pace)
end

local function facing()
  local r = math.rad(yaw)
  return Vec(math.sin(r), 0, math.cos(r))
end

-- ---------------------------------------------------------------- crates
-- It carries a crate the way the players do (crates.lua: grab and release),
-- the crate's model or box riding in front of its chest, level.
local held = nil -- the crate record
local function holdAt()
  local w, h = shared.cb.crateSize()
  return pos + facing() * (w * 0.5 + 0.25) + Vec(0, 1.0, 0), h
end

local function dropCrate(push)
  if not held then return end
  local c = held
  held, carrying = nil, nil
  shared.cb.release(c, holdAt(), yaw, push)
end

local function grab(c)
  shared.cb.grab(c, "rival")
  held, carrying = c, true
end
-- For filmed proofs only (zz_sightproof.lua G620): it holds this crate (as when it picks one up).
shared.cb.rivalGive = function(c) if c and not held then grab(c) end end

local function onPad(team, p)
  local b = bases[team].pad
  return p.x >= b.min.x and p.x <= b.max.x and p.z >= b.min.z and p.z <= b.max.z
end

-- Can it walk there now (doors and walls as they are)?
local function reachable(p)
  local a, b = nav.nearest(pos), nav.nearest(p)
  if not a or not b then return false end
  local pts, partial = nav.path(a, b)
  return pts ~= nil and not partial
end

-- The nearest loose crate; only when there is none, and at most every
-- steal_every seconds, the top crate of your pad (PC match 2026-11-23: it
-- stripped the red pad within seconds).
local nextSteal = 0
local skipUntil = {} -- crate -> khy.time(): it couldn't get within reach of it, left alone till then
local function pickCrate()
  local best, bestD, steal, stealD = nil, math.huge, nil, math.huge
  for c in pairs(shared.cb.crates or {}) do
    if (c.state == "rest" or c.state == "stack") and not c.build and shared.cb.isTop(c) and not onPad(ME, c.pos)
      and khy.time() >= (skipUntil[c] or 0) then
      local d = (c.pos - pos):length()
      if onPad(FOE, c.pos) then
        if d < stealD then steal, stealD = c, d end
      elseif d < bestD then
        best, bestD = c, d
      end
    end
  end
  if best then return best end
  if steal and khy.time() >= nextSteal and reachable(steal.pos) then return steal end
  return nil
end

-- The carried crate in front of its chest (a box it moves, or the model).
local heldBox
hook.Add("Think", "cb.rival.hold", function()
  if heldBox then physics.remove(heldBox); heldBox = nil end
  if not held then return end
  local at, h = holdAt()
  local w = shared.cb.crateSize()
  if held.inst then
    shared.cb.showCarried(held, at, yaw)
  else
    heldBox = physics.box { pos = at, size = Vec(w, h, w), color = Vec(0.78, 0.3, 0.22), static = true, yaw = yaw }
  end
end)

-- ---------------------------------------------------------------- the plan
-- Attitude (2026-12): what it says is picked from a few lines for each thing it does, so it trash-talks
-- instead of reading out its plan. A text with no lines here is said as it is.
local TALK = {
  ["Fetching crates"] = { "Fetching crates", "Crates, come to papa.", "Mine, mine, all mine.", "Don't mind me, just getting rich.", "Shopping time!" },
  ["Bringing a crate home"] = { "Bringing a crate home", "Another one for my collection!", "Thanks for the crate, sucker.", "Heavy... but worth it." },
  ["Breaking open my crates"] = { "Breaking open my crates", "Ooh, what did I get?", "Unboxing time!" },
  ["Going to blow up your base!"] = { "Going to blow up your base!", "Hope your house is insured!", "Knock knock. It's C4.", "Special delivery for Red!" },
  ["Blowing a hole in your wall!"] = { "Blowing a hole in your wall!", "Nice wall. Shame if something happened to it.", "I'm making a door." },
  ["C4 thrown, run!"] = { "C4 thrown, run!", "Fire in the hole!", "3... 2... bye!", "Cover your ears!" },
  ["Ow!"] = { "Ow!", "Hey! That's my face!", "Cheap shot!", "You'll pay for that!", "My lawyer will hear about this." },
  ["Mine now!"] = { "Mine now!", "Gimme that!", "Yoink!", "Butterfingers!" },
  ["Get off my lawn!"] = { "Get off my lawn!", "Wrong base, buddy!", "Hands off my crates!", "Intruder alert!" },
  ["Revenge!"] = { "Revenge!", "Oh, it's ON now.", "You slapped the wrong rival.", "Come here, you!" },
  ["Ordering backup"] = { "Ordering backup", "I'm calling my cousin.", "Time to even the odds." },
  edge = { "Ha! The edge got you!", "Where you going? The fun's here!", "Lost? Your base is THAT way.", "Running away already?" },
  boom = { "BOOM! Did you see that?", "Ka-BOOM! Ten out of ten.", "That's what I call renovation." },
}
local function flavour(text)
  local l = TALK[text]
  return l and l[math.random(#l)] or text
end
-- G591 (Kees 10 Dec 22:52: "a skull icon above an enemy you look at instead of the Blue rival text box ... a CPU you
-- look at sometimes throws an insult"): no box with its name and plan any more. While a player of the other team looks
-- at it, a skull (its mood) hangs over its head; what it says is a speech bubble, only while looked at and only now and
-- then. Inspector > Game settings > Rival marker
local TALK = tune.table("rivalMarker", {
  LOOK_DEG = 10, -- you look at it within this many degrees of its middle
  REACH_M = 40, -- and from no further than this
  TALK_CHANCE = 0.35, -- a thing it would say is said this often (while looked at)
  TALK_GAP_S = 4, -- s at least between two of its lines
  TALK_S = 2.6, -- s a line stays up
}, "Rival marker")
-- its mood (the skull's glyph, tabler-icons): neutral collecting, angry attacking, scared running from its C4, dizzy down.
-- (tabler has one skull: the moods are its mood faces and a spiral until Kees gives skull art for each)
local MOOD_GLYPH = { neutral = "\239\138\146", angry = "\239\139\158", scared = "\238\190\150", dizzy = "\239\138\148" }
local lookedAt, saidAt, sayUntil = false, -100, 0
local function say(text)
  if not sign then return end
  local now = khy.time()
  if not lookedAt or now - saidAt < TALK.TALK_GAP_S or math.random() > TALK.TALK_CHANCE then return end
  saidAt, sayUntil = now, now + TALK.TALK_S
  text = flavour(text)
  if not hint then
    hint = sign.add { pos = pos + Vec(0, 2.55, 0), title = text, style = "bubble", reach = 25 }
  else
    sign.text(hint, text)
  end
end

-- What it says over its head in each state.
local HINT = { fetch = "Fetching crates", carry = "Bringing a crate home", buy = "Ordering " .. items[RIVAL.buy].label,
  ["break"] = "Breaking open my crates", defend = "Get off my lawn!", plant = "Going to blow up your base!", wait = "C4 thrown, run!", stunned = "Ow!" }
-- The plan's state now ("Fetch" -> "fetch"), also after the editor moved it.
local function sync()
  local path = fsm.state(PLAN) or ""
  state = (path:match("([%w_]+)$") or path):lower()
end
-- Something happened: the plan goes where its file says (`text`: what it says instead of the state's hint).
local function happen(event, text)
  local was = state
  fsm.send(PLAN, event)
  sync()
  if state ~= was then
    say(text or HINT[state] or state)
    print(string.format("rival: %.1f s %s on %s (%s)", khy.time(), state, event, tostring(text or HINT[state]))) -- a log of its plan (TASKS 1.11)
  end
end

-- When your house can't be reached (door shut, wall whole): the outer wall
-- panel nearest to it, to blow a way in (Kees 2026-11-23, D42).
-- Parts it already threw C4 at: a part tried twice is skipped, so it moves
-- on to fresh wall instead of blowing the same open hole again (TASKS 1.11
-- match run: C4s 3-5 all stuck at the same spot and the meter stayed at 18%).
local tried = {}
local function fresh(part)
  return not (shared.cb.partGone and shared.cb.partGone(part)) and (tried[part] or 0) < 2
end

local function wallToBreach()
  local best, bestD, bestPart
  for _, part in ipairs(enemy.wall.parts) do
    if part.kind == "panel" and fresh(part) then
      local p = enemy.centre + part.pos
      local d = (p - pos):length()
      if not bestD or d < bestD then best, bestD, bestPart = p, d, part end
    end
  end
  if not best then return nil end
  local thinX = bestPart.size.x < bestPart.size.z
  local out = thinX and Vec(best.x > enemy.centre.x and 1 or -1, 0, 0) or Vec(0, 0, best.z > enemy.centre.z and 1 or -1)
  local stand = best + out * 3.0
  return Vec(best.x, 0, best.z) + out * 0.15, nav.nearest(stand) or stand, out, bestPart
end

local function columnToBlow()
  -- the red column nearest to the rival, approached from outside the base
  local best, bestD, bestPart
  for _, part in ipairs(enemy.parts) do
    if part.kind == "column" and fresh(part) then
      local p = enemy.centre + part.pos
      local d = (p - pos):length()
      if not bestD or d < bestD then best, bestD, bestPart = p, d, part end
    end
  end
  if not best then return nil end
  local out = Vec(best.x - enemy.house.x, 0, best.z - enemy.house.z):normalized()
  return best, nav.nearest(best + out * 1.0) or (best + out * 1.0), out, bestPart
end

-- Smarter (2026-12): it guards its pad, goes after whoever slapped or shot it (a grudge), and now and then
-- saves for an ally (ally.lua) instead of the next C4, more often when it is losing.
local RT = tune.table("rival", { -- Inspector > Game settings > Rival (Kees 2026-12-06 editor-first)
  DEFEND_PAD_M = 12,
  DEFEND_CARRY_M = 15,
  GRUDGE_M = 12,
  GRUDGE_S = 8,
  CHASE_S = 10,
}, "Rival")
local foeTarget = nil              -- {id, pos, kind = "person" | "ally"} it is chasing
local grudge, grudgeUntil = nil, 0 -- who hit it last
local calmUntil, chaseSince, foeSeenAt = 0, 0, -10
local saveForAlly = math.random() < 0.25
local buying = RIVAL.buy
local function flatLen(v) return Vec(v.x, 0, v.z):length() end
local function threatNear()
  local now = khy.time()
  if now < calmUntil then return nil end
  local best, bestScore
  local function consider(id, p, carryingIt, kind)
    if not p then return end
    if kind == "person" and shared.cb.protectedFor and shared.cb.protectedFor(id) > 0 then return end
    if shared.cb.outOfBounds and shared.cb.outOfBounds(p) then return end
    local dPad, dMe = flatLen(p - home.pad.centre), flatLen(p - pos)
    local score
    if dPad < RT.DEFEND_PAD_M then score = dPad end
    if carryingIt and dMe < RT.DEFEND_CARRY_M then score = math.min(score or 99, dMe * 0.5) end
    if grudge == id and now < grudgeUntil and dMe < RT.GRUDGE_M then score = math.min(score or 99, dMe * 0.3) end
    if score and (not bestScore or score < bestScore) then best, bestScore = { id = id, pos = p, kind = kind, grudge = grudge == id }, score end
  end
  if shared.cb.each then
    shared.cb.each(function(person)
      if person.team == FOE then consider(person.id, person.pos(), shared.cb.carriedBy and shared.cb.carriedBy(person.id), "person") end
    end)
  end
  for _, a in ipairs(shared.cb.allies and shared.cb.allies() or {}) do
    if a.team == FOE then consider(a.id, a.pos, a.carrying, "ally") end
  end
  return best
end
-- (other scripts call this; it is said in this script's own hook, which owns the sign)
local tauntQueued = nil
shared.cb.rivalTaunt = function(kind, person)
  if pos.y < -50 then return end -- stepped aside for player 2
  if kind == "edge" and person and person.team == FOE then tauntQueued = "edge" end
end
hook.Add("Think", "cb.rival.taunt", function()
  if tauntQueued then say(tauntQueued); tauntQueued = nil end
end)

local function decide()
  local now = khy.time()
  if shared.cb.over then return stop() end
  if now < parkedUntil then return end -- parked by a proof (rivalPark): no plan, no defending, until it is let go
  sync()
  if state == "stunned" then
    if now < until_ then return end
    happen("recovered")
  end

  -- defend: not while it carries a crate or is busy with an order or a C4
  if state == "fetch" or state == "defend" then
    local foe = threatNear()
    if foe then
      if state ~= "defend" then
        chaseSince = now
        target = nil
        happen("threat", foe.grudge and "Revenge!" or "Get off my lawn!")
      end
      foeTarget = foe
      foeSeenAt = now
      if now - chaseSince > RT.CHASE_S then
        calmUntil, grudge = now + 6, nil -- it can't catch them: back to work for a while
      elseif not goal or (goal - foe.pos):length() > 1 then
        goTo(nav.nearest(foe.pos) or foe.pos)
      end
      return
    elseif state == "defend" and now - foeSeenAt < 2.5 then
      return stop() -- they are protected a moment after a slap: it waits for them, arms crossed
    elseif state == "defend" then
      foeTarget = nil
      stop()
      happen("calm")
    end
  end

  if state == "fetch" then
    if shared.cb.pickupOn(ME) or shared.cb.building(ME) then
      happen("crates_waiting")
      return goTo(nav.nearest(home.pad.stand) or home.pad.centre)
    end
    local value = shared.cb.padValue and shared.cb.padValue(ME) or #shared.cb.padCrates(ME)
    local wantAlly = saveForAlly and items.ally and shared.cb.canSummon and shared.cb.canSummon(ME, "ally")
    local function affords(it) if shared.cb.canPay then return shared.cb.canPay(ME, it) end return value >= it.cost end
    if wantAlly and affords(items.ally) then
      buying = "ally"
      happen("can_buy", "Ordering backup")
      return goTo(nav.nearest(home.computer) or home.computer)
    elseif not wantAlly and affords(items[RIVAL.buy]) then
      buying = RIVAL.buy
      happen("can_buy")
      return goTo(nav.nearest(home.computer) or home.computer)
    end
    if not (target and shared.cb.crates[target] and (target.state == "rest" or target.state == "stack") and not target.build) then
      target = pickCrate()
    end
    if not target then return stop() end
    local p = target.pos
    if near(p) then
      if onPad(FOE, p) then nextSteal = khy.time() + RIVAL.steal_every end
      grab(target)
      target = nil
      happen("grabbed")
      return goTo(nav.nearest(home.pad.stand) or home.pad.centre)
    end
    if not goal or (goal - p):length() > 1 then goTo(nav.nearest(p) or p) end
    -- at the end of the path and still not within reach (the mesh stops short of it, or the path only got
    -- close): leave that crate alone for a while and pick another
    if ended then
      if DEBUG then
        print(string.format("rival debug: crate at %.2f %.2f out of reach from the path's end at %.2f %.2f, skipped", p.x, p.z, pos.x, pos.z))
        for _, b in ipairs(blockers) do
          local o = b.pos - pos
          if Vec(o.x, 0, o.z):length() < 4 then
            print(string.format("rival debug:   wall box there at %.2f %.2f size %.2f %.2f", b.pos.x, b.pos.z, b.size.x, b.size.z))
          end
        end
      end
      skipUntil[target] = khy.time() + RIVAL.skip_crate
      target = nil
      stop()
    end

  elseif state == "carry" then
    if not carrying then return happen("lost_crate") end
    if near(home.pad.centre, 2.9) then
      dropCrate(Vec(0, 0, 0)) -- next to the pad: it snaps into the stack (crates.lua)
      happen("dropped_home")
    end

  elseif state == "buy" then
    if near(home.computer, 2.0) then
      if shared.cb.order(ME, buying) then
        if buying == "ally" then saveForAlly = false end
        happen("ordered")
        return goTo(nav.nearest(home.pad.stand) or home.pad.centre)
      end
      happen("cant_buy")
    end

  elseif state == "break" then
    -- slap the yellow crates on its pad until the item is out, then take it
    if shared.cb.pickupOn(ME) and near(home.pad.centre, 3.0) then
      local key = shared.cb.takePickup(ME)
      if key ~= RIVAL.buy then return happen("wrong_item") end
      local col, stand, out, part = columnToBlow()
      if col and not reachable(stand) then
        col, stand, out, part = wallToBreach()
        happen("got_c4", "Blowing a hole in your wall!")
      else
        happen("got_c4")
      end
      if part then tried[part] = (tried[part] or 0) + 1 end
      print(string.format("rival: C4 target %s at %.1f %.1f %.1f (try %d)", part and part.kind or "?", col and col.x or 0, col and col.y or 0, col and col.z or 0, part and tried[part] or 0))
      target = { col = col, stand = stand, out = out }
      if shared.cb.attack then shared.cb.attack("rival") end
      return goTo(stand)
    end
    if not shared.cb.building(ME) and not shared.cb.pickupOn(ME) then return happen("nothing_left") end
    if near(home.pad.centre, 3.0) and now >= nextHit then
      nextHit = now + 0.6
      local dir = Vec(home.pad.centre.x - pos.x, 0, home.pad.centre.z - pos.z):normalized()
      yaw = math.deg(math.atan(dir.x, dir.z))
      if inst then play("Punch_Jab") end
      shared.cb.hitCrates(pos + Vec(0, 1.0, 0), dir, 3.0, 3) -- it stands at the pad's open side, 2.6 m from the middle
    end

  elseif state == "plant" then
    if not target or not target.col then return happen("no_target") end
    -- Throws it like you do (D39): from up to throw_m away, when nothing
    -- is in the way; otherwise it walks on toward the column.
    local aim = target.col + target.out * 0.2 + Vec(0, 1.0, 0)
    local hand = pos + Vec(0, 1.5, 0)
    local to = aim - hand
    local flat = Vec(to.x, 0, to.z):length()
    local clear = false
    if flat < RIVAL.throw_m then
      local hit = physics.raycast(hand, to:normalized(), to:length() + 0.5)
      clear = hit ~= nil and (hit.pos - aim):length() < 0.7
    end
    if clear or near(target.stand, 1.2) then
      local it = items[RIVAL.buy]
      local speed = it.throw_speed or 11
      local t = math.max(0.2, flat / speed)
      local v = Vec(to.x / t, (to.y + 0.5 * 9.81 * t * t) / t, to.z / t)
      yaw = math.deg(math.atan(to.x, to.z))
      play("throw")
      shared.cb.throwC4(hand + Vec(to.x, 0, to.z):normalized() * 0.4, v, it, "rival")
      waitUntil = now + 3.5 -- far enough away: it sets it off
      local away = Vec(pos.x - enemy.house.x, 0, pos.z - enemy.house.z):normalized()
      happen("thrown")
      return goTo(nav.nearest(pos + away * RIVAL.retreat) or home.pad.centre)
    end

  elseif state == "wait" then
    -- and not while it is still in the air (a soak at low fps: it set off
    -- nothing, and each blast went off one throw late)
    local inAir = shared.cb.c4InAir and shared.cb.c4InAir("rival") or 0
    if now >= waitUntil and (inAir == 0 or now >= waitUntil + 6) then
      shared.cb.detonate("rival")
      target = nil
      happen("detonated")
      say("boom")
      -- next: another C4, or (now and then, more often when it is behind) an ally first
      local d = shared.cb.demolished or {}
      local losing = (d[ME] or 0) > (d[FOE] or 0) + 0.05
      saveForAlly = math.random() < (losing and 0.7 or 0.3)
    end
  end
end
timer.Create("cb.rival.think", RIVAL.think, 0, decide)
say("Fetching crates")

-- ---------------------------------------------------------------- hits
local function protected() return shared.cb.protectedFor and shared.cb.protectedFor("rival") > 0 end

local function hit(push, from, big, at, shot) -- at: where it was touched (a slap's palm), else nil; shot: never down (G567)
  if protected() then return end
  local dir = Vec(pos.x - from.x, 0, pos.z - from.z)
  dir = dir:length() > 0.01 and dir:normalized() or facing() * -1
  dropCrate(dir * push * 0.6 + Vec(0, 2, 0))
  knock = dir * push
  if big then
    until_ = khy.time() + RIVAL.stun
    happen("hit")
    stop()
    target = nil
    -- knocked out like a person (TASKS 1.45/1.48): its body goes down as the
    -- engine's powered ragdoll (ragdoll/knockout.ragdoll.json, as knockout.lua)
    -- and gets up by itself; else the hit clip
    -- (PC 12 Dec, G567: the 4 quick face slaps before it each staggered it, so the 5th found it "down" and only played
    -- the hit clip: no knock-down) a stagger can still become a knock-down
    if inst and ragdoll and (not downAt or staggering) then
      if not ragdolled then
        local ok, why = ragdoll.add(inst, { mass = 75, tuning = "knockout" })
        ragdolled = ok and true or false
        if not ok then print("rival: no ragdoll (" .. tostring(why) .. ")") end
      end
      if ragdolled then
        knock = Vec(0, 0, 0) -- the ragdoll carries it now
        local K = (shared.cb.file("match") or {}).knockout or {}
        ragdoll.hit(inst, at or pos + Vec(0, K.hit_height or 1.55, 0), dir * math.max(push * (K.launch_share or 0.75), 4) + Vec(0, K.slap_lift or 2.2, 0),
          { fall = true, from = from })
        downAt = khy.time()
        staggering = false
        if shared.cb.impact then shared.cb.impact("cb_knockout", pos + Vec(0, 1.4, 0), dir * -1, math.min(1, 0.5 + push / 16)) end
        print("rival: knocked down")
        -- G571: the knock-down bubble (hit_words) listens on CbKnockedOut; knockout.lua only runs it for people.
        if hook and hook.Run then pcall(hook.Run, "CbKnockedOut", "rival", "slap") end
        return
      end
    end
    if inst then play(clips.Hit_Chest and "Hit_Chest" or "Idle_Loop") end
  elseif inst and ragdoll and not downAt and push >= 2 then
    -- a smaller hit staggers it (CB 2026-11-26, as a person, knockout.lua shared.cb.stagger): the powered
    -- ragdoll's own steps catch the push, its plan waits while the body is physical (downAt, below)
    if not ragdolled then
      local ok = ragdoll.add(inst, { mass = 75, tuning = "knockout" })
      ragdolled = ok and true or false
    end
    if ragdolled then
      local K = (shared.cb.file("match") or {}).knockout or {}
      -- a shot: a smaller push, braced, as a person's (knockout.lua stagger noFall; BUILD 92cc6a0dd vnfight: the shotgun's
      -- full stagger laid it down, "got up after 1.3 s", and shots never ragdoll you, Kees 10 Dec 22:15)
      local k = math.min(push * (K.stagger_share or 0.45), shot and (shared.cb.shotMaxMps and shared.cb.shotMaxMps() or 1.2) or K.stagger_max or 4.2)
      local r = ragdoll.hit(inst, at or pos + Vec(0, 1.35, 0), dir * k + Vec(0, 0.2, 0), { from = from, brace = shot and 1 or nil })
      if r and r.reaction ~= "braced" then
        knock = Vec(0, 0, 0)
        downAt = khy.time()
        staggering = true
        until_ = khy.time() + 0.3
        stop()
        happen("hit", "Hey!")
        print(string.format("rival: %s (%.1f m/s)", r.reaction, k))
        if shared.cb.impact then shared.cb.impact("cb_stagger", pos + Vec(0, 1.4, 0), dir * -1, math.min(1, push / 8)) end
        return
      end
    end
    -- the body braced (or has no ragdoll): still a hit you can see (2026-11-27, "I never saw a hit
    -- land"): the head snaps back with the hit clip, a shove back and a moment of daze
    if inst and not downAt then
      local c = clips.Hit_Head or clips.Hit_Chest
      if c then models.play(inst, c, false, 1.3); playing = "flinch" end
      reactUntil = khy.time() + 0.5
      knock = dir * math.max(knock:length(), math.min(push, 8) * 0.7)
      state, until_ = "stunned", khy.time() + 0.5
      stop()
      say("Ow!")
      print(string.format("rival: flinches (push %.1f)", push))
    end
  end
end
shared.cb.rivalHit = function(push, from, big) hit(push, from, big) end

-- Flying wall stones (Kees 2026-11-24, design/05): the rival is no physics
-- character, so the engine's BreakableHit never names it; it asks for the
-- fast pieces (breakable.flying) and one close to its middle stuns it like
-- a big slap. No health is lost.
local STONE_MPS = ((shared.cb.file("match") or {}).knockout or {}).stone_mps or 6
timer.Create("cb.rival.stones", 0.05, 0, function()
  -- (breakable.flying, engine rubble; plain indexing: rawget missed it, the
  -- binding sits behind the table's __index, PC MVP24)
  local flying = breakable.flying
  if pos.y < -50 or state == "stunned" or not flying then return end -- (y -100: it stepped aside for player 2)
  local ok, list = pcall(flying, STONE_MPS)
  if not ok or type(list) ~= "table" then return end
  local middle = pos + Vec(0, 0.9, 0)
  for _, piece in ipairs(list) do
    local p = piece.pos
    if p and (p - middle):length() < 0.8 then
      local v = piece.velocity or Vec(0, 0, 0)
      print(string.format("rival: hit by a flying stone at %.1f m/s", v:length()))
      shared.cb.rivalHit(math.min(v:length(), 12), p - (v:length() > 0.01 and v:normalized() or Vec(0, 0, 1)), true)
      return
    end
  end
end)

hook.Add("CbSlap", "cb.rival", function(from, dir, push, _, reach, who, how)
  if who == "rival" then return end
  local off = pos + Vec(0, 1.1, 0) - from
  local flat = Vec(off.x, 0, off.z)
  local struck
  if how and how.hits then struck = how.hits.rival -- the hand touched it (hurtboxes.lua)
  else struck = flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.4 end
  if struck then
    if who and who ~= "rival" and not protected() then grudge, grudgeUntil = who, khy.time() + RT.GRUDGE_S end -- it remembers
    -- down by the slap rules (G567: on the face, charged or the 5th quick one; knockout.lua slapVerdict);
    -- the body takes it where the hand touched (how.at)
    local down = shared.cb.slapVerdict and shared.cb.slapVerdict("rival", how) ~= nil
      or (not shared.cb.slapVerdict and (push >= 7 or (how and (how.sweet or how.air or how.slide))))
    hit(push, from, down, how and how.at)
    if shared.cb.hitFeedback then shared.cb.hitFeedback("rival", (how and how.at) or (pos + Vec(0, 1.2, 0)), from, who, push / 10) end -- (hit_feedback.lua)
  end
end)
hook.Add("CbMelee", "cb.rival", function(from, dir, reach, _, push, who)
  local off = pos + Vec(0, 1.1, 0) - from
  local flat = Vec(off.x, 0, off.z)
  if flat:length() < reach + 0.5 and flat:length() > 0.01 and flat:normalized():dot(dir) > 0.4 then
    hit(push + 3, from, true)
    if shared.cb.hitFeedback then shared.cb.hitFeedback("rival", pos + Vec(0, 1.2, 0), from, who, 1) end
  end
end)
hook.Add("CbBlast", "cb.rival", function(at, radius, push, _, who, spare)
  if spare == "rival" then return end -- its own hammer blow
  local d = (pos + Vec(0, 1, 0) - at):length()
  if d < radius then
    hit(push * (1 - d / radius), at, true)
    if shared.cb.hitFeedback then shared.cb.hitFeedback("rival", pos + Vec(0, 1.2, 0), at, who, 1 - d / radius) end
  end
end)
hook.Add("CbShot", "cb.rival", function(at, dir, _, who, from, knock)
  -- the shot's ray ended at `at`; the rival is hit if it stood on the ray before that
  -- (and after where it started: not behind the shooter)
  if who == "rival" then return end
  local chest = pos + Vec(0, 1.2, 0)
  local t = (chest - at):dot(dir)
  if t > 0 or (from and t < (from - at):dot(dir)) then return end
  local closest = at + dir * t
  -- its skin capsules on its real bones (hurtboxes.lua) when it has them: exact, and a head hit counts double
  -- (Kees 9 Dec 20:20); else the old 0.45 m round the chest
  local start = from or (at - dir * 2)
  local bh = shared.cb.shotHit and shared.cb.shotHit("rival", start, dir, (at - start):length() + 0.3)
  local inBoxes = shared.cb.hurtboxes and shared.cb.hurtboxes("rival")
  -- knock (items.json, per gun): a handgun shoves, a shotgun pellet throws it (8 or more stuns)
  if bh or (not inBoxes and (chest - closest):length() < 0.45) then
    if bh then closest = bh.at end
    if who and not protected() then grudge, grudgeUntil = who, khy.time() + RT.GRUDGE_S end
    hit(knock or 3, at - dir * 2, false, nil, true) -- (shots never drop it: G567, Kees 10 Dec 22:15)
    if shared.cb.hitFeedback then shared.cb.hitFeedback("rival", closest, from or (at - dir * 2), who, (knock or 3) / 8, bh ~= nil and bh.zone == "head") end
  end
end)

-- ---------------------------------------------------------------- it slaps you
local retired = false
hook.Add("Think", "cb.rival.slap", function()
  if retired or shared.cb.over or state == "stunned" or khy.time() < nextSlap then return end
  if khy.time() < parkedUntil then return end -- parked by a proof (rivalPark): it stands and takes it, no slapping back
  -- defending: the one it chases gets slapped, crate or not (2026-12)
  if state == "defend" and foeTarget then
    local at = foeTarget.pos
    if foeTarget.kind == "person" then
      local person = shared.cb.people and shared.cb.people[foeTarget.id]
      at = person and person.pos() or at
    else
      for _, a in ipairs(shared.cb.allies and shared.cb.allies() or {}) do if a.id == foeTarget.id then at = a.pos end end
    end
    if at and flatLen(at - pos) <= RIVAL.slap_reach then
      nextSlap = khy.time() + 1.6
      local dir = Vec(at.x - pos.x, 0, at.z - pos.z)
      dir = dir:length() > 0.01 and dir:normalized() or facing()
      yaw = math.deg(math.atan(dir.x, dir.z))
      -- a slap's swing, not a punch (G564, Kees 10 Dec 22:08: "enemies should not be able to punch, they should also slap")
      local c = clips[tune.text("cpu.slapClip", "Melee_Hook", "CPU slap clip", "The clip the rival and the buddies swing a slap with (an open-hand sweep; a jab reads as a punch)", nil)]
        or clips.Melee_Hook or clips.Punch_Cross or clips.Punch_Jab
      if inst and c then models.play(inst, c, false, 1.4); playing = "slap"; reactUntil = khy.time() + 0.45 end
      -- (through the hook, naming its target: a person or an ally reacts in its own script)
      hook.Run("CbSlap", pos + Vec(0, 1.1, 0), dir, 6, 4, RIVAL.slap_reach, "rival", { hits = { [foeTarget.id] = true } })
      if shared.cb.attack then shared.cb.attack("rival") end
      if foeTarget.grudge then grudge = nil end -- even now
      say(foeTarget.grudge and "Revenge!" or "Get off my lawn!")
      return
    end
  end
  shared.cb.each(function(person)
    if khy.time() < nextSlap or not shared.cb.carriedBy(person.id) then return end
    local me = person.pos()
    if (me - pos):length() > RIVAL.slap_reach then return end
    if shared.cb.protectedFor and shared.cb.protectedFor(person.id) > 0 then return end
    nextSlap = khy.time() + RIVAL.slap_every
    local dir = Vec(me.x - pos.x, 0, me.z - pos.z):normalized()
    hook.Run("CbSlap", pos + Vec(0, 1.1, 0), dir, 6, 4, RIVAL.slap_reach, "rival")
    if shared.cb.attack then shared.cb.attack("rival") end
    say("Mine now!")
  end)
end)

-- Player 2 joins the blue team, or a friend online (online.lua, "CbOnlineJoined"): the rival
-- steps aside (D24).
local function retire(why)
  if retired then return end
  retired = true
  dropCrate()
  stop()
  timer.Remove("cb.rival.think")
  if inst then models.remove(inst); inst = nil end
  bodyOff()
  if hint then sign.remove(hint); hint = nil end
  if marker then sign.remove(marker); marker = nil end
  pos = Vec(0, -100, 0) -- out of every hit test
  print("rival: " .. why .. ", the rival steps aside")
end
hook.Add("CbPlayerJoined", "cb.rival.retire", function(i, sameTeam)
  if sameTeam then return print("rival: player " .. tostring(i) .. " joined player 1's team, the rival stays") end
  retire("player " .. tostring(i) .. " took the other team")
end)
hook.Add("CbOnlineJoined", "cb.rival.retire", function() retire("a friend joined online") end)

-- ---------------------------------------------------------------- every frame
local openedOwn = false
local started, nextDebug, nextDoor = false, 0, 0
local signAt -- where its signs were last put
local markerMood -- the mood its skull shows now
hook.Add("Think", "cb.rival.walk", function(dt)
  if retired then return end
  if not started then
    -- the walls settle a moment after the last one goes in; then a fresh path
    if not wallsInAt() or khy.time() - wallsInAt() < 0.3 then return play("Idle_Loop") end
    started = true
    if goal then goTo(goal) end
    if DEBUG then
      local d = home.door
      if d then
        local across = d.slide.x ~= 0 and Vec(0, 0, 1) or Vec(1, 0, 0)
        local a, b = d.pos + across * 1.5, d.pos - across * 1.5
        local pts, why = nav.path(nav.nearest(a) or a, nav.nearest(b) or b)
        local na, nb, nd = nav.nearest(a), nav.nearest(b), nav.nearest(d.pos)
        print(string.format("rival debug: through its door %.2f %.2f: %s corners, %s; mesh at the door %s, sides %s / %s",
          d.pos.x, d.pos.z, pts and #pts or "no", tostring(why),
          nd and string.format("%.2f %.2f", nd.x, nd.z) or "none", na and string.format("%.2f %.2f", na.x, na.z) or "none",
          nb and string.format("%.2f %.2f", nb.x, nb.z) or "none"))
        for _, w in ipairs(blockers) do
          local o = w.pos - d.pos
          if Vec(o.x, 0, o.z):length() < 3.5 then
            print(string.format("rival debug:   at its door: wall box %.2f %.2f %.2f size %.2f %.2f %.2f", w.pos.x, w.pos.y, w.pos.z, w.size.x, w.size.y, w.size.z))
          end
        end
      end
      for _, b in ipairs(blockers) do
        local o = b.pos - pos
        if Vec(o.x, 0, o.z):length() < 6 then
          print(string.format("rival debug: wall box at %.2f %.2f size %.2f %.2f", b.pos.x, b.pos.z, b.size.x, b.size.z))
        end
      end
    end
  end
  if DEBUG and khy.time() >= nextDebug then
    nextDebug = khy.time() + 0.25
    local c = path and path[corner]
    print(string.format("rival debug: %.2f at %.2f %.2f %s, corner %d/%d -> %s", khy.time(), pos.x, pos.z, state,
      corner, path and #path or 0, c and string.format("%.2f %.2f", c.x, c.z) or "-"))
  end
  -- its own door: looked at 5 times a second (every frame was most of this hook's cost)
  local door = khy.time() >= nextDoor and shared.cb.door
  if door then
    nextDoor = khy.time() + 0.2
    local d = (door.pos(ME) - pos)
    local dist = Vec(d.x, 0, d.z):length()
    if dist < (door.cpuOpenM and door.cpuOpenM() or 2.2) and not door.isOpen(ME) then
      door.set(ME, true, pos)
      openedOwn = true
    elseif openedOwn and dist > 3.5 and door.isOpen(ME) then
      door.set(ME, false)
      openedOwn = false
    end
  end
  -- where the solid body really got to last frame (a player in the way stopped it)
  if parkTo then
    pos = parkTo
    parkTo = nil
    if capsule and character.valid(capsule) then character.teleport(capsule, pos) end
  elseif capsule then
    if character.valid(capsule) then
      -- the walk may be at most BODY.lead ahead of the body: blocked by a player, it waits for the body;
      -- shoved by a player, it stays put and the body steps back to it (it holds its ground)
      local c = character.position(capsule)
      local off = Vec(pos.x - c.x, 0, pos.z - c.z)
      if off:length() > BODY.lead then
        off = off:normalized() * BODY.lead
        local back = Vec(c.x + off.x, pos.y, c.z + off.z)
        pos = nav.move(pos, back) or back -- along the navmesh, so the walk never ends up off it
      end
    else
      capsule = nil
    end
  end
  if downAt then
    bodyOff() -- a ragdoll has no capsule: you can walk over it lying there
    -- down: it lies where the ragdoll lies and gets up there; its plan waits
    local info = inst and ragdoll.info(inst)
    if info and info.physical then
      pos = Vec(info.feet.x, pos.y, info.feet.z)
      until_ = khy.time() + 0.3
      if khy.time() - downAt > 8 then ragdoll.remove(inst); ragdolled = false; downAt = nil; staggering = false end -- never stuck down
    elseif khy.time() - downAt > 0.2 then
      print(string.format("rival: got up after %.1f s", khy.time() - downAt))
      downAt = nil
      staggering = false
      pos = nav.nearest(pos) or pos
      playing = nil
    end
  else
    local was = pos
    walk(dt)
    if not capsule then bodyOn() end -- up again: solid again
    if capsule then
      -- steer the capsule to where the walk wants to be this frame
      local c = character.position(capsule)
      local d = Vec(pos.x - c.x, 0, pos.z - c.z)
      if d:length() > BODY.maxStep then
        character.teleport(capsule, pos) -- a jump (a proof parked it): no walk
        character.move(capsule, Vec(0, 0, 0))
        stuckFor = 0
      else
        local v = dt > 0 and d * (1 / dt) or Vec(0, 0, 0)
        if v:length() > BODY.maxSpeed then v = v:normalized() * BODY.maxSpeed end
        -- stuck on rubble the navmesh doesn't know (not a player): hop, then free it after 3 s
        local wants = Vec(pos.x - was.x, 0, pos.z - was.z):length() > 0.001
        local moving = Vec(character.velocity(capsule).x, 0, character.velocity(capsule).z):length() > 0.3
        if wants and not moving and not someoneOn(c, 1.2) then stuckFor = stuckFor + dt else stuckFor = 0 end
        if stuckFor > 3 then
          character.teleport(capsule, pos)
          stuckFor = 0
          v = Vec(0, 0, 0)
        end
        character.move(capsule, v, stuckFor > 0.6 and character.grounded(capsule))
        -- stuck (G543: under 1 m in 1 s while it has a path, nav.stuck): its walk back to where its body is, and a new
        -- path (the heap it ran into is in the navmesh by now, nav.debris), not 3 s of pushing and then put through it
        if shared.cb.navDebrisOn and shared.cb.navDebrisOn() and goal and nav.stuck("rival", c, path ~= nil and not ended) then
          print(string.format("rival: stuck at %.1f %.1f, a new path", c.x, c.z))
          pos = Vec(c.x, pos.y, c.z)
          stuckFor = 0
          goTo(goal)
        end
      end
    end
  end
  -- drawn where the solid body is (never inside a player), else where the walk or the ragdoll put it
  local drawAt = pos
  solidAt = nil
  if capsule and not downAt and character.valid(capsule) then
    local c = character.position(capsule)
    -- drawn between physics steps (character.drawPosition): at character.position it stood still, then jumped, on a
    -- screen faster than the physics (Kees 2026-12-06 n89: the blue rival's "after image", teleporting)
    local d = (SMOOTH and character.drawPosition) and character.drawPosition(capsule) or c
    drawAt = Vec(d.x, pos.y, d.z)
    -- while the body keeps up with the walk (within 0.2 m: nothing in the way), draw the walk itself: it moves every frame
    -- by speed * dt, where the body (physics at 60 a second) varied 45 % a step on a 144 Hz screen (Kees 2026-12-09:
    -- "the rival jitters in position, frame by frame")
    if Vec(c.x - pos.x, 0, c.z - pos.z):length() < 0.2 then drawAt = Vec(pos.x, pos.y, pos.z) end
    solidAt = c
  end
  if inst then models.move(inst, drawAt, yaw + FRONT) end
  -- out of your character's sight: not drawn through a see-through wall, nor its sign (los.lua, G507), nor the crate it
  -- carries (G620)
  local hide = shared.cb.hiddenFromView and shared.cb.hiddenFromView("rival", drawAt, ME, shared.cb.losCopies and shared.cb.losCopies(inst, held and held.inst) or inst) or false
  if shared.cb.losFades then -- the engine fades its body (sight.*, G597)
    if hide ~= losHidden then losHidden = hide; signAt = nil end
  elseif inst and models.visible and hide ~= losHidden then losHidden = hide; pcall(models.visible, inst, not hide); signAt = nil end
  drawnAt = drawAt
  -- G591: is a player of the other team looking at it (and can see it)?
  local look = false
  if not losHidden and shared.cb.each then
    local mid = pos + Vec(0, 1.1, 0)
    local cosMax = math.cos(math.rad(TALK.LOOK_DEG))
    shared.cb.each(function(person)
      if look or person.team == ME or not person.playing() then return end
      local eye, fwd = person.eye()
      if not (eye and fwd) then return end
      local to = mid - eye
      local d = to:length()
      if d > 0.5 and d < TALK.REACH_M and to:dot(fwd) / (d * math.max(fwd:length(), 1e-3)) >= cosMax then look = true end
    end)
  end
  lookedAt = look
  local mood = (downAt or state == "stunned") and "dizzy" or state == "wait" and "scared"
    or (state == "defend" or state == "plant" or foeTarget) and "angry" or "neutral"
  if sign and look and not marker then
    marker = sign.add { pos = pos + Vec(0, 2.2, 0), title = "", icon = MOOD_GLYPH[mood], iconFont = "tabler-icons", style = "bare", reach = TALK.REACH_M }
    markerMood, signAt = mood, nil
  elseif marker and not look then
    sign.remove(marker); marker = nil
  elseif marker and mood ~= markerMood then
    markerMood = mood
    sign.set(marker, { icon = MOOD_GLYPH[mood] })
  end
  if hint and (not look or khy.time() > sayUntil) then sign.remove(hint); hint = nil end
  if (hint or marker) and (not signAt or (pos - signAt):length() > 0.02) then
    signAt = pos
    if marker then sign.move(marker, pos + Vec(0, 2.2, 0)) end
    if hint then sign.move(hint, pos + Vec(0, 2.65, 0)) end
  end
end)

-- what its walk is doing, for checks from the console
shared.cb.rivalDebug = function()
  local now = khy.time()
  return { path = path and #path or 0, corner = corner, goal = goal, parked = parkedUntil - now, react = reactUntil - now,
           down = downAt and now - downAt or nil, stuck = stuckFor, started = started, wallsIn = wallsInAt() ~= nil }
end
shared.cb.rival = function()
  -- solid: whether its capsule is in the world now (not while it lies as a ragdoll)
  return { pos = pos, facing = facing(), state = state, carrying = carrying,
           solid = solidAt ~= nil, body = solidAt, drawn = drawnAt }
end

print(string.format("rival: navmesh %d polygons in %.0f ms, body %s, saving for %s",
  navInfo.polygons or 0, navInfo.ms or 0, inst and "mannequin" or "none (no model)", RIVAL.buy))
