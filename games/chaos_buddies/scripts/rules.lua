-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- rules.lua: the demolition meter and the win (docs/SPEC.md section 3, rows 3 and 4).
--
-- How much of a base is gone: 95% the house in the middle, 5% the outer
-- wall (D30). With breakable.standing (engine, task 220c-B) it is the
-- standing volume of each structure; without it, the STAND-IN: every part
-- (not the footings, they are the foundation) gets a grid of probe points
-- about half a metre apart, and a probe stands while a short ray across the
-- part still finds it. Loose pieces are rubble the rays don't see. Each
-- probe carries its share of its part's volume, so it is a volume measure
-- too, as the design asks (05).
--
-- shared.cb.demolished[team] = 0..1, updated twice a second.
-- Hook "MatchOver" (winner, loser) when a base passes win_demolish_pct.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local match = assert(shared.cb.file("match"))
local setup = (shared.cb and shared.cb.setup) or {} -- the match setup screen's choices (setup.lua), over match.json
-- KHY_OPTION_WIN_PCT=<n> for a run (tests): a base that is n% down loses
local WIN = (tonumber(khy.option and khy.option("win_pct")) or setup.win_pct or match.win_demolish_pct or 90) / 100
local TIME_LIMIT = tonumber(khy.option and khy.option("time_s")) -- test switch KHY_OPTION_TIME_S (seconds)
  or (setup.time_limit_min or match.time_limit_min or 0) * 60
-- Sandbox (the lobby's Game row, or KHY_OPTION_SANDBOX=1): nobody wins and there is no clock. A base knocked down past
-- WIN goes on that team's down count and, after rules.sandbox.rebuild seconds (rules.lua's Inspector),
-- the whole field stands again for another round; the tally carries on (shared.cb.sandboxTally).
local SANDBOX = (khy.option and khy.option("sandbox") == "1") or setup.mode == "sandbox"
if SANDBOX then TIME_LIMIT = 0 end
shared.cb.sandbox = SANDBOX
-- a lobby row changed while the match is loaded (setup.lua: Game, Win when, Time limit): take it as it is now
hook.Add("CbSetupLive", "cb.rules", function(s)
  WIN = (tonumber(khy.option and khy.option("win_pct")) or s.win_pct or match.win_demolish_pct or 90) / 100
  TIME_LIMIT = tonumber(khy.option and khy.option("time_s")) or (s.time_limit_min or match.time_limit_min or 0) * 60
  SANDBOX = (khy.option and khy.option("sandbox") == "1") or s.mode == "sandbox"
  if SANDBOX then TIME_LIMIT = 0 end
  shared.cb.sandbox = SANDBOX
  print(string.format("rules: now %s, win at %d%%, time limit %s", SANDBOX and "sandbox" or "demolition", math.floor(WIN * 100 + 0.5),
    TIME_LIMIT > 0 and (TIME_LIMIT .. " s") or "none"))
end)
local K = tune.table("rules", { -- Inspector > Game settings > Rules (Kees 2026-12-06 editor-first)
  TIE = 0.01, -- at time up, bases closer than 1 point (the HUD shows whole percents) count as a tie: play on
  STEP = 0.5,
  REACH = 0.06,
  SLACK = 0.25,
  PER_TICK = 60,
  -- (G849, phone 97edafbf0: the meters cost 0.4 ms of every fixed step) the engine's meter (breakable.standing) is read
  -- this often, s; the win check still runs every step on the last reading
  MEASURE_S = 0.1,
}, "Rules")

shared.cb = shared.cb or {}
shared.cb.over = false
local bases = shared.cb.bases
if not bases then
  print("rules.lua: no bases yet (arena.lua failed?)")
  return
end
-- G154: every base the level has is a team (2 to 4); a base demolished past WIN is out, the last one standing wins
shared.cb.demolished = {}
for team in pairs(bases) do shared.cb.demolished[team] = 0 end
local out = {}

-- Each base has two structures (arena.lua, D30): the HOUSE, what has to
-- come down (95% of the meter), and the outer WALL, a protective ring that
-- counts for 5% at most. demolished = 0.05 * wall gone + 0.95 * house gone.
local WALL_SHARE = match.wall_share or 0.05

