-- luacheck: read globals cb cbnet (the game's own table, src/ChaosData.cpp; cbnet: src/Online.cpp, nil without it)
-- console.lua: Chaos Buddies test commands for the dev console (G347, engine console.command; docs/SCRIPTING.md).
-- Open the console and type one (help lists them):
--   cb_god [p1|p2]       infinite health on or off for that player (p1 when left out)
--   cb_crates [n]        n crates (3) drop in front of player 1
--   cb_money [n]         n crates (5) onto player 1's team pad (crates are the money: the shop spends them)
--   cb_sandbox           the lobby's Game row to Sandbox (applies at once, no reload)
--   cb_rival             the rival stands still at its spot, or walks again
--   cb_win               the round ends: player 1's team wins (every other base counts as demolished)
-- G660 (Kees 13 Dec 06:06 NL: "so I can test any vehicle we add"):
--   cb_items             every item key (data/items.json), the vehicles marked
--   cb_item <key>        that item in player 1's hand (a vehicle key: cb_vehicle)
--   cb_vehicle <key> [in]  that vehicle dropped for player 1's team as a bought one lands (a free parking bay, else
--                        behind the garage door; vehicle.spawn, so the spawn guard checks it in test runs); "in": you
--                        ride it once it is down
--   scenario run vehicle_<key> [s]  one per vehicle in data/items.json (KHY_SCENARIO=vehicle_motorbike:20): dropped,
--                        ridden, driven round a circle by the script; "SCENARIO vehicle_<key>" lines each second
-- G693 (Kees 13 Dec CBTEAM1, test-only):
--   cb_team [team|off]   the match starts again with player 1 on that team (its crates, buddies and score go with it;
--   cb_base [team|off]   the rival takes red when you take blue); off: red again. No word: the teams there are. Never
--                        online (refused there, and hosting drops it); shipping builds have no console, so no command.
-- Nothing here runs unless someone types it; without the engine's console the file does nothing.

-- (read through _G: a tree without the console module still checks clean)
local console = console
if not (console and console.command) then return end
shared.cb = shared.cb or {}

local function p1() return shared.cb.people and shared.cb.people.p1 end
-- a command's words: the engine passes one list of strings (ScriptConsole.cpp fn(args)); G660 found cb_god and cb_crates
-- reading that list as their first word (cb_god p2 always switched p1, cb_crates 8 always dropped 3)
local function word(args, i)
  if type(args) == "table" then return args[i] end
  if i == 1 then return args end
end
local function say(s) print("console: " .. s) end

-- cb_god: shared.cb.hurt skips a player in god mode (kept across reloads in shared.cb.god)
shared.cb.god = shared.cb.god or {}
-- (wrapped at the first cb_god: health.lua loads after this file)
local function wrapHurt()
  local hurt = shared.cb.hurt
  if not hurt or shared.cb.godWrapped == hurt then return end
  local wrapped = function(who, ...)
    if shared.cb.god[who] then return end
    return hurt(who, ...)
  end
  shared.cb.hurt, shared.cb.godWrapped = wrapped, wrapped
end
console.command("cb_god", "Infinite health on or off: cb_god [p1|p2]", function(args)
  wrapHurt()
  local who = (word(args, 1) == "p2") and "p2" or "p1"
  shared.cb.god[who] = not shared.cb.god[who] or nil
  say(string.format("%s infinite health %s", who, shared.cb.god[who] and "on" or "off"))
end)

console.command("cb_crates", "Crates drop in front of player 1: cb_crates [n]", function(args)
  local n = math.max(1, math.min(30, math.floor(tonumber(word(args, 1)) or 3)))
  local p = p1()
  if not (p and shared.cb.spawnCrate) then return say("no player or no crates") end
  local at, f = p.pos(), p.facing()
  for i = 1, n do
    shared.cb.spawnCrate(at + f * 2.5 + Vec((i - (n + 1) / 2) * 1.2, 4 + i * 0.5, 0))
  end
  say(string.format("%d crate(s) dropping in front of p1", n))
end)

