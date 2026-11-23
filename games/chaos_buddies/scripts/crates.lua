-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- crates.lua: crate drops, carrying and the build pad count (docs/SPEC.md
-- section 3, rows 5, 6 and 7; design/04).
--
-- Drops: every `every_s` seconds (data/crates.json, preset from match.json)
-- a crate floats down under a parachute into the centre zone or the small
-- zone outside a gate, while the zone has fewer than its cap.
-- Carry: E (pad Y) picks up the crate in front of you; it rides in front of
-- your chest and you move at carry_speed[2] (75%). E again puts it down,
-- holding E for 0.35 s throws it. Every player can (scripts/_people.lua).
-- Pad: crates whose centre is inside a team's pad box count for that team.
--
-- For the other scripts, in shared.cb:
--   crates            id -> {zone, falling, carrier = "p1", "p2" or "rival"}
--   padCrates(team)   -> list of crate ids on that pad now
--   takeCrates(team, n) removes n crates from the pad (an order paid for); true if there were n
--   carriedBy(pid)    the crate id that player ("p1", "p2") carries, or nil
--   dropCarried(pid [, push])  they let go (a slap does this)

local data = assert(cb.data("crates"))
local match = assert(cb.data("match"))
local preset = data.presets[match.crate_preset or "normal"] or data.presets.normal
local SIZE = data.size_m or 0.9
local FALL = data.fall_speed or 2.5

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("crates.lua: no bases yet (arena.lua failed?)")
  return
end
local M = audio and audio.materials() or {}

-- Drop zones: the centre (big) and one in front of each gate (small).
local zones = {
  { name = "centre", pos = Vec(0, 0, 0), radius = 6, cap = preset.cap.centre },
  { name = "red_side", pos = bases.red.gate.pos + bases.red.gate.out * 7, radius = 2.5, cap = preset.cap.side },
  { name = "blue_side", pos = bases.blue.gate.pos + bases.blue.gate.out * 7, radius = 2.5, cap = preset.cap.side },
}

local crates = {}
shared.cb.crates = crates
local parachute = models and models.load(data.parachute_model or "SM_Prop_Parachute_01") or nil

local function inZone(zone)
  local n = 0
  for _, c in pairs(crates) do if c.zone == zone.name then n = n + 1 end end
  return n
end

local function drop(zone)
  local a, r = math.random() * math.pi * 2, math.sqrt(math.random()) * zone.radius
  local at = zone.pos + Vec(math.cos(a) * r, 22, math.sin(a) * r)
  -- a red crate (the common tier): wood, light enough to carry (about 45 kg)
  local id = physics.box { pos = at, size = Vec(SIZE, SIZE, SIZE), density = 60, color = Vec(0.78, 0.3, 0.22),
    material = M.Wood or 0, friction = 0.8 }
  local c = { id = id, zone = zone.name, falling = true }
  if parachute then c.chute = models.spawn(parachute, { pos = at + Vec(0, SIZE, 0) }) end
  crates[id] = c
end

local since = preset.every_s * 0.5
hook.Add("Tick", "cb.crates.drops", function(dt)
  if shared.cb.over then return end
  since = since + dt
  if since >= preset.every_s then
    since = 0
    -- the zone with the most room left gets the next crate (the centre most often)
    local best, room = nil, 0
    for _, z in ipairs(zones) do
      local free = z.cap - inZone(z)
      if free > room or (free == room and z.name == "centre" and free > 0) then best, room = z, free end
    end
    if best and room > 0 then drop(best) end
  end
  -- Parachutes: hold the fall to FALL m/s until the crate is near the ground.
  for id, c in pairs(crates) do
    if c.falling then
      local p, v = physics.position(id), physics.velocity(id)
      if p.y < SIZE * 0.6 + 0.05 or (c.carrier) then
        c.falling = false
        if c.chute then models.remove(c.chute); c.chute = nil end
      else
        if v.y < -FALL then physics.setVelocity(id, Vec(v.x * 0.9, -FALL, v.z * 0.9)) end
        if c.chute then models.move(c.chute, p + Vec(0, SIZE * 0.5, 0)) end
      end
    end
  end
end)

-- Carrying, for each player (scripts/_people.lua). The crate is pulled to a
-- point in front of the chest every tick: it still collides, so it bumps
-- walls and other crates. "interact" is the engine's own action (E, pad Y),
-- so it is rebindable with the rest.
local THROW_HOLD = 0.35
local speeds = data.carry_speed or { 1, 0.75, 0.5 }
local carry = {} -- person id -> {crate, held, start}

local function stateOf(person)
  carry[person.id] = carry[person.id] or {}
  return carry[person.id]
end

local function holdPoint(person)
  return person.pos() + person.facing() * 0.85 + Vec(0, 1.05, 0)