-- Probes: { pos, normal, depth, weight, misses }
local function probesFor(base, parts)
  local list, total = {}, 0
  for _, part in ipairs(parts) do
    if part.kind == "panel" or part.kind == "roof" then
      local s = part.size
      local vol = s.x * s.y * s.z
      total = total + vol
      -- the thin axis is the one the rays cross (y for a roof)
      local thin = (s.y <= s.x and s.y <= s.z) and "y" or (s.x <= s.z and "x" or "z")
      local normal = thin == "x" and Vec(1, 0, 0) or (thin == "z" and Vec(0, 0, 1) or Vec(0, 1, 0))
      local thick = s[thin]
      local u = thin == "y" and Vec(s.x, 0, 0) or (thin == "x" and Vec(0, 0, s.z) or Vec(s.x, 0, 0))
      local v = thin == "y" and Vec(0, 0, s.z) or Vec(0, s.y, 0)
      local nu = math.max(1, math.floor(u:length() / K.STEP + 0.5))
      local nv = math.max(1, math.floor(v:length() / K.STEP + 0.5))
      local mine = {}
      for i = 1, nu do
        for j = 1, nv do
          local p = base.centre + part.pos + u * ((i - 0.5) / nu - 0.5) + v * ((j - 0.5) / nv - 0.5)
          mine[#mine + 1] = { pos = p, normal = normal, depth = thick, misses = 0 }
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

local meters = {} -- team -> { house = {...}, wall = {...} }
for team, base in pairs(bases) do
  meters[team] = {}
  for _, which in ipairs({ "house", "wall" }) do
    local parts = which == "house" and base.parts or base.wall.parts
    local structure = which == "house" and base.structure or base.wall.structure
    local list, total = probesFor(base, parts)
    -- What the meter leaves out: the footings (the foundation), the wire and the
    -- steel frame (columns, beams): a blast can't take steel down, so a
    -- bare skeleton counts as demolished (D34). The probes skip them too.
    local footing = 0
    for _, part in ipairs(parts) do
      if part.kind == "footing" or part.kind == "column" or part.kind == "beam" or part.kind == "wire" then
        footing = footing + part.size.x * part.size.y * part.size.z
      end
    end
    local m = { list = list, total = total, standing = {}, seen = {}, cursor = 1, structure = structure, footing = footing }
    for i = 1, #list do m.standing[i] = true end
    meters[team][which] = m
  end
end

-- A probe stands while a short ray across the part still finds something in
-- the part's slab (give or take 25 cm: a wall that shifted after a hit still
-- stands). It is gone after 3 misses in a row, and once gone stays gone:
-- nothing rebuilds walls in v1 (design/05).
local function standingAt(pr)
  local from = pr.pos - pr.normal * (K.REACH + pr.depth / 2)
  local hit = physics.raycast(from, pr.normal, K.REACH + pr.depth + K.SLACK)
  return hit ~= nil and hit.distance > K.REACH - K.SLACK and hit.distance < K.REACH + pr.depth + K.SLACK
end

-- Probes a slice each tick, so a full pass takes about a second.
local function probeGone(m)
  local n = #m.list
  for _ = 1, math.min(K.PER_TICK, n) do
    local i = m.cursor
    if m.standing[i] then
      local up = standingAt(m.list[i])
      if not m.seen[i] then
        -- the first look is the baseline: a probe that misses on an intact
        -- part (a seam, a corner) never counts, so a new base reads 0%
        m.seen[i] = true
        if not up then m.total = m.total - m.list[i].weight; m.standing[i] = false end
      elseif up then
        m.list[i].misses = 0
      else
        m.list[i].misses = m.list[i].misses + 1
        if m.list[i].misses >= 3 then m.standing[i] = false end
      end
    end
    m.cursor = i % n + 1
  end
  local left = 0
  for i = 1, n do
    if m.standing[i] then left = left + m.list[i].weight end
  end
  return m.total > 0 and (1 - left / m.total) or 0
end

-- The real meter, once the engine has it (breakable.standing): standing
-- volume over the volume at the start, footings and steel frame left out
-- (if the frame itself comes down, its loss reads as wall gone: fine).
local REAL = breakable.standing ~= nil
local function realGone(m)
  local standing, total = breakable.standing(m.structure)
  if total <= m.footing then return 0 end
  return math.min(1, math.max(0, 1 - (standing - m.footing) / (total - m.footing)))
end

local function measure(team)
  local m = meters[team]
  local gone = REAL and realGone or probeGone
  return math.min(1, (1 - WALL_SHARE) * gone(m.house) + WALL_SHARE * gone(m.wall))
end

-- The clock runs from the walk-out of the lobby room, not while the lobby card is up (cloud 2026-11-30: a 5 min match
-- came out of the lobby with 3:08 left, and a short one was over before Start).
-- It counts only time played: not while the game's menu is up (the title menu before Play, pause, settings; Kees's
-- PC 2026-11-30: a match sat under the title menu for its whole limit and was over at the first look).
local started = true
local played, lastAt = 0, khy.time()
local function tickClock()
  local now = khy.time()
  -- (at most a quarter second a tick: a Tick missed while the game was paused is not played time)
  if started and not (ui and ui.menuOpen and ui.menuOpen()) then played = played + math.min(now - lastAt, 0.25) end
  lastAt = now
