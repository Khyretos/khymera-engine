-- zz_netcheck.lua: the online proof (Kees 2026-12-13, the friends demo: "make sure all net elements work correctly ...
-- all data is transferred properly and all players control their own character"). Only with KHY_OPTION_NETCHECK=1 on
-- every PC of an online match. Once a second each PC sends what it sees ("cb.netcheck": its own player, the friends it
-- draws, the meter, the crates, how much of each base still stands); the others compare it with their own view and
-- print one line per element:
--   netcheck PASS|FAIL <element>: <numbers>
-- Elements: me-as-they-see-me (my body on their screen vs where I am), them-as-I-see-them (their body here vs where
-- they say they are), meter (red/blue % equal), crates (the same count), standing (each shared base structure's m^3).
-- A summary every 10 s: "netcheck summary: <element> <pass>/<total> ...". Read it in both PCs' logs.
-- KHY_OPTION_NETCHECK=auto: the same, and each PC plays a fixed script once a friend is in (below), for unattended runs.
local MODE = khy.option and khy.option("netcheck")
if MODE ~= "1" and MODE ~= "auto" then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not cbnet or not net then return print("netcheck: no cbnet in this build") end

local POS_M = tonumber(khy.option("netcheck_pos_m") or "") or 1.0 -- a body may trail its owner by this (lag at sprint speed)
local METER = 2 -- % points
local STAND = 0.05 -- share of the structure's volume
-- (kept in shared across a match's reload: the summary counts the whole run)
shared.cb = shared.cb or {}
shared.cb.netcheckTally = shared.cb.netcheckTally or {}
local tally = shared.cb.netcheckTally
-- Change moments (2-PC run on 6bd17ecb5: the last misses were single samples at the join, the next match's load and the
-- win): for SETTLE_S after this PC's load, after a friend's load (its "cb.netcheck2" says how long ago) and after a
-- friend first shows up, the two PCs are mid-change and nothing is compared; "netcheck SKIP" says so once.
local SETTLE_S = 3
local loadedAt = khy.time()
local friendLoadAt, friendSeenAt = {}, {}
local skipSaid = {}
local function settlingNow(who)
  local now = khy.time()
  friendSeenAt[who] = friendSeenAt[who] or now
  local why = (now - loadedAt < SETTLE_S and "this PC loaded") or (friendLoadAt[who] and now - friendLoadAt[who] < SETTLE_S
    and "the friend loaded") or (now - friendSeenAt[who] < SETTLE_S and "the friend just showed up") or nil
  if why and not skipSaid[why .. who] then
    skipSaid[why .. who] = true
    print(string.format("netcheck SKIP: %s (%d s: nothing compared)", why, SETTLE_S))
  elseif not why then
    skipSaid = {}
  end
  return why ~= nil
end
local function verdict(element, ok, text)
  local t = tally[element] or { pass = 0, total = 0 }
  tally[element] = t
  t.total = t.total + 1
  if ok then t.pass = t.pass + 1 end
  print(string.format("netcheck %s %s: %s", ok and "PASS" or "FAIL", element, text))
end

local function structures()
  local out = {}
  for _, team in ipairs({ "red", "blue" }) do
    local b = shared.cb.bases and shared.cb.bases[team]
    if b and b.wall and b.wall.structure then out[#out + 1] = b.wall.structure end
    if b and b.structure then out[#out + 1] = b.structure end
  end
  return out
end
local function standing()
  local out = {}
  for i, id in ipairs(structures()) do
    local ok, now, total = pcall(breakable.standing, id)
    out[i] = ok and now or -1
    out["t" .. i] = ok and total or -1
  end
  return out
end
local function crateCount()
  local n = 0
  if shared.cb.crateNet and shared.cb.crateNet.list then
    local list = shared.cb.crateNet.list(function() return "-" end)
    n = #list
  end
  return n
end
local function snapshot()
  local me = shared.cb.people and shared.cb.people.p1
  local p = me and me.pos()
  local seen = {}
  for _, r in ipairs(cbnet.remotes()) do
    if r.pos then seen[#seen + 1] = { id = r.id, x = r.pos.x, z = r.pos.z } end
  end
  local d = shared.cb.demolished or {}
  return { by = cbnet.playerId(0), x = p and p.x or 0, z = p and p.z or 0, seen = seen,
           red = d.red or 0, blue = d.blue or 0, crates = crateCount(), stand = standing(), role = (cbnet.state()) }
end

timer.Create("cb.netcheck.send", 1, 0, function()
  local _, on = cbnet.state()
  if on then net.send("cb.netcheck", snapshot()) end
end)

-- A jump of more than JUMP_M between two of a player's samples (the join's move to the blue spawn, getting on or off a
-- vehicle, the walk steps' teleports) is a teleport: for GRACE_S after it a body still on its way there is not counted
-- (the 2-PC run on 4f3fe46e4: them-as-I-see-them 59/65, the misses 66 to 72 m right after the join and the ride).
local JUMP_M, GRACE_S = 4, 1.5
local lastAt, jumpedAt = {}, {}
local function settling(key, x, z)
  local now, was = khy.time(), lastAt[key]
  lastAt[key] = { x, z }
  if not was or math.sqrt((x - was[1]) ^ 2 + (z - was[2]) ^ 2) > JUMP_M then jumpedAt[key] = now end -- (the first: the join)
  return jumpedAt[key] ~= nil and now - jumpedAt[key] < GRACE_S
end
hook.Add("NetMessage", "cb.netcheck", function(name, data)
  if name ~= "cb.netcheck" or type(data) ~= "table" then return end
  local mine = snapshot()
  local who = tonumber(data.by) or -1
  if settlingNow(who) then return end
  local meSettling = settling("me", mine.x, mine.z)
  local themSettling = tonumber(data.x) and tonumber(data.z) and settling("friend" .. who, tonumber(data.x), tonumber(data.z))
  -- my body on their screen
  for _, s in ipairs(type(data.seen) == "table" and data.seen or {}) do
    if tonumber(s.id) == mine.by then
      local d = math.sqrt((tonumber(s.x) - mine.x) ^ 2 + (tonumber(s.z) - mine.z) ^ 2)
      if not (meSettling and d > POS_M) then verdict("me-as-they-see-me", d <= POS_M, string.format("friend %d draws me %.2f m from where I am (%.1f,%.1f)", who, d, mine.x, mine.z)) end
    end
  end
  -- their body on my screen
  for _, s in ipairs(mine.seen) do
    if s.id == who then
      local d = math.sqrt((s.x - tonumber(data.x)) ^ 2 + (s.z - tonumber(data.z)) ^ 2)
      if not (themSettling and d > POS_M) then verdict("them-as-I-see-them", d <= POS_M, string.format("friend %d's body here is %.2f m from where they are (%.1f,%.1f)", who, d, tonumber(data.x), tonumber(data.z))) end
    end
  end
  local dr, db = math.abs((tonumber(data.red) or 0) - mine.red), math.abs((tonumber(data.blue) or 0) - mine.blue)
  verdict("meter", dr <= METER and db <= METER, string.format("red %.0f/%.0f blue %.0f/%.0f (friend %d / here)", tonumber(data.red) or 0, mine.red, tonumber(data.blue) or 0, mine.blue, who))
  verdict("crates", tonumber(data.crates) == mine.crates, string.format("friend %d has %s, here %d", who, tostring(data.crates), mine.crates))
  local st = type(data.stand) == "table" and data.stand or {}
  for i = 1, #structures() do
    local a, b, total = tonumber(st[i]), mine.stand[i], mine.stand["t" .. i]
    if a and b and a >= 0 and b >= 0 and total and total > 0 then
      verdict("standing", math.abs(a - b) <= STAND * total, string.format("structure %d: friend %d %.2f m3, here %.2f m3 of %.2f", i, who, a, b, total))
    end
  end
end)

local function summary()
  local parts = {}
  for _, e in ipairs({ "me-as-they-see-me", "them-as-I-see-them", "meter", "crates", "standing", "buddies", "drones", "vehicles", "match" }) do
    local t = tally[e]
    parts[#parts + 1] = string.format("%s %d/%d", e, t and t.pass or 0, t and t.total or 0)
  end
  print("netcheck summary: " .. table.concat(parts, ", "))
end
timer.Create("cb.netcheck.summary", 10, 0, summary)
-- ------------------------------------------------------------------ buddies, drones, vehicles
-- Their own message ("cb.netcheck2", "id x z;..." per element): where each one is on this PC. Each one the friend has
-- must be here too, within MOVER_M (they move: the list is up to 0.1 s old plus the smoothing).
local MOVER_M = 1.5
-- element -> time from which the autoplay has made one (below): from then on none on either PC is a FAIL too (BUILD dry
-- run 008071e25: two buddies landed on the host and "buddies 0/0" passed unnoticed)
local expectAt = {}
local function line(map)
  local out = {}
  for id, at in pairs(map or {}) do out[#out + 1] = string.format("%s %.2f %.2f", tostring(id), at[1], at[2]) end
  table.sort(out)
  return table.concat(out, ";")
end
local function vehiclesShown()
  local VN, out = shared.cb.netVehicles, {}
  if not (VN and vehicle) then return out end
  for _, v in ipairs(VN.landed()) do
    local ok, st = pcall(vehicle.state, v.id)
    if v.nid and ok and st and st.pos then out[v.nid] = { st.pos.x, st.pos.z } end
  end
  return out
end
local function movers()
  return { by = cbnet.playerId(0),
    bud = line(shared.cb.netAllies and shared.cb.netAllies.shown()),
    drn = line(shared.cb.netDrones and shared.cb.netDrones.shown()),
    veh = line(vehiclesShown()), mk = shared.cb.netMatchKey and shared.cb.netMatchKey() or "",
    age = math.floor((khy.time() - loadedAt) * 10) / 10 }
end
timer.Create("cb.netcheck.send2", 1, 0, function()
  local _, on = cbnet.state()
  if on then net.send("cb.netcheck2", movers()) end
end)
local function parse(text)
  local out, n = {}, 0
  -- one entry per ";" part (a bare %S+ took the ";" and the next id with it: two buddies or drones read as none, the
  -- 2-PC run on ab8748a00 "buddies 0/0, drones 0/0")
  for part in tostring(text or ""):gmatch("[^;]+") do
    local id, x, z = part:match("^%s*(%S+) (%S+) (%S+)%s*$")
    x, z = tonumber(x), tonumber(z)
    if id and x and z then out[id] = { x, z }; n = n + 1 end
  end
  return out, n
end
-- What this PC showed over the last LATE_S (a sample every 0.05 s): a friend's line is compared with the nearest of
-- these, so a mover drawn up to LATE_S late on the other PC passes and one drawn in the wrong place fails. The 2-PC runs
-- on 5ae27d2d5 and 07d288a7a failed buddies and drones on 1.5 to 2 m gaps while running: at 6 to 9 m/s that is 0.2 s,
-- the friend PC's frame (9 to 14 fps there) plus the trip, not a wrong place.
local LATE_S = 0.25
local shownAt = {} -- {t, bud = {id -> {x, z}}, drn, veh}
-- (a friend's line is up to a second old, from its own clock: a buddy that just landed, a vehicle that just went, one
-- that just jumped is not compared for CHANGE_S)
local CHANGE_S = 1.5
local setChangedAt, moverJumpAt = {}, {}
local nextSample = 0
hook.Add("Think", "cb.netcheck.shown", function()
  local now = khy.time()
  if now < nextSample then return end
  nextSample = now + 0.05
  local m = movers()
  local sample = { t = now, bud = parse(m.bud), drn = parse(m.drn), veh = parse(m.veh) }
  -- when the set here last changed (one came or went) and when each one last jumped (a teleport: the win's cheer)
  for _, key in ipairs({ "bud", "drn", "veh" }) do
    local last = shownAt[#shownAt] and shownAt[#shownAt][key]
    if last then
      for id, at in pairs(sample[key]) do
        local was = last[id]
        if not was then setChangedAt[key] = now
        elseif math.sqrt((at[1] - was[1]) ^ 2 + (at[2] - was[2]) ^ 2) > JUMP_M then moverJumpAt[key .. id] = now end
      end
      for id in pairs(last) do if not sample[key][id] then setChangedAt[key] = now end end
    end
  end
  shownAt[#shownAt + 1] = sample
  while #shownAt > 0 and now - shownAt[1].t > LATE_S do table.remove(shownAt, 1) end
end)
local function nearestGap(key, id, at, nowAt)
  local best = nowAt and math.sqrt((nowAt[1] - at[1]) ^ 2 + (nowAt[2] - at[2]) ^ 2) or nil
  for _, sample in ipairs(shownAt) do
    local m = sample[key][id]
    if m then
      local d = math.sqrt((m[1] - at[1]) ^ 2 + (m[2] - at[2]) ^ 2)
      if not best or d < best then best = d end
    end
  end
  return best
end
hook.Add("NetMessage", "cb.netcheck2", function(name, data)
  if name ~= "cb.netcheck2" or type(data) ~= "table" then return end
  local here = movers()
  local who = tonumber(data.by) or -1
  if tonumber(data.age) then friendLoadAt[who] = khy.time() - tonumber(data.age) end
  if settlingNow(who) then return end
  local sameMatch = tostring(data.mk) == here.mk
  verdict("match", sameMatch, sameMatch and string.format("friend %d's map, rules and colours are this PC's (%s)", who, here.mk)
    or string.format("friend %d's map, rules and colours differ from this PC's: %s", who,
      shared.cb.netKeyDiff and shared.cb.netKeyDiff(here.mk, tostring(data.mk), "here", "at friend " .. who) or here.mk))
  for _, e in ipairs({ { "buddies", "bud" }, { "drones", "drn" }, { "vehicles", "veh" } }) do
    local theirs, nThem = parse(data[e[2]])
    local mine, nMe = parse(here[e[2]])
    if nThem == 0 and nMe == 0 and expectAt[e[1]] and khy.time() >= expectAt[e[1]] then
      verdict(e[1], false, string.format("friend %d has none and here none, but the run made some", who))
    elseif (nThem > 0 or nMe > 0) and not (nThem ~= nMe and khy.time() - (setChangedAt[e[2]] or -100) < CHANGE_S) then
      local worst, missing = 0, {}
      for id, at in pairs(theirs) do
        local m = mine[id]
        local jumped = khy.time() - (moverJumpAt[e[2] .. id] or -100) < CHANGE_S
        if m and not jumped then worst = math.max(worst, nearestGap(e[2], id, at, m) or 0)
        elseif not m and khy.time() - (setChangedAt[e[2]] or -100) >= CHANGE_S then missing[#missing + 1] = id end
      end
      verdict(e[1], nThem == nMe and #missing == 0 and worst <= MOVER_M,
        string.format("friend %d has %d, here %d, missing here: %s, worst gap %.2f m (nearest in the last 0.25 s here)", who, nThem, nMe,
          #missing > 0 and table.concat(missing, ",") or "none", worst))
    end
  end
end)

-- ------------------------------------------------------------------ autoplay (KHY_OPTION_NETCHECK=auto)
-- Seconds after the first friend shows up; every step prints "netcheck action: ..." so the two films line up.
--   3  both walk toward their base's gate for 3 s (each PC moves only its own player)
--   8  the host drops a crate beside each player; 11 each picks the nearest up; 14 each throws it
--  17  each opens the shop and closes it again 2 s later; 20 each orders a grenade (the joiner's goes to the host)
--  24  each sets off a C4 on the other team's wall (the host breaks both: standing must match on both PCs)
--  28  the joiner walks beside the host and slaps; 31 the host slaps back
--  34  the host summons a buddy for each team (both PCs must show both, "buddies")
--  38  each launches its team's drone (the joiner's goes through the host, "drones"); 42 the joiner's follows it
--  44  the joiner tells its blue buddy to follow it (the order goes to the host: "ally: net<id> told ... to follow")
--  45  the host drops a motorbike for blue (in blue's parking bay or garage); 52 the joiner gets on; 54 it drives
--      3 s forward, steering a little ("vehicles": the host's copy follows the joiner's); 60 the joiner gets off
--  62  the joiner knocks itself down (the host's screen shows its body fall: "online: friend N is knocked out")
--  64  the host blows the blue house down, a round every 2 s until the match is over: both PCs show the match over
if MODE == "auto" then
  local startAt, done = nil, {}
  local walking = nil -- the 3 s walk toward the gate (below): {till, goal, path, corner}; false once done
  local function me() return shared.cb.people and shared.cb.people.p1 end
  local function friend() return cbnet.remotes()[1] end
  local function act(text) print("netcheck action: " .. text) end
  local function wallOf(team)
    local b = shared.cb.bases and shared.cb.bases[team]
    if not (b and b.wall and b.wall.parts and b.wall.parts[1]) then return nil end
    for _, part in ipairs(b.wall.parts) do
      if part.kind == "panel" then return b.centre + part.pos end
    end
    return b.centre + b.wall.parts[1].pos
  end
  local function once(key, at, t, fn)
    if t >= at and not done[key] then
      done[key] = true
      local ok, err = pcall(fn)
      if not ok then print("netcheck action: " .. key .. " failed: " .. tostring(err)) end
    end
  end
  hook.Add("Think", "cb.netcheck.auto", function()
    local role, on = cbnet.state()
    if not on or not friend() then return end
    if not startAt and (shared.cb.netcheckOvers or 0) > 0 and cbnet.shot then
      -- the next match on both PCs (the joiner built it after the host's Start): a picture 3 s in
      local which = string.format("%s-match-%d", role == "host" and "host" or "client", shared.cb.netcheckOvers + 1)
      timer.Simple(3, function() cbnet.shot(which) end)
    end
    startAt = startAt or khy.time()
    local t = khy.time() - startAt
    local p = me()
    if not p then return end
    local host = role == "host"
    -- 3 to 6 s: each walks toward its base's gate for 3 s (player.steer along nav.path's corners), never a teleport:
    -- the teleported 1 m steps landed in walls and furniture (spawn guard "bad spawn" on 4f3fe46e4 and 07d288a7a, exit 3)
    once("walk", 3, t, function()
      local b = shared.cb.bases and shared.cb.bases[p.team or "red"]
      local goal = b and b.gate and b.gate.pos
      if not (goal and player and player.steer) then act("walk: no gate or no player.steer"); return end
      walking = { till = khy.time() + 3, goal = goal, path = nav and nav.path and nav.path(p.pos(), goal) or nil, corner = 1 }
      act(string.format("walk toward the %s gate from %.1f,%.1f", tostring(p.team), p.pos().x, p.pos().z))
    end)
    if walking then
      local here = p.pos()
      if khy.time() >= walking.till then
        player.steer(nil)
        act(string.format("walk done at %.1f,%.1f", here.x, here.z))
        walking = false
      else
        local target = walking.goal
        local path = walking.path
        if path and path[walking.corner] then
          while path[walking.corner + 1] and (Vec(path[walking.corner].x, 0, path[walking.corner].z) - Vec(here.x, 0, here.z)):length() < 0.4 do
            walking.corner = walking.corner + 1
          end
          target = path[walking.corner]
        end
        local d = Vec(target.x - here.x, 0, target.z - here.z)
        -- (upTo: only the way to the next corner must be free; the spawn guard's 8 m look ahead met the house's walls on
        -- 6bd17ecb5, 35 "faces a wall ahead" lines on the host)
        if d:length() > 0.2 then player.steer(d * (1 / d:length()), { upTo = d:length() }) else player.steer(nil) end
      end
    end
    once("crates", 8, t, function()
      if not (host and shared.cb.spawnCrate) then return end
      shared.cb.spawnCrate(p.pos() + Vec(0, 0.5, 1.2))
      local f = friend()
      if f and f.pos then shared.cb.spawnCrate(Vec(f.pos.x, f.pos.y + 0.5, f.pos.z + 1.2)) end
      act("host drops a crate beside each player")
    end)
    once("pick", 11, t, function()
      local list = shared.cb.cratesNear and shared.cb.cratesNear(p.pos(), 3) or {}
      local ok = list[1] and shared.cb.pickUpAs("p1", list[1])
      act("pick up the nearest crate: " .. tostring(ok))
    end)
    once("throw", 14, t, function()
      local ok = shared.cb.throwCarried and shared.cb.throwCarried("p1")
      act("throw it: " .. tostring(ok))
    end)
    once("shop", 17, t, function()
      if shared.cb.openMenu then shared.cb.openMenu(p, true) end
      act("shop open")
    end)
    once("shopclose", 19, t, function()
      if shared.cb.openMenu then shared.cb.openMenu(p, false) end
      act("shop closed")
    end)
    once("order", 20, t, function()
      local ok
      if not host and shared.cb.sendOrder then shared.cb.sendOrder(p.team, "grenade"); ok = "sent to the host"
      elseif shared.cb.order then ok = shared.cb.order(p.team, "grenade") end
      act("order a grenade: " .. tostring(ok))
    end)
    once("c4", 24, t, function()
      local at = wallOf(p.team == "red" and "blue" or "red")
      if at and shared.cb.boom then
        shared.cb.boom(at, shared.cb.file("items").c4, "p1")
        act(string.format("C4 on the other wall at %.1f,%.1f,%.1f", at.x, at.y, at.z))
      end
    end)
    once("slapjoiner", 28, t, function()
      if host then return end
      local f = friend()
      if f and f.pos then
        local at = Vec(f.pos.x + 0.9, f.pos.y, f.pos.z)
        p.teleport(at, f.pos)
        if shared.cb.slapAs then shared.cb.slapAs("p1", 0.1) end
        act("joiner slaps the host")
      end
    end)
    once("slaphost", 31, t, function()
      if not host then return end
      if shared.cb.slapAs then shared.cb.slapAs("p1", 0.1) end
      act("host slaps back")
    end)
    once("buddies", 34, t, function()
      if not host then expectAt.buddies = khy.time() + 12; return end -- (the joiner: the host's must show here by then)
      if not shared.cb.summon then return end
      local red, blue = shared.cb.summon("red", "ally"), shared.cb.summon("blue", "ally")
      act(string.format("host summons a buddy for red (%s) and for blue (%s)", tostring(red), tostring(blue)))
      if red or blue then expectAt.buddies = khy.time() + 10 end -- (by parachute: about 3 s to land)
    end)
    once("drone", 38, t, function()
      local ok, why = false, "no drones"
      if shared.cb.launchDrone then ok, why = shared.cb.launchDrone(p.team, p.pos() + Vec(0, 2, 0), "p1") end
      act(string.format("launch the %s drone: %s %s", p.team, tostring(ok), tostring(why or "")))
      if ok then expectAt.drones = khy.time() + 5 end
    end)
    once("dronefollow", 42, t, function()
      if host then return end
      act("the joiner's drone told to follow: " .. tostring(shared.cb.droneOrder and shared.cb.droneOrder(p.team, "follow", "p1")))
    end)
    once("buddyorder", 44, t, function()
      if host or not shared.cb.buddiesOf then return end
      local b = shared.cb.buddiesOf(p.team)[1]
      if b then shared.cb.giveOrder("p1", b, "follow", p) end
      act("the joiner tells " .. tostring(b and b.id) .. " to follow")
    end)
    once("vehicle", 45, t, function()
      if not host then expectAt.vehicles = khy.time() + 10; return end
      if not shared.cb.dropVehicle then return end
      local b = shared.cb.bases and shared.cb.bases.blue
      if b then shared.cb.dropVehicle("blue", "motorbike", b.pad.centre); act("host drops a motorbike for blue"); expectAt.vehicles = khy.time() + 8 end
    end)
    local function blueBike()
      local VN = shared.cb.netVehicles
      for _, v in ipairs(VN and VN.landed() or {}) do if v.team == "blue" and v.key == "motorbike" and not v.dead then return v end end
    end
    once("geton", 52, t, function()
      if host then return end
      local v = blueBike()
      if v and shared.cb.rideVehicle then shared.cb.rideVehicle(v) end
      act("the joiner gets on the blue motorbike: " .. tostring(v ~= nil))
    end)
    once("drive", 54, t, function()
      if host then return end
      shared.cb.autoDrive = { throttle = 0.6, steer = 0.2, till = khy.time() + 3 }
      act("the joiner drives 3 s")
    end)
    once("getoff", 60, t, function()
      if host then return end
      local VN = shared.cb.netVehicles
      local v = VN and VN.driving()
      if v and player.ride then player.ride() end
      act("the joiner gets off: " .. tostring(v ~= nil))
    end)
    once("knockout", 62, t, function()
      if host or not shared.cb.knockOut then return end
      act("the joiner knocks itself down: " .. tostring(shared.cb.knockOut("p1", p.pos() + Vec(1, 0, 0), 8, "netcheck")))
    end)
    -- (BUILD dry run 008071e25 on the Ring map: one round left the blue house 43% standing, under the 90% win, so no match
    -- over came) a round every 2 s, harder each time, until the match is over (12 rounds at most)
    for round = 1, 12 do
      once("demolish" .. round, 62 + round * 2, t, function()
        if not host or shared.cb.over then return end
        local b = shared.cb.bases and shared.cb.bases.blue
        if not (b and b.parts) then return end
        local r, f = 2.2 + round * 0.3, 4e6 * (1 + round * 0.5)
        for _, part in ipairs(b.parts) do
          if part.kind ~= "footing" then breakable.blast(b.centre + part.pos, r, f, 8) end
        end
        local d = shared.cb.demolished and shared.cb.demolished.blue or 0
        act(string.format("host blows the blue house down (round %d, blue %.0f%% demolished before it)", round, d * 100))
      end)
    end
  end)
  -- The run ends itself (the ab8748a00 client ran at 9 fps and never reached KHY_QUIT_AT_FRAME before the host left): 2 s
  -- after the match is over, or 150 s of game time after the friend showed up, a last summary and the game closes.
  -- The match-over mark is kept in shared: on 4f3fe46e4 the host built its next match 5 s after the win, this script
  -- loaded again with its own clock and the run went on to the 150 s end; a load after the mark ends the run at once.
  -- KHY_OPTION_NETCHECK_MATCHES=2: both PCs stay up through the next match (the host goes back to the lobby and starts
  -- it, setup.lua; the joiner waits on its win screen and builds it, online.lua) and the run ends after that one.
  local MATCHES = math.max(1, math.floor(tonumber(khy.option("netcheck_matches") or "") or 1))
  local END_S, OVER_S, ended = 150, 2, false -- (150 s a match: each match's load starts its own clock)
  local function lastOver() return (shared.cb.netcheckOvers or 0) >= MATCHES end
  local overAt = (shared.cb.netcheckOver and lastOver()) and -1000 or nil
  hook.Add("MatchOver", "cb.netcheck.auto", function(winner)
    if shared.cb.netcheckOver ~= cb.match() then
      shared.cb.netcheckOver = cb.match()
      shared.cb.netcheckOvers = (shared.cb.netcheckOvers or 0) + 1
    end
    print(string.format("netcheck action: match over, %s wins (match %d of %d)", tostring(winner), shared.cb.netcheckOvers, MATCHES))
    if lastOver() then overAt = overAt or khy.time() end
    -- in-game pictures (cbnet.shot, KHY_NETCHECK_SHOTS): the win screen at once, and on a joiner before the last
    -- match its waiting screen 7 s later (past the win screen's 5 s back step)
    local n = shared.cb.netcheckOvers
    local role = cbnet.state()
    local who = role == "host" and "host" or "client"
    timer.Simple(1.5, function() if cbnet.shot then cbnet.shot(string.format("%s-win-%d", who, n)) end end)
    if role ~= "host" and not lastOver() then
      timer.Simple(7, function() if cbnet.shot then cbnet.shot(string.format("client-waiting-%d", n)) end end)
    end
  end)
  hook.Add("Think", "cb.netcheck.end", function()
    if ended then return end
    local now = khy.time()
    local why = (overAt and now - overAt >= OVER_S) and "the match is over"
      or (startAt and now - startAt >= END_S and END_S .. " s after the friend showed up") or nil
    if not why then return end
    ended = true
    summary()
    print("netcheck: the run ends (" .. why .. ")")
    if khy.quit then khy.quit() end
  end)
end
print("netcheck: on (KHY_OPTION_NETCHECK=1): one line per element a second, a summary every 10 s")
-- (BUILD dry run 008071e25: with KHY_OPTION_SCENE=match the title menu stayed over the match) unattended runs go with
-- KHY_MAIN_MENU=0: no title menu, so the first load is the match scene and this script runs
if ui and ui.menuOpen and ui.menuOpen() then print("netcheck: WARNING the title menu is up over the match: run with KHY_MAIN_MENU=0") end
