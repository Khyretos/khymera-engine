-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- rules.lua: the demolition meter and the win (docs/SPEC.md section 3, rows 3 and 4).
--
-- How much of a base still stands. The engine has no call for that yet
-- (asked for: breakable.standing, docs/DECISIONS.md D6), so this is the
-- STAND-IN: every wall part (not the footings, they are the foundation)
-- gets a grid of probe points, about one per half metre. A probe counts
-- as standing while a short ray across the wall still hits something at
-- the wall's depth there. Loose single pieces are rubble the rays don't
-- see, so they don't count. Each probe carries its share of its part's
-- volume, so the meter is a volume measure, as the design asks (05).
-- Rough edge: a loose brick lying exactly in the wall's place counts.
-- breakable.standing (engine, 2026-11-23) replaces it when the build has it:
-- see measureReal below. The probes stay as the fallback for an older engine.
--
-- shared.cb.demolished[team] = 0..1, updated twice a second.
-- Hook "MatchOver" (winner, loser) when a base passes win_demolish_pct.

local match = assert(cb.data("match"))
local WIN = (match.win_demolish_pct or 90) / 100
local TIME_LIMIT = (match.time_limit_min or 0) * 60

shared.cb = shared.cb or {}
shared.cb.demolished = { red = 0, blue = 0 }
shared.cb.over = false
local bases = shared.cb.bases
if not bases then
  print("rules.lua: no bases yet (arena.lua failed?)")
  return
end