end
hook.Add("CbLobbyOpen", "cb.rules.clock", function() started = nil; played = 0 end)
hook.Add("CbLobbyWalkedOut", "cb.rules.clock", function() started = true; played = 0; lastAt = khy.time() end)
local function standing()
  local left = {}
  for team in pairs(bases) do if not out[team] then left[#left + 1] = team end end
  table.sort(left)
  return left
end
-- in shared.cb: one round end for the game, even when rules.lua has loaded twice (the first load and the lobby's reload)
local function sandboxDown(team)
  if shared.cb.sandboxDownAt then return end
  local wait = tune.number("rules.sandbox.rebuild", 10, 2, 60, "Sandbox rebuild (s)",
                           "Sandbox: how long after a base is knocked down the bases stand again.")
  shared.cb.sandboxDownAt = khy.time() + wait
  local tally = shared.cb.sandboxTally or {}
  shared.cb.sandboxTally = tally
  tally[team] = (tally[team] or 0) + 1
  local parts = {}
  for t, n in pairs(tally) do parts[#parts + 1] = string.format("%s %d", t, n) end
  table.sort(parts)
  local msg = string.format("%s base is down! The bases stand again in %.0f s (down so far: %s)", team, wait, table.concat(parts, ", "))
  print("sandbox: " .. msg)
  if shared.cb.feed then shared.cb.feed(msg) end
end
local function finish(loser)
  if SANDBOX then return sandboxDown(loser) end
  if shared.cb.over or out[loser] then return end
  out[loser] = true
  local left = standing()
  if #left > 1 then
    print(string.format("%s base %.0f%% demolished: %s is out, %d teams left", loser, shared.cb.demolished[loser] * 100, loser, #left))
    hook.Run("TeamOut", loser)
    return
  end
  shared.cb.over = true
  local winner = left[1] or loser
  print(string.format("match over: %s base %.0f%% demolished, %s wins", loser, shared.cb.demolished[loser] * 100, winner))
  hook.Run("MatchOver", winner, loser)
end
shared.cb.finish = finish -- online.lua: a joiner's match ends when the host's does

local stale = false
local suddenDeath = false
local nextMeasure = 0
hook.Add("Tick", "cb.rules", function()
  tickClock()
  if shared.cb.sandboxDownAt and khy.time() >= shared.cb.sandboxDownAt then
    shared.cb.sandboxDownAt = nil
    print("sandbox: the bases stand again")
    cb.restart() -- every script loads again with the same setup (shared.cb.setup); the tally stays in shared.cb
    return
  end
  if shared.cb.over or stale then return end
  if shared.cb.bases ~= bases then
    -- arena.lua ran again on its own (its file or the level was saved): these
    -- meters count the old walls. Reload all scripts to start a fresh match.
    stale = true
    print("rules.lua: the arena was built again; the meter stops. Scripts (Lua) > Reload all starts a fresh match")
    return
  end
  -- A joiner online shows the host's meter and the host says who won (online.lua): its own walls follow the host's
  -- big pieces only, so its own measure read 3% where the host's read 6% (soucouyant 2026-11-28).
  if shared.cb.hostDecides then
    for team, d in pairs(shared.cb.hostMeter or {}) do shared.cb.demolished[team] = d end
    return
  end
  if not REAL or khy.time() >= nextMeasure then
    nextMeasure = khy.time() + K.MEASURE_S
    for team in pairs(meters) do shared.cb.demolished[team] = measure(team) end
  end
  if not started then return end -- in the lobby: nobody wins or goes out before the walk-out
  for team, d in pairs(shared.cb.demolished) do
    if d >= WIN and not out[team] then return finish(team) end
  end
  if TIME_LIMIT > 0 and started and played >= TIME_LIMIT then
    -- time up: the base with more demolished loses (time_up_rule)
    -- time up: the most demolished base still standing goes out, until one is left (a tie plays on)
    local left = standing()
    table.sort(left, function(a, b) return shared.cb.demolished[a] > shared.cb.demolished[b] end)
    -- "Tie" = within TIE of each other: settling rubble gives an untouched base a few hundredths of a percent, which
    -- picked a winner at 0% to 0% (cloud 2026-11-30, map 1 time-out: yellow, green, blue out at 0%, "red wins").
    if #left > 1 and shared.cb.demolished[left[1]] - shared.cb.demolished[left[2]] >= K.TIE then finish(left[1])
    elseif not suddenDeath then
      suddenDeath = true
      print("time up with the bases tied: sudden death")
      if shared.cb.feed then shared.cb.feed("Time up, tied! Sudden death: the next base knocked down goes out") end
    end
  end
end)

shared.cb.timeLeft = function()
  if TIME_LIMIT <= 0 then return nil end
  if not started then return TIME_LIMIT end
  return math.max(0, TIME_LIMIT - played)
end

-- Spawn protection (design/02): spawn_protect_s seconds after each spawn
-- nothing can slap, shoot or throw you; it ends early when you attack
-- (items.lua and slap.lua call shared.cb.attack(who)). Bodies still push.
-- who: "p1" .. "p4" (scripts/_people.lua) or "rival".
local PROTECT = tonumber(khy.option("protect") or "") or match.spawn_protect_s or 10
local protectedUntil = { rival = khy.time() + PROTECT }
for i = 1, 4 do protectedUntil["p" .. i] = khy.time() + PROTECT end
-- a proof run (KHY_OPTION_PROOF) starts player 1 unprotected: the protection pulse (protect_look.lua) drew your body
-- see-through in the first 10 s of every proof film (BUILD 4e75014fb vnitems 5-6 s, vnworld 9 s). KHY_OPTION_PROTECT=N keeps it.
-- A body picture (KHY_OPTION_CB_BODY, _bodies.lua) is a test run too (G957: the Human body films looked half see-through
-- at f600 and f900, solid at f1200: this pulse, not the body). KHY_OPTION_PROTECT=N keeps it there as well.
local testRun = khy.option("proof") or (khy.option("cb_body") or "") ~= ""
if testRun and not khy.option("protect") then
  protectedUntil.p1 = 0
  print("rules: a test run (KHY_OPTION_PROOF or KHY_OPTION_CB_BODY): player 1 starts without spawn protection, so the body is solid (KHY_OPTION_PROTECT=N keeps it)")
end
shared.cb.protect = function(who) protectedUntil[who] = khy.time() + PROTECT end
shared.cb.attack = function(who) if who then protectedUntil[who] = 0 end end
shared.cb.protectedFor = function(who)
  local t = protectedUntil[who]
  if not t then return 0 end
  return math.max(0, t - khy.time())
end
-- Players 2 to 4 join (split screen, G517), protected. Joined in the lobby (pad: press A, Versus.cpp): every other one
-- on the other team (2 and 4 the other team, 3 with player 1), at its spawn. Joined while a match runs (Versus.cpp sends
-- sameTeam, Kees 2026-12-10): player 1's team, at player 1's spawn. Side by side, so two never stand in one spot.
hook.Add("CbPlayerJoined", "cb.rules.join", function(i, sameTeam)
  local people = shared.cb.people
  local id = "p" .. tostring(i)
  local p = people and people[id]
  if not p then return end
  local team = sameTeam and (people.p1 and people.p1.team or "red") or (bases.blue and "blue" or "red")
  p.team = team
  local b = bases[team] or bases.red -- (one team: they play beside player 1)
  local out = b.gate.out
  local side = Vec(out.z, 0, -out.x) * (((i or 2) - 1) * 1.2)
  p.teleport(b.spawn + side, out)
  shared.cb.protect(id)
  print(string.format("rules: player %s joined the %s team%s", tostring(i), team, sameTeam and " (player 1's team)" or ""))
end)

-- Developer key (F9): blows the blue house down (every part, the outer
-- wall stays), to test the meter and the win screen without playing a
-- whole match.
input.define("cb_debug_demolish", "Debug: blow up the blue house", "F9")
hook.Add("Think", "cb.rules.debug", function()
  if not input.pressed("cb_debug_demolish") then return end
  local b = bases.blue
  if not b then return print("debug: no blue base on this map") end
  local blasts = 0
  for _, part in ipairs(b.parts) do
    if part.kind ~= "footing" then
      blasts = blasts + breakable.blast(b.centre + part.pos, 2.2, 4e6, 8)
    end
  end
  print(string.format("debug: blew the blue house (%d bonds)", blasts))
end)

print(string.format("rules: demolition meter %s, house %d%% + outer wall %d%%, win at %d%%",
  REAL and "breakable.standing (engine)" or string.format("stand-in probes (%d house, %d wall)", #meters.red.house.list, #meters.red.wall.list),
  math.floor((1 - WALL_SHARE) * 100 + 0.5), math.floor(WALL_SHARE * 100 + 0.5), math.floor(WIN * 100 + 0.5)))
