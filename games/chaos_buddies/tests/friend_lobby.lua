-- friend_lobby.lua (test, run by tests/friend_lobby.py in two copies of the game): the host's side presses Start by itself,
-- KHY_OPTION_FRIENDSTART seconds after a friend is in (or, "alone:<s>", that long after the lobby opened). Both sides say
-- what they see: who stands in the lobby (lobby_room.lua says that itself), which match they are in, and how far off the
-- friend's body stands.
-- luacheck: read globals friends (nil in a build before that table)
local net_ = friends or cbnet -- (cbnet before the games shared one set of online players)
-- KHY_OPTION_FRIENDMAP=<name>: this copy has another map picked in its lobby than the friend's
local MAP = khy.option and khy.option("friendmap")
if MAP then
  local rows = shared.cb.fromLobby
  shared.cb.fromLobby = function()
    local s = rows()
    s.map = MAP
    return s
  end
end
local START = khy.option and khy.option("friendstart") or ""
local alone = tonumber(START:match("^alone:(%d+)$") or "")
local after = tonumber(START)
-- everyone online by the lobby's own list: a friend in the lobby stands nowhere yet, so remotes() leaves them out
local waiting = {}
hook.Add("NetMessage", "zz_friend_lobby", function(name, data)
  if name == "cb.lobbypos" and tostring(data.by) ~= tostring(net_.playerId(0)) then waiting[1] = data.by end
end)
local function net_players() return waiting end
local began, seenAt, pressed, said = khy.time(), nil, false, 0
local worst, theirs, met = 0, 0, nil -- metres off the own base's spawn since the match began (nobody moves in this test)
local function off(at, team)
  local b = shared.cb.bases and shared.cb.bases[team]
  return b and at and (at - b.spawn):length() or 0
end
-- KHY_OPTION_FRIENDSLAP=1: the host walks up to the friend, slaps, slaps the air 4 m away and sets off a blast that spares
-- its own person, then runs two buddy slaps that name whom they touch; then the friend slaps the host and the air; last the host
-- swings a sledgehammer at the friend's body from 1.5 m (G1356). Each prints what it was hurt by.
local SLAP, step = khy.option and khy.option("friendslap") == "1", 0
-- The first way (flat) with nothing in it for so many metres round the other: put down in a crate he would stand elsewhere.
local function freeWay(at, far)
  for i = 0, 15 do
    local way = Vec(math.sin(i * math.pi / 8), 0, math.cos(i * math.pi / 8))
    local free = true
    for _, y in ipairs({ 0.3, 1.2 }) do
      for _, side in ipairs({ -0.35, 0.35 }) do
        free = free and not physics.raycast(at + way * 0.45 + Vec(way.z * side, y, -way.x * side), way, far + 0.3)
      end
    end
    if free then return way end
  end
  print("TEST no free way of " .. far .. " m")
  return Vec(0, 0, 1)
end
local function act(t, client, other)
  local steps = client and { { 19, 0.9 }, { 23, 4 } }
    or { { 3, 0.9 }, { 7, 4 }, { 11, 2, "blast" }, { 15, 2, "names" }, { 28, 1.5, "hammer" } } -- s, metres off, what (a slap)
  local s = steps[step + 1]
  if not s or t < s[1] or not other then return end
  step = step + 1
  local me = shared.cb.people.p1
  local way = freeWay(other.pos, s[2])
  me.teleport(other.pos + way * s[2] + Vec(0, 0.05, 0), way * -1)
  if s[3] == "hammer" then shared.cb.equip(me, "sledgehammer") end
  timer.Simple(s[3] == "hammer" and 2 or 0.6, function()
    print(string.format("TEST acts: a %s at %.1f m", s[3] or "slap", s[2]))
    if s[3] == "blast" then hook.Run("CbBlast", me.pos() + Vec(0, 1, 0) - way * 0.7, 2.5, 1, 20, "p1", "p1")
    elseif s[3] == "names" then -- a buddy's slaps name the one they touched: first our own player, then the friend
      for _, id in ipairs({ "p1", "net" .. other.id }) do hook.Run("CbSlap", me.pos(), way * -1, 1, 4, 1, "cpu_red_1", { hits = { [id] = true } }) end
    elseif s[3] == "hammer" then shared.cb.useHeld("p1") -- (at the body: the aim goes through it, no hurt boxes here)
    else shared.cb.slapAs("p1", 0.1) end
  end)
end
hook.Add("CbSlap", "zz_friend_lobby", function(from, dir, _, _, reach, who, how)
  local to = player.position() + Vec(0, 1.1, 0) - from
  print(string.format("TEST a slap by %s: %.2f m off p1 (reach %.2f), %.0f%% towards them%s", tostring(who), Vec(to.x, 0, to.z):length(), reach,
    Vec(to.x, 0, to.z):normalized():dot(dir) * 100, how and how.hits and ", hits named" or ""))
end)
hook.Add("CbHurt", "zz_friend_lobby", function(who, amount, why)
  print(string.format("TEST %s is hurt by %s: %.1f", tostring(who), tostring(why), tonumber(amount) or 0))
end)
hook.Add("Think", "zz_friend_lobby", function()
  local now = khy.time()
  local others = net_.remotes()
  if not shared.cb.netMatchKey or shared.cb.inMenu() then
    if #net_players() > 0 and not seenAt then seenAt = now end
    local due = (alone and now - began > alone) or (after and seenAt and now - seenAt > after)
    if due and not pressed and cblobby.isOpen() then
      pressed = true
      print("TEST Start")
      cblobby.start()
    end
    return
  end
  local client = net_.state() == "client"
  if now - began > 0.5 then worst = math.max(worst, off(player.position(), client and "blue" or "red")) end
  if others[1] and others[1].pos then -- (the first second their body may still be on its way to where they are)
    met = met or now
    if now - met > 1 then theirs = math.max(theirs, off(others[1].pos, client and "red" or "blue")) end
  end
  if SLAP and met then act(now - met, client, others[1]) end
  if now - began < 6 or now < said then return end -- (the first seconds: the field loads, the bodies are placed)
  said = now + 2
  local far = {}
  for _, r in ipairs(others) do if r.pos then far[#far + 1] = string.format("%.0f", (r.pos - player.position()):length()) end end
  print(string.format("TEST in the match; friends at [%s] m; at most %.1f m off the own spawn, the friend %.1f m; match %s", table.concat(far, " "),
    worst, theirs, shared.cb.netMatchKey()))
end)
