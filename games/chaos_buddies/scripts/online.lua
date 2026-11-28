-- luacheck: read globals cbnet (src/Online.cpp; nil in a build without it)
-- online.lua: Chaos Buddies with a friend on another PC (src/Online.h, docs/NETWORKING.md).
--
-- Host: Play > Host online on the title menu, or KKE_NET=host. Join: "Join <name>" on the title
-- menu, or KKE_NET=join:<the host's PC>. The host plays red, whoever joins plays blue; the rival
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
-- Not yet shared (v1): the crates and the money (each PC has its own), the doors, a knocked-out
-- friend's ragdoll (their body stands still until they get up).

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
    strike(clips, opts)
    if online() and clips then
      net.send("cb.arms", { by = myId(person.n - 1), clips = type(clips) == "table" and clips or { clips },
        rate = opts and opts.rate or 1, mirror = opts and opts.mirror or false })
    end
  end
end

local function mine(by)
  return by == myId(0) or (by ~= 0 and by == myId(1))
end
-- A Vec inside a table arrives as a plain table: a Vec again.
local function vec(v)
  if type(v) ~= "table" then return v end
  local x, y, z = tonumber(v.x or v[1]), tonumber(v.y or v[2]), tonumber(v.z or v[3])
  if x and y and z then return Vec(x, y, z) end
  return v
end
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
  if mine(by) then return end -- ours, back from the host
  -- the host passes a joiner's on to the other joiners
  if isHost() and by ~= myId(0) then net.send(name, data) end
  if name == "cb.hook" and WHO[data.h] and type(data.a) == "table" then
    local args = data.a
    args[WHO[data.h]] = "net" .. tostring(by) .. tostring(data.who or "")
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
    if on and isClient() then
      -- a joiner plays blue: at the blue spawn, facing its gate, protected
      asJoiner(true)
      shared.cb.hostDecides = true
      local p = shared.cb.people.p1
      p.team = "blue"
      if bases and bases.blue then p.teleport(bases.blue.spawn, bases.blue.gate.out) end
      if shared.cb.protect then shared.cb.protect("p1") end
      cbnet.stepAside(0)
      print("online: joined; you play the blue team")
    elseif not on then
      asJoiner(false)
      shared.cb.hostDecides = nil
      shared.cb.hostMeter = nil
      shared.cb.people.p1.team = "red"
      friends = false
      print("online: offline again")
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