console.command("cb_money", "Crates onto player 1's team pad (crates are the money): cb_money [n]", function(args)
  local n = math.max(1, math.min(40, math.floor(tonumber(word(args, 1)) or 5)))
  local p = p1()
  if not (p and shared.cb.fillPad) then return say("no player or no pad") end
  shared.cb.fillPad(p.team, n)
  say(string.format("%d crate(s) on the %s pad", n, p.team))
end)

console.command("cb_sandbox", "The Game row to Sandbox, at once (no reload)", function()
  if not (cblobby and cblobby.set) then return say("no lobby here") end
  cblobby.set("mode", 1)
  say("Game: Sandbox")
end)

local rivalStill = false
console.command("cb_rival", "The rival stands still, or walks again", function()
  local r = shared.cb.rival and shared.cb.rival()
  if not (r and shared.cb.rivalPark) then return say("no rival in this match") end
  rivalStill = not rivalStill
  shared.cb.rivalPark(r.pos, r.facing, rivalStill and 1e6 or 0)
  say(rivalStill and "rival stands still" or "rival walks again")
end)

console.command("cb_win", "The round ends now: player 1's team wins", function()
  local p = p1()
  if not (p and shared.cb.finish and shared.cb.bases) then return say("no match to win") end
  for team in pairs(shared.cb.bases) do
    if team ~= p.team then
      if shared.cb.demolished then shared.cb.demolished[team] = 1 end
      shared.cb.finish(team)
    end
  end
  say(p.team .. " wins the round")
end)