-- Probes: { pos, normal, depth, weight }
local STEP = 0.5
local function probesFor(base)
  local list, total = {}, 0
  for _, part in ipairs(base.parts) do
    if part.kind ~= "footing" then
      local s = part.size
      local vol = s.x * s.y * s.z
      total = total + vol
      -- the thin axis is the one the rays cross
      local thinX = s.x <= s.z
      local normal = thinX and Vec(1, 0, 0) or Vec(0, 0, 1)
      local thick = thinX and s.x or s.z
      local long = thinX and s.z or s.x
      local nl = math.max(1, math.floor(long / STEP + 0.5))
      local nh = math.max(1, math.floor(s.y / STEP + 0.5))
      local mine = {}
      for i = 1, nl do
        for j = 1, nh do
          local a = (i - 0.5) / nl - 0.5
          local h = (j - 0.5) / nh - 0.5
          local along = thinX and Vec(0, 0, a * long) or Vec(a * long, 0, 0)
          local p = base.centre + part.pos + along + Vec(0, h * s.y, 0)
          mine[#mine + 1] = { pos = p, normal = normal, depth = thick }
        end
      end
      for _, pr in ipairs(mine) do
        pr.weight = vol / #mine
        list[#list + 1] = pr
      end
    end
  end
  return list, total
end

local probes = {}
for team, base in pairs(bases) do
  local list, total = probesFor(base)
  probes[team] = { list = list, total = total, standing = {}, seen = {}, cursor = 1 }
  for i = 1, #list do probes[team].standing[i] = true end
end

-- The ray starts this close to the wall face: a crate or a body leaning on
-- the wall can't get in between, so it never reads as a missing wall.
local REACH = 0.06
local function standingAt(pr)
  local from = pr.pos - pr.normal * (REACH + pr.depth / 2)
  local hit = physics.raycast(from, pr.normal, REACH + pr.depth)
  return hit ~= nil and math.abs(hit.distance - REACH) < 0.05
end

-- Probes a slice each tick, so a full pass takes about half a second.
local PER_TICK = 80
local function measure(team)
  local p = probes[team]
  local n = #p.list
  for _ = 1, math.min(PER_TICK, n) do
    local i = p.cursor
    -- once gone, a probe stays gone: nothing rebuilds walls in v1 (design/05)
    if p.standing[i] then
      local up = standingAt(p.list[i])
      if not p.seen[i] then
        -- the first look is the baseline: a probe that misses on an intact
        -- wall (a seam, a corner) never counts, so a new base reads 0%
        p.seen[i] = true
        if not up then p.total = p.total - p.list[i].weight end
      end
      p.standing[i] = up
    end
    p.cursor = i % n + 1
  end
  local left = 0
  for i = 1, n do
    if p.standing[i] then left = left + p.list[i].weight end
  end
  return 1 - left / p.total
end

local started = kke.time()
local function finish(loser)
  if shared.cb.over then return end
  shared.cb.over = true
  local winner = loser == "red" and "blue" or "red"
  print(string.format("match over: %s base %.0f%% demolished, %s wins", loser, shared.cb.demolished[loser] * 100, winner))
  hook.Run("MatchOver", winner, loser)
end

-- The real meter, once the engine has it (breakable.standing, from the engine
-- thread's next bundle): the structure's standing volume over its volume at
-- the start. The footings are in both numbers; they are a small, fixed share
-- (about 1.5 m^3 of ~60), taken out here so 100% means every wall part gone.
local footing = {}
for team, base in pairs(bases) do
  local v = 0
  for _, part in ipairs(base.parts) do
    if part.kind == "footing" then v = v + part.size.x * part.size.y * part.size.z end
  end
  footing[team] = v
end
local REAL = breakable.standing ~= nil
local function measureReal(team)
  local standing, total = breakable.standing(bases[team].structure)
  local f = footing[team]
  if total <= f then return 0 end
  return math.min(1, math.max(0, 1 - (standing - f) / (total - f)))
end

hook.Add("Tick", "cb.rules", function()
  if shared.cb.over then return end
  for team in pairs(probes) do shared.cb.demolished[team] = REAL and measureReal(team) or measure(team) end
  for team, d in pairs(shared.cb.demolished) do
    if d >= WIN then return finish(team) end
  end
  if TIME_LIMIT > 0 and kke.time() - started >= TIME_LIMIT then
    -- time up: the base with more demolished loses (time_up_rule)
    local r, b = shared.cb.demolished.red, shared.cb.demolished.blue
    if r ~= b then finish(r > b and "red" or "blue") end
  end
end)

shared.cb.timeLeft = function()
  if TIME_LIMIT <= 0 then return nil end
  return math.max(0, TIME_LIMIT - (kke.time() - started))
end

-- Spawn protection (design/02): spawn_protect_s seconds after each spawn
-- nothing can slap, shoot or throw you; it ends early when you attack
-- (items.lua and slap.lua call shared.cb.attack(who)). Bodies still push.
-- who: "p1", "p2" (scripts/_people.lua) or "rival".
local PROTECT = match.spawn_protect_s or 10
local protectedUntil = { p1 = kke.time() + PROTECT, p2 = kke.time() + PROTECT, rival = kke.time() + PROTECT }
shared.cb.protect = function(who) protectedUntil[who] = kke.time() + PROTECT end
shared.cb.attack = function(who) if who then protectedUntil[who] = 0 end end
shared.cb.protectedFor = function(who)
  local t = protectedUntil[who]
  if not t then return 0 end
  return math.max(0, t - kke.time())
end
-- Player 2 joins (split screen): blue spawn, facing their gate, protected.
hook.Add("CbPlayerJoined", "cb.rules.join", function()
  local p = shared.cb.people and shared.cb.people.p2
  if not p then return end
  p.teleport(bases.blue.spawn, bases.blue.gate.out)
  shared.cb.protect("p2")
  print("rules: player 2 joined the blue team")
end)

-- Developer key (F9): blasts the blue base's walls all round, to test the
-- meter and the win screen without playing a whole match.
input.define("cb_debug_demolish", "Debug: blow up the blue base", "F9")
hook.Add("Think", "cb.rules.debug", function()
  if not input.pressed("cb_debug_demolish") then return end
  local b = bases.blue
  local blasts = 0
  for _, part in ipairs(b.parts) do
    if part.kind == "column" then
      blasts = blasts + breakable.blast(b.centre + part.pos, 1.4, 3e6, 8)
    end
  end
  print(string.format("debug: blew the blue base's columns (%d bonds)", blasts))
end)

print(string.format("rules: demolition meter %s, win at %d%%",
  REAL and "breakable.standing (engine)" or string.format("stand-in probes (%d red, %d blue)", #probes.red.list, #probes.blue.list),
  math.floor(WIN * 100 + 0.5)))
