-- luacheck: read globals cbnet cb cblobby (src/Online.cpp; nil in a build without it. cb: src/ChaosData.cpp; cblobby: src/Versus.cpp)
-- online.lua: Chaos Buddies with a friend on another PC (src/Online.h, docs/NETWORKING.md).
--
-- Host: Play > Host online on the title menu, or KHY_NET=host. Join: "Join <name>" on the title
-- menu, or KHY_NET=join:<the host's PC>. The host plays red, whoever joins plays blue; the rival
-- steps aside (hook "CbOnlineJoined").
--
-- What goes over the network (learned from the dungeon demo's online, scripts/dungeon.lua):
--   bodies     src/Online.cpp: every player's feet, facing and what they hold (the item's number
--              in the menu order); the others' bodies walk there on your screen.
--   walls      the host's: both bases' walls and houses break along the host's cuts everywhere
--              (cbnet.replicate). A joiner's blasts go to the host to do ("cb.brk",
--              shared.cb.wallBlast in items.lua); its sledgehammer counts hits itself and cracks
--              with blasts, which go to the host the same way.
--   hits       a slap, a swing, a shot or a blast (hooks CbSlap, CbMelee, CbShot, CbBlast,
--              CbWallBurst) goes to every other PC ("cb.hook"), which runs the same hook there with
--              who = "net<player id>": each PC moves and hurts only its own people. The host passes
--              a joiner's on to the other joiners.
--   booms      what an explosion looks and sounds like ("cb.fx", items.lua shared.cb.boomFx).
--   swings     the arms of a friend's body ("cb.arms": person.strike's clips).
--   the end    the host's meter goes to the joiners twice a second ("cb.meter": a joiner's walls follow the host's
--              big pieces only, so its own measure reads less) and the host says when the match is over ("cb.over").
--   colours    a joiner's own body turns blue, friends' bodies get their team's colour (src/Online.cpp).
--   bodies     each PC's picked body (male, female, Human) once a second ("cb.body"; cbnet.setBody).
--   crates     the host's (crates.lua crateNet): its list ten times a second ("cb.crates"); a joiner
--              shows it, picks up and lets go at once on its own screen and tells the host ("cb.ctake",
--              "cb.cdrop", where it holds it "cb.cat"); the host gives a crate to the first who asks.
--              The pads (the money) are the host's stacks, so both PCs count the same crates.
--   orders     a joiner's order at the computer goes to the host ("cb.order"), which turns the crates
--              yellow; breaking them (hits, above) happens on the host.
--   items      an item put down or taken on any PC (a delivered order, a dropped one) is put down or
--              taken on every PC ("cb.pick", "cb.take"; items.lua).
--   doors      opening or shutting a base's door ("cb.door").
--   vehicles   the host's drop on every PC, each copy following its driver's PC; friends sit in them ("cb.vdrop",
--              "cb.vst", "cb.vride", "cb.vwreck"; vehicles.lua shared.cb.netVehicles).
--   buddies    the host's, ten times a second ("cb.allies"); a joiner shows them as puppets (ally.lua) and its orders
--              for them go to the host ("cb.aorder"), whose buddies follow the friend's body (shared.cb.netPerson).
--   drones     the host's, ten times a second ("cb.drones"); a joiner draws them and asks the host to launch or
--              order its team's ("cb.dask"; drone.lua shared.cb.netDrones).
--   the match  the host's map, seed, teams, rules and colours ("cb.setup"); a joiner whose match differs loads the host's.
--   knock-outs a knocked-out or staggered player's push, put on their body's ragdoll on every other PC ("cb.ko").
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (lobby_online.lua is on there)

if not cbnet or not net then return end

local NETWHO = "^net%d" -- who did it, when it came from another PC
local bases = shared.cb.bases

local function role()
  local r, on = cbnet.state()
  return r, on
end
local function isHost() return (role()) == "host" end
local function isClient() return (role()) == "client" end
local function online() return select(2, role()) end

