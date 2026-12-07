-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- console.lua: Chaos Buddies test commands for the dev console (G347, engine console.command; docs/SCRIPTING.md).
-- Open the console and type one (help lists them):
--   cb_god [p1|p2]       infinite health on or off for that player (p1 when left out)
--   cb_crates [n]        n crates (3) drop in front of player 1
--   cb_money [n]         n crates (5) onto player 1's team pad (crates are the money: the shop spends them)
--   cb_sandbox           the lobby's Game row to Sandbox (applies at once, no reload)
--   cb_rival             the rival stands still at its spot, or walks again
--   cb_win               the round ends: player 1's team wins (every other base counts as demolished)
-- Nothing here runs unless someone types it; without the engine's console the file does nothing.

-- (read through _G: a tree without the console module still checks clean)
local console = rawget(_G, "console")
if not (console and console.command) then return end
shared.cb = shared.cb or {}

local function p1() return shared.cb.people and shared.cb.people.p1 end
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
console.command("cb_god", "Infinite health on or off: cb_god [p1|p2]", function(who)
  wrapHurt()
  who = (who == "p2") and "p2" or "p1"
  shared.cb.god[who] = not shared.cb.god[who] or nil
  say(string.format("%s infinite health %s", who, shared.cb.god[who] and "on" or "off"))
end)

console.command("cb_crates", "Crates drop in front of player 1: cb_crates [n]", function(n)
  n = math.max(1, math.min(30, math.floor(tonumber(n) or 3)))
  local p = p1()
  if not (p and shared.cb.spawnCrate) then return say("no player or no crates") end
  local at, f = p.pos(), p.facing()
  for i = 1, n do
    shared.cb.spawnCrate(at + f * 2.5 + Vec((i - (n + 1) / 2) * 1.2, 4 + i * 0.5, 0))
  end
  say(string.format("%d crate(s) dropping in front of p1", n))
end)

console.command("cb_money", "Crates onto player 1's team pad (crates are the money): cb_money [n]", function(n)
  n = math.max(1, math.min(40, math.floor(tonumber(n) or 5)))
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

print("console.lua: test commands cb_god, cb_crates, cb_money, cb_sandbox, cb_rival, cb_win")