-- ---- G693: player 1's team, for tests ----
local function teamCmd(args)
  local want = word(args, 1)
  local bases, have = shared.cb.bases or {}, {}
  for team in pairs(bases) do have[#have + 1] = team end
  table.sort(have)
  local now = (p1() and p1().team) or "red"
  if not want then return say("player 1 plays " .. now .. "; teams here: " .. table.concat(have, ", ") .. " (cb_team <team>, off = red)") end
  if cbnet and cbnet.state and select(2, cbnet.state()) then return say("cb_team is for tests: never in an online match") end
  if want == "off" then want = "red" end
  if not bases[want] then return say("no " .. want .. " base on this map; teams here: " .. table.concat(have, ", ")) end
  if not (cb and cb.restart) then return say("no match restart here") end
  shared.cb.testTeam = want ~= "red" and want or nil
  say("player 1 plays " .. want .. " from the next match: it starts again now")
  print("CBTEAM " .. now .. " -> " .. want .. " (match restarts)")
  cb.restart()
end
console.command("cb_team", "Player 1's team, the match starts again (tests): cb_team [team|off]", teamCmd)
console.command("cb_base", "The same as cb_team: cb_base [team|off]", teamCmd)

-- ---- G660: items and vehicles ----
local items = shared.cb.file and shared.cb.file("items") or {}
local function keys(vehicles)
  local out = {}
  for k, it in pairs(items) do
    if type(it) == "table" and not k:find("^//") and (vehicles == nil or (it.vehicle ~= nil) == vehicles) then out[#out + 1] = k end
  end
  table.sort(out)
  return out
end
console.command("cb_items", "Every item key; the vehicles (cb_vehicle) marked", function()
  say("items: " .. table.concat(keys(false), ", ") .. "\nvehicles: " .. table.concat(keys(true), ", "))
end)
console.command("cb_item", "An item in player 1's hand: cb_item <key> (cb_items lists them)", function(args)
  local key, p = word(args, 1), p1()
  local it = key and items[key]
  if not (it and type(it) == "table") then return say("which one? cb_items lists them") end
  if it.vehicle then return say(key .. " is a vehicle: cb_vehicle " .. key) end
  if not (p and shared.cb.equip) then return say("no player 1 or no hands in this match") end
  shared.cb.equip(p, key)
  say(key .. " in p1's hand")
end)
-- a vehicle for player 1's team, down where a bought one lands; when down (and asked), ridden
local waitRide = nil -- {key, since, drive, scenario}
local function dropFor(key, ride, scenario)
  local p = p1()
  if not (items[key] and items[key].vehicle) then return false, "no vehicle " .. tostring(key) .. " (cb_items lists them)" end
  if not (p and shared.cb.dropVehicle) then return false, "no player 1 or no vehicle drops in this match" end
  shared.cb.dropVehicle(p.team, key, p.pos())
  if ride then waitRide = { key = key, since = khy.time(), scenario = scenario, after = #(shared.cb.vehicles or {}) } end
  return true
end
console.command("cb_vehicle", "A vehicle dropped for player 1's team: cb_vehicle <key> [in] (cb_items lists them)", function(args)
  local key, ride = word(args, 1), word(args, 2) == "in"
  local ok, why = dropFor(key, ride)
  say(ok and (key .. " coming down for p1's team" .. (ride and "; you ride it once it lands" or "")) or why)
end)
-- the first of that key for that team landed after the drop was asked (an older one of the same key is not it)
local function landedSince(key, team, after)
  local list = shared.cb.vehicles or {}
  for i = after + 1, #list do
    local rec = list[i]
    if rec.key == key and rec.team == team then return rec end
  end
end
local drive = nil -- {key, id, t0, last, home}: a scenario's vehicle, driven by the script
hook.Add("Think", "cb.console.vehicles", function()
  if waitRide then
    local p = p1()
    local rec = p and landedSince(waitRide.key, p.team, waitRide.after)
    if rec and rec.id then
      -- by hand: vehicles.lua's own ride (your controls drive, E gets off); a scenario: ridden here, the script drives
      local ok, why = true, nil
      if waitRide.scenario or not shared.cb.rideVehicle then ok, why = player.ride(rec.id, { drive = false })
      else shared.cb.rideVehicle(rec) end
      say(("riding the %s: %s%s"):format(waitRide.key, tostring(ok), why and (" " .. tostring(why)) or ""))
      if waitRide.scenario and ok then
        local st = vehicle.state(rec.id)
        drive = { key = waitRide.key, id = rec.id, t0 = khy.time(), last = 0, home = st and st.pos or Vec(0, 0, 0) }
      end
      waitRide = nil
    elseif khy.time() - waitRide.since > 15 then
      say(waitRide.key .. " never landed (15 s)")
      waitRide = nil
    end
  end
  if drive then
    local st = vehicle.state(drive.id)
    if not (st and st.pos) then drive = nil return end
    local t = khy.time() - drive.t0
    local kmh = (st.speed or 0) * 3.6
    -- 3 s straight (out of the garage or off the bay), then a circle to the left, held near 10 km/h
    vehicle.drive(drive.id, { throttle = kmh < 10 and 0.5 or 0, brake = 0, steer = t > 3 and 0.45 or 0, handBrake = 0 })
    if t - drive.last >= 1 then
      drive.last = t
      print(("SCENARIO vehicle_%s: t %.0f s, %.1f m from where it landed, %.1f km/h, upright %.2f"):format(drive.key, t,
            Vec(st.pos.x - drive.home.x, 0, st.pos.z - drive.home.z):length(), kmh, st.up and st.up.y or 1))
    end
  end
end)
if console.scenario then
  for _, key in ipairs(keys(true)) do
    console.scenario("vehicle_" .. key, ("The %s dropped for p1's team, ridden and driven round a circle (G660)"):format(key), function()
      local ok, why = dropFor(key, true, true)
      return ok and ("vehicle_%s: coming down; ridden and driven once it lands"):format(key) or why
    end)
  end
end

print("console.lua: test commands cb_god, cb_crates, cb_money, cb_sandbox, cb_rival, cb_win, cb_items, cb_item, cb_vehicle, cb_team, cb_base")
