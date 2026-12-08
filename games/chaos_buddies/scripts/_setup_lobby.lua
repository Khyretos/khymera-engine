-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- _setup_lobby.lua: the lobby's rows as the match setup (shared.cb.setup), read before arena.lua, crates.lua and
-- rules.lua load (files starting with _ load first). setup.lua used to read them after those, then load every script
-- a second time to build the lobby's map (Kees 2026-12-06 n89: "Quick game takes more than 10 seconds"; the cloud log
-- showed the arena built, then map 1 built again). Now the first load builds the right field.
-- For setup.lua: shared.cb.setupDefaults, shared.cb.fromLobby().

local match = assert(shared.cb.file("match"))
shared.cb = shared.cb or {}

shared.cb.setupDefaults = {
  mode = "demolition", bases = 2, players = 1, cpus = 1, enemies = 1,
  crate_preset = match.crate_preset or "normal",
  win_pct = match.win_demolish_pct or 90,
  time_limit_min = match.time_limit_min or 0,
}
local DEFAULT = shared.cb.setupDefaults
local LOBBY = cblobby and cblobby.options and cblobby.isOpen
local MAP_KEYS = { [0] = "arena", [1] = "map1", [2] = "random", [3] = "ring" }
-- The Random map's seed: a new one each time Random is picked, and on a re-roll (the lobby's "Roll again" row, or R /
-- Y on a pad while the lobby is up); kept in shared.cb across the reloads. KHY_OPTION_SEED fixes it (tests).
local function newSeed() return tonumber(khy.option("seed")) or (math.floor(khy.time() * 1000) % 2147483646 + 1) end
local function fromLobby()
  local o = cblobby.options()
  local s = {}
  for k, v in pairs(DEFAULT) do s[k] = v end
  s.map = MAP_KEYS[o.map or 0] or "arena"
  s.bases = (s.map == "map1" or s.map == "ring") and 4 or 2
  if s.map == "random" then
    local was = shared.cb.setup
    s.seed = (was and was.map == "random" and was.seed) or newSeed()
  end
  -- the lobby's Team size row: No CPUs, or 1 to 4 on every team in play (the rival and more CPUs, buddies on yours: ally.lua)
  s.enemies = o.rival or 1
  s.cpus = s.enemies > 0 and 1 or 0
  s.crate_preset = ({ [0] = "sparse", [1] = "normal", [2] = "plenty" })[o.crates or 1] or "normal"
  s.win_pct = ({ [0] = 50, [1] = 75, [2] = 90, [3] = 100 })[o.win or 2] or 90
  s.time_limit_min = ({ [0] = 0, [1] = 5, [2] = 10, [3] = 15 })[o.time or 0] or 0
  -- the lobby's Game row: Quick game (demolition) or Sandbox (rules.lua: no winner, no clock, a downed base stands again)
  s.mode = (o.mode == 1) and "sandbox" or "demolition"
  -- the teams' colours (_colours.lua): a new pick repaints the bases, so the match loads again like any row
  s.colours = shared.cb.teamColoursKey and shared.cb.teamColoursKey() or ""
  return s
end
shared.cb.fromLobby = fromLobby
shared.cb.newSeed = newSeed

-- the first load (no setup yet): take the lobby's rows now, so arena.lua builds the lobby's map at once
if LOBBY and not shared.cb.setup and not (khy.option and khy.option("proof")) then
  shared.cb.setup = fromLobby()
  print("_setup_lobby.lua: the first load builds the lobby's map, " .. shared.cb.setup.map)
end