-- The shared breakables, the same order on every PC (red wall, red house, blue wall, blue house).
local shared_ = {}
for _, team in ipairs({ "red", "blue" }) do
  local b = bases and bases[team]
  if b then
    if b.wall and b.wall.structure then shared_[#shared_ + 1] = b.wall.structure end
    if b.structure then shared_[#shared_ + 1] = b.structure end
  end
end
print(string.format("online: %d base structures break along the host's cuts", cbnet.replicate(shared_)))

-- ------------------------------------------------------------------ walls
-- A joiner's walls follow the host's: its blasts are the host's to do.
local replaying = false -- running a friend's hook here: nothing goes back out
local function asJoiner(on)
  if on then
    -- items.lua blasts through this (and counts the hammer's hits itself, with blasts)
    shared.cb.wallBlast = function(...)
      if not replaying then net.send("cb.brk", { n = select("#", ...), ... }) end
      return 0
    end
  else
    shared.cb.wallBlast = nil
  end
end

-- ------------------------------------------------------------------ hits
-- Which argument says who did it, per hook.
local WHO = { CbSlap = 6, CbMelee = 6, CbShot = 4, CbBlast = 5, CbWallBurst = 2 }
local function myId(slot) return cbnet.playerId(slot or 0) end
local function forward(name)
  return function(...)
    if replaying or not online() then return end
    local args = { n = select("#", ...), ... }
    local who = args[WHO[name]]
    if type(who) == "string" and who:match(NETWHO) then return end
    -- A slap names whom the hand touched, and only they are hurt. The hand can touch only people of this PC, so a slap at a
    -- friend says "nobody": without that word their PC looks for itself whom it reaches.
    local how = name == "CbSlap" and args[7]
    if type(how) == "table" and how.hits and not next(how.hits) then
      local plain = {}
      for k, v in pairs(how) do if k ~= "hits" then plain[k] = v end end
      args[7] = plain
    end
    -- the rival is the host's own; a joiner has none
    local slot = who == "p2" and 1 or 0
    net.send("cb.hook", { h = name, a = args, by = myId(slot), who = who })
  end
end
for name in pairs(WHO) do hook.Add(name, "cb.online.send", forward(name)) end

shared.cb.sendBoom = function(pos, it)
  if replaying or not online() then return end
  net.send("cb.fx", { pos = pos, fx = it.fx or "", imp = it.blast_impulse or 0, by = myId(0) })
end

-- A friend's body swings (person.strike): the same clips on its arms here.
for _, id in ipairs({ "p1", "p2" }) do
  local person = shared.cb.people[id]
  local strike = person.strike
  person.strike = function(clips, opts)
    -- (G584 r3, BUILD 0bcb45b9a: this wrap dropped strike's answer, so celebrate.lua read every cheer as "no clip played"
    -- and also played the chest-up copy over the whole-body one) the answer is passed back
    local played = strike(clips, opts)
    if online() and clips then
      net.send("cb.arms", { by = myId(person.n - 1), clips = type(clips) == "table" and clips or { clips },
        rate = opts and opts.rate or 1, mirror = opts and opts.mirror or false })
    end
    return played
  end
end

local function mine(by)
  return by == myId(0) or (by ~= 0 and by == myId(1))
end

-- ------------------------------------------------------------------ crates, items, doors
local crateNet = shared.cb.crateNet
local SLOT = { p1 = 0, p2 = 1 }
-- who holds a crate, as the other PCs say it: this PC's players by their network id
local function netName(who)
  local slot = SLOT[who]
  if slot then return "net" .. tostring(myId(slot)) end
  return tostring(who)
end
-- a crate a friend's list gives "net<id>": this PC's player when that id is ours
local function localName(name)
  if name == "net" .. tostring(myId(0)) then return "p1" end
  if myId(1) ~= 0 and name == "net" .. tostring(myId(1)) then return "p2" end
  return nil
end
-- running a friend's item or door here: not sent back (its own flag: a friend's hit that runs here may
-- itself put an item down, a delivered order, and that one is ours to tell)
local mirroring = false
local carrying = {} -- a joiner's crates in its own players' arms (person id -> crate)
hook.Add("CbCrateTake", "cb.online", function(c, pid)
  if not isClient() or not crateNet then return end
  crateNet.pending(c)
  carrying[pid] = c
  net.send("cb.ctake", { id = c.id, by = myId(SLOT[pid] or 0) })
end)
hook.Add("CbCrateLetGo", "cb.online", function(c, pid, velocity)
  if not isClient() or not crateNet then return end
  crateNet.pending(c)
  carrying[pid] = nil
  net.send("cb.cdrop", { id = c.id, pos = c.pos, yaw = c.yaw or 0, vel = velocity or Vec(0, 0, 0), by = myId(SLOT[pid] or 0) })
end)
shared.cb.sendOrder = function(team, key)
  net.send("cb.order", { team = team, key = key, by = myId(0) })
end
hook.Add("CbPickupPlaced", "cb.online", function(id, team, key, at, left)
  if mirroring or shared.cb.netItemsMirroring or not online() then return end
  net.send("cb.pick", { id = id, team = team, key = key, at = at, left = left == true, by = myId(0) })
end)
hook.Add("CbPickupTaken", "cb.online", function(id)
  if mirroring or shared.cb.netItemsMirroring or not online() or not id then return end
  net.send("cb.take", { id = id, by = myId(0) })
end)
hook.Add("CbDoor", "cb.online", function(team, open, away)
  if mirroring or not online() then return end
  net.send("cb.door", { team = team, open = open == true, away = away, by = myId(0) })
end)
-- Bodies (Kees 13 Dec, the friends demo: online every friend was the male mannequin): each PC says once a second which
-- body its players picked (shared.cb.bodyKey: male, female, human_male, human_female); each PC draws its friends so.
local bodyShown = {} -- friend id -> the body drawn for them
timer.Create("cb.online.body", 1, 0, function()
  if not online() or not shared.cb.bodyKey then return end
  net.send("cb.body", { key = shared.cb.bodyKey(1), by = myId(0) })
  if shared.cb.count and shared.cb.count() > 1 and myId(1) and myId(1) > 0 then
    net.send("cb.body", { key = shared.cb.bodyKey(2), by = myId(1) })
  end
  local here = {}
  for _, r in ipairs(cbnet.remotes()) do here[r.id] = true end
  for id in pairs(bodyShown) do if not here[id] then bodyShown[id] = nil end end -- a friend who left: drawn anew if back
end)
local function showBody(id, key)
  if not cbnet.setBody or bodyShown[id] == key then return end
  local body = key:gsub("^human_", "")
  if body ~= "female" then body = "male" end
  local ok, why
  if key:find("^human_") and shared.cb.humanModel then
    local m = shared.cb.humanModel(body)
    if m then ok, why = cbnet.setBody(id, m) end
  end
  if not ok then ok, why = cbnet.setBody(id, body) end
  if ok then bodyShown[id] = key end
  print(string.format("online: friend %d is %s%s", id, key, ok and "" or (" (not drawn: " .. tostring(why) .. ")")))
end
-- Vehicles (Kees 13 Dec card: synced before the demo). The host's drop comes down on every PC ("cb.vdrop") and lands
-- as each PC's own copy, known by the host's number (nid). Twenty times a second the PC whose player drives a vehicle
-- sends where it is ("cb.vst"); nobody driving, the host sends it. The others put their copy there (vehicle.follow) and
-- seat the driver's body in it ("cb.vride", cbnet.ride). The host wrecks it everywhere ("cb.vwreck").
local function vehicles() return shared.cb.netVehicles end -- (vehicles.lua loads after this script)
hook.Add("CbVehicleDrop", "cb.online", function(nid, team, key, pos, yaw, ground)
  if not isHost() or not online() then return end
  net.send("cb.vdrop", { n = nid, team = team, key = key, pos = pos, yaw = yaw, ground = ground, by = myId(0) })
end)
hook.Add("CbVehicleWrecked", "cb.online", function(_, _, _, nid)
  if isHost() and online() and nid then net.send("cb.vwreck", { n = nid, by = myId(0) }) end
end)
local drivingSent = false -- the nid this PC's player 1 drives, as last told
timer.Create("cb.online.vehicles", 0.05, 0, function()
  local VN = vehicles()
  if not online() or not VN then return end
  local now = khy.time()
  local drivenHere = VN.driving()
  for _, v in ipairs(VN.landed()) do
    local someoneElse = v.netDriverAt and now - v.netDriverAt < 0.5
    if v.nid and (v == drivenHere or (isHost() and not someoneElse)) then
      local ok, st = pcall(vehicle.state, v.id)
      if ok and st and st.pos and not st.parked then
        net.send("cb.vst", { n = v.nid, p = st.pos, f = st.forward, u = st.up, s = st.speed or 0, d = v == drivenHere, by = myId(0) })
      end
    end
  end
  local nid = drivenHere and drivenHere.nid or false
  if nid ~= drivingSent then
    drivingSent = nid
    net.send("cb.vride", { n = nid or nil, by = myId(0) })
  end
end)
-- Buddies (Kees 13 Dec card): the host's list twenty times a second (2-PC run 07d288a7a: ten left 1.5 m gaps at a
-- run), in parts like the crates' ("cb.allies"); a joiner
-- shows them as puppets (ally.lua shared.cb.netAllies)
local PART_CHARS_A = 360 -- (a message holds about 500 bytes)
local allySeq, allyIn = 0, nil
timer.Create("cb.online.allies", 0.05, 0, function()
  local NA = shared.cb.netAllies
  if not (online() and isHost() and NA) then return end
  allySeq = allySeq % 1000 + 1
  local parts, cur, size = {}, {}, 0
  for _, line in ipairs(NA.list()) do
    if size + #line + 1 > PART_CHARS_A and #cur > 0 then parts[#parts + 1] = table.concat(cur, ";"); cur, size = {}, 0 end
    cur[#cur + 1] = line
    size = size + #line + 1
  end
  parts[#parts + 1] = table.concat(cur, ";")
  for i, text in ipairs(parts) do net.send("cb.allies", { s = allySeq, i = i, n = #parts, l = text, by = myId(0) }) end
end)
-- The match itself (map, seed, teams, rules) and the teams' colours: the host's, once a second ("cb.setup"). A joiner
-- whose match differs takes the host's and loads it again at once (setup.lua hostSetup; cblobby.setNetTeams for the
-- colours), so both PCs play the same field in the same paint. The key is kept across that load: it loads once.
-- (lobby_online.lua: the same rows and colours go along when the host presses Start in the lobby)
local plainSetup, paintsNow, paintList = shared.cb.netMatch.setup, shared.cb.netMatch.paints, shared.cb.netMatch.paintList
local function setupKey(setup, paints)
  local keys = {}
  for k in pairs(setup) do if k ~= "players" and k ~= "colours" then keys[#keys + 1] = k end end
  table.sort(keys)
  local out = {}
  for _, k in ipairs(keys) do out[#out + 1] = k .. "=" .. tostring(setup[k]) end
  return table.concat(out, ",") .. "|" .. table.concat(paints or {}, ".")
end
shared.cb.netMatchKey = function() return setupKey(plainSetup(), paintsNow()) end -- (zz_netcheck.lua: the same on both PCs)
-- The colours go as one text ("2.8.4.9..."): as a table of 16 numbers the message was about 570 bytes, over the 503 a
-- message may hold, so net.send failed every second and a joiner never had the host's match (the 2-PC run on ab8748a00:
-- no "the host plays" line in the client log, match 0/109).
local setupSendFailed = false
timer.Create("cb.online.setup", 1, 0, function()
  if not (online() and isHost()) then return end
  local ok, why = pcall(net.send, "cb.setup", { s = plainSetup(), p = table.concat(paintsNow() or {}, "."), m = cb.match(), by = myId(0) })
  if not ok and not setupSendFailed then
    setupSendFailed = true
    print("online: WARNING the match setup could not be sent to the friends: " .. tostring(why))
  end
end)
-- which parts of two keys differ ("win_pct 90 here, 75 at the host; colours ..."), for the logs
local function keyDiff(mine, theirs, hereWord, thereWord)
  hereWord, thereWord = hereWord or "here", thereWord or "at the host"
  local function split(k)
    local rows, paints = tostring(k or ""):match("^(.-)|(.*)$")
    local out = {}
    for part in tostring(rows or ""):gmatch("[^,]+") do
      local name, v = part:match("^(.-)=(.*)$")
      if name then out[name] = v end
    end
    return out, paints or ""
  end
  local a, pa = split(mine)
  local b, pb = split(theirs)
  local diff = {}
  for name, v in pairs(b) do if a[name] ~= v then diff[#diff + 1] = name .. " " .. tostring(a[name]) .. " " .. hereWord .. ", " .. v .. " " .. thereWord end end
  for name, v in pairs(a) do if b[name] == nil then diff[#diff + 1] = name .. " " .. v .. " " .. hereWord .. " only" end end
  table.sort(diff)
  if pa ~= pb then diff[#diff + 1] = "colours " .. pa .. " " .. hereWord .. ", " .. pb .. " " .. thereWord end
  return #diff > 0 and table.concat(diff, "; ") or "none"
end
shared.cb.netKeyDiff = keyDiff
-- The host's key arrives every second. A joiner whose match still differs from it (a load that took its own lobby rows,
-- a lost message) takes the host's again, a few tries at most, 4 s apart, so a load that cannot match never loops.
local MATCH_TRIES, MATCH_GAP = 3, 4
local function hostMatch(setup, paints)
  if type(setup) ~= "table" or type(setup.map) ~= "string" then return end
  paints = paintList(paints)
  local key = setupKey(setup, paints)
  local mine = setupKey(plainSetup(), paintsNow())
  local same = shared.cb.netSetupKey == key
  if same and mine == key then return end
  shared.cb.netSetup, shared.cb.netSetupKey = setup, key
  if paints and cblobby and cblobby.setNetTeams then cblobby.setNetTeams(paints) end
  mine = setupKey(plainSetup(), paintsNow()) -- (the colours count from now)
  if mine == key then
    if not same then print("online: this PC's match is the host's already") end
    return
  end
  local tries = shared.cb.netMatchTries or { key = nil, n = 0, at = -100 }
  if tries.key ~= key then tries = { key = key, n = 0, at = -100 } end
  shared.cb.netMatchTries = tries
  if khy.time() < tries.at then tries.at = khy.time() end -- (a clock that started again with the load)
  if khy.time() - tries.at < MATCH_GAP then return end
  if tries.n >= MATCH_TRIES then
    if tries.n == MATCH_TRIES then
      tries.n = tries.n + 1
      print("online: WARNING this PC's match still differs from the host's after " .. MATCH_TRIES .. " loads: " .. keyDiff(mine, key))
    end
    return
  end
  tries.n, tries.at = tries.n + 1, khy.time()
  shared.cb.setup = setup
  print(string.format("online: the host plays %s (%s teams); this PC loads the host's match and colours (%s)", setup.map,
    tostring(setup.bases), keyDiff(mine, key)))
  cb.restart()
end
-- the host's drones, twenty times a second (two short lines at most: one message)
timer.Create("cb.online.drones", 0.05, 0, function()
  local ND = shared.cb.netDrones
  if not (online() and isHost() and ND) then return end
  net.send("cb.drones", { l = table.concat(ND.list(), ";"), by = myId(0) })
end)
-- a joiner's launch or order for its team's drone: the host's to do
shared.cb.netDroneAsk = function(kind, team, at, who, order)
  if not online() then return end
  net.send("cb.dask", { k = kind, team = team, at = at, who = who, o = order, by = myId(0) })
end
-- a friend on another PC, for a drone told to follow them: where their body stands here, and which way it faces
shared.cb.netLead = function(who)
  local id = type(who) == "string" and tonumber(who:match("^net(%d+)$"))
  if not id then return nil end
  for _, r in ipairs(cbnet.remotes()) do
    if r.id == id then return r.pos, r.facing end
  end
  return nil
end
-- a friend on another PC as a person the host's buddies can follow and bring things to (ally.lua leaderOf): where their
-- body stands here, which way it faces, their eyes; online a joiner plays blue
local netPeople = {}
local function remoteOf(id)
  for _, r in ipairs(cbnet.remotes()) do if r.id == id then return r end end
  return nil
end
shared.cb.netPerson = function(who)
  local id = type(who) == "string" and tonumber(who:match("^net(%d+)$"))
  if not id or not remoteOf(id) then return nil end
  local p = netPeople[who]
  if not p then
    local last, lastFacing = Vec(0, 0, 0), Vec(0, 0, 1)
    local function now()
      local r = remoteOf(id)
      if r and r.pos then last, lastFacing = r.pos, r.facing or lastFacing end
      return r ~= nil
    end
    p = { id = who, team = id == 0 and "red" or "blue", net = true, -- (0: the host)
      pos = function() now(); return last end,
      facing = function() now(); return lastFacing end,
      playing = function() return now() end,
      eye = function() now(); return last + Vec(0, 1.6, 0), lastFacing end }
    netPeople[who] = p
  end
  return p
end
-- A Vec inside a table arrives as a plain table: a Vec again.
local function vec(v)
  if type(v) ~= "table" then return v end
  local x, y, z = tonumber(v.x or v[1]), tonumber(v.y or v[2]), tonumber(v.z or v[3])
  if x and y and z then return Vec(x, y, z) end
  return v
end
-- Everyone of the other PCs whose body stands here: shared.cb.each knows only this PC's own people, so whatever looks for
-- someone near (a hammer's blow, a buddy's next foe) asks here too (G1356).
shared.cb.eachFriend = function(fn)
  if not online() then return end
  for _, r in ipairs(cbnet.remotes()) do
    local p = r.pos and shared.cb.netPerson("net" .. tostring(r.id))
    if p then fn(p) end
  end
end
-- Knocked out or staggered (knockout.lua): the same push goes to the other PCs ("cb.ko"), which put it on this player's
-- body there in its own powered ragdoll, so everyone sees the fall and the getting up [theory: the pose is simulated on
-- each PC from the same push, so it is close, not exact; the body's feet still follow this PC's]
shared.cb.netKO = function(who, at, push, opts)
  if replaying or not online() then return end
  local slot = who == "p2" and 1 or (who == "p1" and 0 or nil)
  if not slot then return end
  net.send("cb.ko", { at = at, push = push, fall = opts and opts.fall or nil, brace = opts and opts.brace or nil,
    from = opts and opts.from or nil, by = myId(slot) })
end
-- remote body instance -> when it was knocked down here (its ragdoll comes off once it stands). Kept in shared: a
-- match's load (the next match 5 s after a knock-down at the end) forgot it, and that ragdoll stayed on the body.
shared.cb.netKoBodies = shared.cb.netKoBodies or {}
local koBodies = shared.cb.netKoBodies
for body in pairs(koBodies) do koBodies[body] = -100 end -- (khy.time may start again with the load: off at the next look)
local function friendKO(by, data)
  local at, push = vec(data.at), vec(data.push)
  if not (ragdoll and type(at) == "table" and tonumber(at.x) and type(push) == "table" and tonumber(push.x)) then return end
  for _, r in ipairs(cbnet.remotes()) do
    if r.id == by and r.body and r.pos then
      if not pcall(ragdoll.info, r.body) then
        local ok = ragdoll.add(r.body, { mass = 75, tuning = "knockout" })
        if not ok then print("online: no ragdoll for friend " .. tostring(by)); return end
      end
      koBodies[r.body] = khy.time()
      local from = vec(data.from)
      local ok, why = pcall(ragdoll.hit, r.body, r.pos + at, push,
        { fall = data.fall == true or nil, brace = tonumber(data.brace), from = (type(from) == "table" and tonumber(from.x)) and from or nil })
      print(string.format("online: friend %d %s%s", by, data.fall and "is knocked out" or "staggers", ok and "" or (" (" .. tostring(why) .. ")")))
      return
    end
  end
end
-- The friend's body is up again (its ragdoll no longer physical), or 8 s went by: the ragdoll comes off, so the body is
-- the animated one again (BUILD dry run 008071e25: a ragdoll left on a friend's body, which the network moves and
-- turns every frame, showed it in a T-pose from about 40 s on) [theory: the dry run's T-pose came from that]
hook.Add("Think", "cb.online.ko", function()
  for body, at in pairs(koBodies) do
    local ok, info = pcall(ragdoll.info, body)
    local t = khy.time() - at
    if not ok or type(info) ~= "table" then
      koBodies[body] = nil
    elseif (not info.physical and t > 0.5) or t > 8 then
      pcall(ragdoll.remove, body)
      koBodies[body] = nil
      print(string.format("online: a friend's body is up again after %.1f s (its ragdoll off)", t))
    end
  end
end)
-- a joiner's order for one of the host's buddies (ally.lua giveOrderNet): the host gives it
shared.cb.netAllyOrder = function(pid, id, order, extra)
  if not online() then return end
  local slot = pid == "p2" and 1 or 0
  net.send("cb.aorder", { id = id, o = order, at = extra.at, pk = extra.pk, pp = extra.pp, key = extra.key, by = myId(slot) })
end
-- the host's crates, ten times a second; a joiner's arms, where its screen shows the crate
local PART_CHARS = 360
local crateSeq = 0
local incoming = nil -- a joiner: the parts of the host's list so far
timer.Create("cb.online.crates", 0.1, 0, function()
  if not online() or not crateNet then return end
  if isHost() then
    local here = {}
    for _, r in ipairs(cbnet.remotes()) do here["net" .. tostring(r.id)] = true end
    crateNet.orphans(here)
    -- in parts (a message holds about 500 bytes): the crates' lines joined with ";", up to PART_CHARS
    -- a part; a joiner shows the list once it has every part
    local list, builds = crateNet.list(netName)
    crateSeq = crateSeq % 1000 + 1
    local parts, cur = {}, {}
    local size = 0
    for _, line in ipairs(list) do
      if size + #line + 1 > PART_CHARS and #cur > 0 then parts[#parts + 1] = table.concat(cur, ";"); cur, size = {}, 0 end
      cur[#cur + 1] = line
      size = size + #line + 1
    end
    parts[#parts + 1] = table.concat(cur, ";")
    for i, text in ipairs(parts) do
      net.send("cb.crates", { s = crateSeq, i = i, n = #parts, b = i == 1 and builds or nil, by = myId(0), l = text })
    end
  else
    for pid, c in pairs(carrying) do
      if c.state ~= "carried" or c.carrier ~= pid then
        carrying[pid] = nil
      elseif c.shown then
        net.send("cb.cat", { id = c.id, pos = c.shown, yaw = c.shownYaw or 0, by = myId(SLOT[pid] or 0) })
      end
    end
  end
end)
-- (vec: a Vec inside a table arrives as a plain table, above)
local function unpackN(t)
  local out = {}
  for i = 1, t.n or #t do out[i] = vec(t[i]) end
  return table.unpack(out, 1, t.n or #t)
end

hook.Add("NetMessage", "cb.online", function(name, data, from)
  if type(data) ~= "table" or name:sub(1, 3) ~= "cb." then return end
  local by = tonumber(data.by) or from
  if name == "cb.brk" then
    -- a joiner's blast on the walls: the host does it, and everyone's pieces follow
    if isHost() then breakable.blast(unpackN(data)) end
    return
  end
  -- a joiner's crates and orders: the host's to decide
  if name == "cb.ctake" or name == "cb.cdrop" or name == "cb.cat" or name == "cb.order" then
    if not isHost() or not crateNet then return end
    local who = "net" .. tostring(by)
    local id = tonumber(data.id)
    if name == "cb.ctake" then
      crateNet.take(id, who)
    elseif name == "cb.cdrop" then
      crateNet.letGo(id, who, vec(data.pos) or Vec(0, 0, 0), tonumber(data.yaw) or 0, vec(data.vel))
    elseif name == "cb.cat" then
      crateNet.carried(id, who, vec(data.pos) or Vec(0, 0, 0), tonumber(data.yaw) or 0)
    elseif shared.cb.order and type(data.team) == "string" and bases and bases[data.team] and type(data.key) == "string" then
      shared.cb.order(data.team, data.key)
    end
    return
  end
  if name == "cb.dask" then
    if isHost() and shared.cb.netDrones and type(data.k) == "string" and type(data.team) == "string" then
      local who = "net" .. tostring(by) -- (a joiner's player on this PC)
      local at = vec(data.at)
      if type(at) ~= "table" or not tonumber(at.x) then at = nil end
      shared.cb.netDrones.ask(data.k, data.team, at, who, data.o)
    end
    return
  end
  if name == "cb.setup" then
    if isClient() then
      -- The host's match number (cb.match): one more each time the host builds a new match (after a win, Back to the
      -- lobby and Start, a Sandbox stand-up). A joiner builds a new one too, else it kept the demolished bases (the 2-PC
      -- run on 4f3fe46e4: standing 438/596 after the host's second match). Kept across this PC's own loads.
      local m = tonumber(data.m)
      local known = shared.cb.netHostMatchNo
      shared.cb.netHostMatchNo = m
      if m and known and m ~= known then
        print(string.format("online: the host started a new match (%d); this PC builds it too", m))
        shared.cb.toMatch, shared.cb.reopenLobby = true, nil -- (the match scene, also from the win screen)
        cb.restart()
        return
      end
      hostMatch(data.s, data.p)
    end
    return
  end
  if name == "cb.aorder" then
    if isHost() and shared.cb.netAllies and shared.cb.netAllies.order and type(data.id) == "string" then
      local function v(x)
        local out = vec(x)
        return (type(out) == "table" and tonumber(out.x)) and out or nil
      end
      shared.cb.netAllies.order("net" .. tostring(by), data.id, data.o, v(data.at), data.pk, v(data.pp), data.key)
    end
    return
  end
  if name == "cb.drones" then
    if isClient() and shared.cb.netDrones and type(data.l) == "string" then
      local lines = {}
      for line in data.l:gmatch("[^;]+") do lines[#lines + 1] = line end
      shared.cb.netDrones.follow(lines)
    end
    return
  end
  if name == "cb.crates" then
    if not isClient() or not crateNet or type(data.l) ~= "string" then return end
    local seq, i, n = tonumber(data.s), tonumber(data.i) or 1, tonumber(data.n) or 1
    if not incoming or incoming.s ~= seq then incoming = { s = seq, got = 0, parts = {} } end
    if i == 1 then incoming.b = data.b end
    if not incoming.parts[i] then incoming.parts[i] = data.l; incoming.got = incoming.got + 1 end
    if incoming.got >= n then
      local all = {}
      for k = 1, n do for line in (incoming.parts[k] or ""):gmatch("[^;]+") do all[#all + 1] = line end end
      crateNet.follow(all, incoming.b, localName)
      incoming = nil
    end
    return
  end
  if mine(by) then return end -- ours, back from the host
  -- the host passes a joiner's on to the other joiners
  if isHost() and by ~= myId(0) then net.send(name, data) end
  if name == "cb.hook" and WHO[data.h] and type(data.a) == "table" then
    local args = data.a
    args[WHO[data.h]] = "net" .. tostring(by) .. tostring(data.who or "")
    -- who a slap touched, by their names here: the sender's p1 is not ours
    local how = data.h == "CbSlap" and args[7]
    if type(how) == "table" and type(how.hits) == "table" then
      local hits = {}
      for id in pairs(how.hits) do hits[id:match("^p%d$") and "net" .. tostring(by) or localName(id) or id] = true end
      how.hits = hits
    end
    if data.h == "CbBlast" and args[6] == data.who then args[6] = args[5] end -- a hammer blow spares who swings it, not our own p1
    replaying = true
    local ok, err = pcall(hook.Run, data.h, unpackN(args))
    replaying = false
    if not ok then print("online: a friend's " .. data.h .. " failed here: " .. tostring(err)) end
  elseif name == "cb.fx" and data.pos then
    replaying = true
    shared.cb.boomFx(vec(data.pos), { fx = data.fx ~= "" and data.fx or nil, blast_impulse = tonumber(data.imp) or 0 })
    replaying = false
  elseif name == "cb.meter" and isClient() then
    shared.cb.hostMeter = { red = tonumber(data.red) or 0, blue = tonumber(data.blue) or 0 }
  elseif name == "cb.over" and isClient() and shared.cb.finish then
    shared.cb.hostMeter = { red = tonumber(data.red) or 0, blue = tonumber(data.blue) or 0 }
    for team, d in pairs(shared.cb.hostMeter) do shared.cb.demolished[team] = d end
    shared.cb.finish(data.loser == "blue" and "blue" or "red")
  elseif name == "cb.pick" and shared.cb.netPickup and type(data.key) == "string" then
    mirroring = true
    shared.cb.netPickup(tostring(data.id), tostring(data.team), data.key, vec(data.at), data.left == true)
    mirroring = false
  elseif name == "cb.take" and shared.cb.netTake then
    mirroring = true
    shared.cb.netTake(tostring(data.id))
    mirroring = false
  elseif name == "cb.door" and shared.cb.door and type(data.team) == "string" then
    mirroring = true
    shared.cb.door.set(data.team, data.open == true, nil, tonumber(data.away))
    mirroring = false
  elseif name == "cb.allies" and shared.cb.netAllies and not isHost() then
    local seq, i, n = tonumber(data.s), tonumber(data.i), tonumber(data.n)
    if seq and i and n then
      if not allyIn or allyIn.s ~= seq then allyIn = { s = seq, got = 0, parts = {} } end
      if not allyIn.parts[i] then allyIn.parts[i] = tostring(data.l or ""); allyIn.got = allyIn.got + 1 end
      if allyIn.got >= n then
        local lines = {}
        for k = 1, n do
          for line in (allyIn.parts[k] or ""):gmatch("[^;]+") do lines[#lines + 1] = line end
        end
        shared.cb.netAllies.follow(lines)
        allyIn = nil
      end
    end
  elseif name == "cb.vdrop" and vehicles() and tonumber(data.n) and type(data.key) == "string" then
    vehicles().drop(tonumber(data.n), tostring(data.team), data.key, vec(data.pos), tonumber(data.yaw), tonumber(data.ground))
  elseif name == "cb.vst" and vehicles() and tonumber(data.n) then
    local v = vehicles().byNid(tonumber(data.n))
    if v and v ~= vehicles().driving() then
      local p, f, u, sp = vec(data.p), vec(data.f), vec(data.u), tonumber(data.s) or 0
      local function isVec(x) return type(x) == "table" and tonumber(x.x) and tonumber(x.y) and tonumber(x.z) end
      if isVec(p) and isVec(f) and isVec(u) and vehicle.follow
         and pcall(vehicle.follow, v.id, p, f, u, f * sp) and data.d then
        v.netDriverAt = khy.time()
      end
    end
  elseif name == "cb.vride" and vehicles() and by then
    local v = data.n and vehicles().byNid(tonumber(data.n))
    local ok, why = cbnet.ride(by, v and v.id or nil)
    print(string.format("online: friend %d %s%s", by, v and ("drives the " .. v.key) or "is out of the vehicle", ok and "" or (" (" .. tostring(why) .. ")")))
  elseif name == "cb.vwreck" and vehicles() and tonumber(data.n) then
    vehicles().wreck(tonumber(data.n))
  elseif name == "cb.ko" and by then
    friendKO(by, data)
  elseif name == "cb.body" and type(data.key) == "string" and by then
    showBody(by, data.key)
  elseif name == "cb.arms" and type(data.clips) == "table" then
    cbnet.strike(by, data.clips, { rate = tonumber(data.rate) or 1, mirror = data.mirror == true })
  end
end)

-- The host decides when the match is over, and tells everyone.
hook.Add("MatchOver", "cb.online", function(_, loser)
  local d = shared.cb.demolished or {}
  if isHost() then net.send("cb.over", { loser = loser, by = myId(0), red = d.red or 0, blue = d.blue or 0 }) end
end)
-- The host's meter, twice a second: a joiner shows the host's numbers, not its own.
timer.Create("cb.online.meter", 0.5, 0, function()
  local d = shared.cb.demolished
  if isHost() and online() and d then net.send("cb.meter", { red = d.red or 0, blue = d.blue or 0, by = myId(0) }) end
end)



-- ------------------------------------------------------------------ joining
local was = false
local friends = false
local heldSent = {}
local holding = {} -- remote id -> item number shown in its hands
hook.Add("Think", "cb.online", function()
  local on = online()
  if on ~= was then
    was = on
    shared.cb.netTag = on and (tostring(myId(0)) .. ":") or nil
    if on and isClient() then
      -- a joiner plays blue: at the blue spawn, facing its gate, protected
      asJoiner(true)
      shared.cb.hostDecides = true
      if shared.cb.netAllies then shared.cb.netAllies.dropLocal() end -- the host's buddies show instead
      if shared.cb.netDrones then shared.cb.netDrones.dropLocal() end -- and the host's drones
      local p = shared.cb.people.p1
      p.team = "blue"
      if bases and bases.blue then p.teleport(bases.blue.spawn, bases.blue.gate.out) end
      if shared.cb.protect then shared.cb.protect("p1") end
      cbnet.stepAside(0)
      print("online: joined; you play the blue team")
    elseif not on then
      asJoiner(false)
      shared.cb.hostDecides = nil
      -- the host's match and colours stay until this PC's next load (setup.lua then takes its own lobby rows again)
      if cblobby and cblobby.setNetTeams then cblobby.setNetTeams(nil) end
      shared.cb.netSetup, shared.cb.netSetupKey, shared.cb.netHostMatchNo = nil, nil, nil
      shared.cb.hostMeter = nil
      shared.cb.people.p1.team = "red"
      friends = false
      print("online: offline again")
    elseif shared.cb.testTeam then
      -- G693: cb_team is for tests, never online: the match starts again on red
      shared.cb.testTeam = nil
      print("online: hosting; cb_team's test team dropped, the match starts again on the red team")
      cb.restart()
      return
    else
      print("online: hosting; you play the red team")
    end
  end
  if not on then return end
  -- what this screen's players hold, as the item's number (0 nothing)
  local order = shared.cb.itemOrder or {}
  for slot, id in ipairs({ "p1", "p2" }) do
    local key = shared.cb.heldKey and shared.cb.heldKey(id)
    local n = 0
    for i, k in ipairs(order) do if k == key then n = i end end
    if heldSent[slot] ~= n then
      heldSent[slot] = n
      cbnet.setHeld(n, 0, slot - 1)
    end
  end
  local remotes = cbnet.remotes()
  if #remotes > 0 and not friends then
    friends = true
    hook.Run("CbOnlineJoined")
  end
  for _, r in ipairs(remotes) do
    if holding[r.id] ~= r.held then
      local key = order[r.held]
      if cbnet.hold(r.id, key and shared.cb.itemModel and shared.cb.itemModel(key) or nil) then holding[r.id] = r.held end
    end
  end
end)