end

local function setCarried(person, id)
  local st = stateOf(person)
  if st.crate and crates[st.crate] then crates[st.crate].carrier = nil end
  st.crate = id
  if id then
    crates[id].carrier = person.id
    crates[id].zone = nil -- it no longer fills a drop zone
  end
  person.speed(id and speeds[2] or speeds[1])
end

shared.cb.carriedBy = function(pid)
  local st = carry[pid]
  return st and st.crate or nil
end

shared.cb.dropCarried = function(pid, push)
  local st, person = carry[pid], shared.cb.people[pid]
  if not st or not st.crate or not person then return end
  local id = st.crate
  setCarried(person, nil)
  st.held = false
  if push then physics.setVelocity(id, physics.velocity(id) + push) end
end

local function nearestCrate(person)
  local here, ahead = person.pos(), person.facing()
  local best, bestD = nil, 1.8
  for id, c in pairs(crates) do
    if not c.carrier and not c.falling then
      local off = physics.position(id) - here
      local flat = Vec(off.x, 0, off.z)
      local d = flat:length()
      if d < bestD and (d < 0.9 or flat:normalized():dot(ahead) > 0.3) then best, bestD = id, d end
    end
  end
  return best
end

-- Player 1's E also presses world buttons (the computer, an item on the
-- pad): next to one, E is the button's. Player 2's spots are in items.lua.
local function nearButton(person)
  if person.id == "p1" then return button and button.near() end
  return shared.cb.nearSpot and shared.cb.nearSpot(person)
end

hook.Add("Think", "cb.crates.carry", function()
  if shared.cb.over then return end
  shared.cb.each(function(person)
    local st = stateOf(person)
    if person.pressed("interact") then
      st.held, st.start = true, kke.time()
      if not st.crate and not nearButton(person) then
        local id = nearestCrate(person)
        if id then setCarried(person, id); st.held = false end -- this press picked it up
      end
    end
    if st.held and st.crate and not person.held("interact") then
      st.held = false
      local id = st.crate
      local throw = kke.time() - st.start >= THROW_HOLD
      setCarried(person, nil)
      physics.setVelocity(id, throw and (person.facing() * 7 + Vec(0, 3.5, 0)) or Vec(0, 0, 0))
    end
  end)
end)

hook.Add("Tick", "cb.crates.hold", function()
  shared.cb.each(function(person)
    local st = stateOf(person)
    if not st.crate then return end
    if not crates[st.crate] then st.crate = nil; person.speed(speeds[1]); return end
    local off = holdPoint(person) - physics.position(st.crate)
    if off:length() > 2.5 then return shared.cb.dropCarried(person.id) end -- caught on something: let go
    physics.setVelocity(st.crate, off * 14)
  end)
end)
shared.cb.each(function(person) person.speed(speeds[1]) end)

-- The pad count.
local function onPad(team, p)
  local box = bases[team].pad
  return p.x >= box.min.x and p.x <= box.max.x and p.z >= box.min.z and p.z <= box.max.z and p.y <= box.max.y + 1
end

shared.cb.padCrates = function(team)
  local list = {}
  for id, c in pairs(crates) do
    if not c.carrier and onPad(team, physics.position(id)) then list[#list + 1] = id end
  end
  return list
end

shared.cb.takeCrates = function(team, n)
  local list = shared.cb.padCrates(team)
  if #list < n then return false end
  for i = 1, n do
    physics.remove(list[i])
    crates[list[i]] = nil
  end
  return true
end

-- The count over each pad.
local padSigns = {}
for team, b in pairs(bases) do
  if sign then padSigns[team] = sign.add { pos = b.pad.centre + Vec(0, 2.6, 0), title = "Build pad", text = "0 crates", reach = 30 } end
end
local lastCount = {}
timer.Create("cb.crates.padsign", 0.25, 0, function()
  for team in pairs(bases) do
    local n = #shared.cb.padCrates(team)
    if n ~= lastCount[team] and padSigns[team] then
      lastCount[team] = n
      sign.text(padSigns[team], "Build pad", n == 1 and "1 crate" or (n .. " crates"))
    end
  end
end)

-- Crates that fall off the world are gone.
timer.Create("cb.crates.cleanup", 2, 0, function()
  for id, c in pairs(crates) do
    if physics.position(id).y < -10 then
      for pid, st in pairs(carry) do
        if st.crate == id then setCarried(shared.cb.people[pid], nil) end
      end
      if c.chute then models.remove(c.chute) end
      physics.remove(id)
      crates[id] = nil
    end
  end
end)

print(string.format("crates: preset %s, a crate every %g s, caps centre %d, sides %d",
  match.crate_preset or "normal", preset.every_s, preset.cap.centre, preset.cap.side))
