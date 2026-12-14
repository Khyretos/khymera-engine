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
  drop_on_death = true, -- knocked out at 0 health: your items fall where you went down (Kees 9 Dec; the lobby's row)
  blast_pct = 100, -- the lobby's "Explosion power" row: how hard blasts break the bases (G580, items.lua)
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
  -- the lobby's Teams row: 1 to 4 bases on any map (Kees 2026-12-09: maps aren't tied to a team count)
  s.bases = math.max(1, math.min(8, (o.teams or 1) + 1)) -- (5 to 8: the Ring; the other maps take 4, G506)
  if s.map == "random" then
    local was = shared.cb.setup
    s.seed = (was and was.map == "random" and was.seed) or newSeed()
  end
  -- the lobby's Team size row: No CPUs, or 1 to 4 on every team in play (the rival and more CPUs, buddies on yours: ally.lua)
  s.enemies = o.rival or 1
  if s.bases < 2 then s.enemies = 0 end -- one team: your base alone, no CPU rival (it needs a base of its own)
  s.cpus = s.enemies > 0 and 1 or 0
  s.crate_preset = ({ [0] = "sparse", [1] = "normal", [2] = "plenty" })[o.crates or 1] or "normal"
  s.win_pct = ({ [0] = 50, [1] = 75, [2] = 90, [3] = 100 })[o.win or 2] or 90
  s.time_limit_min = ({ [0] = 0, [1] = 5, [2] = 10, [3] = 15 })[o.time or 0] or 0
  -- the lobby's Game row: Quick game (demolition) or Sandbox (rules.lua: no winner, no clock, a downed base stands again)
  s.mode = (o.mode == 1) and "sandbox" or "demolition"
  s.drop_on_death = (o.dropdeath or 0) == 0 -- the lobby's "Drop items on death" row: On (0) / Off (1)
  s.blast_pct = ({ [0] = 25, [1] = 50, [2] = 75, [3] = 100, [4] = 125, [5] = 150 })[o.blastpower or 3] or 100
  -- the teams' colours (_colours.lua): a new pick shows on the room's people at once; the field takes it after Start (setup.lua)
  s.colours = shared.cb.teamColoursKey and shared.cb.teamColoursKey() or ""
  return s
end
shared.cb.fromLobby = fromLobby
shared.cb.newSeed = newSeed

-- ---------------------------------------------------------------- the scene: main menu or match
-- Kees 2026-12-09: "when you start the game, you should see the buddies in the room chilling, not the game itself ... a
-- main entrance screen, main menu, and divide this by scenes, because this is a gameplay scene, not a main menu scene."
-- shared.cb.scene is "menu" or "match". The menu scene is the lobby room with the buddies (lobby_room.lua), the title
-- menu over it, then the lobby in the same room: no field, no bases, no HUD, nothing of the match is built (every match
-- script returns at its top while shared.cb.inMenu()). The match scene is built once, when the walk out of the room ends
-- after Start (setup.lua: shared.cb.toMatch, cb.restart). "Back to the lobby" after a match is the menu scene again.
-- The match from the first frame (no menu scene): no lobby (tests), KHY_OPTION_SCENE=match, a proof, a forced level,
-- KHY_OPTION_SETUP=0, or no title menu up at the first load (KHY_MAIN_MENU=0, benchmarks).
local function sceneNow()
  local opt = khy.option or function() return nil end
  -- (G562, BUILD b302d76a4: the table bare about 3 s after the Map row changed: the lobby flow proof ran in the match
  -- scene, where a Map change loads the whole match again; players change the map in the menu scene, where it does not)
  local lobbyProof = opt("proof") == "lobbyflow"
  if not LOBBY or (opt("proof") and not lobbyProof) or opt("hudproof") or opt("setup") == "0" then return "match" end
  if shared.cb.toMatch then shared.cb.toMatch = nil; return "match" end -- Start: the walk out of the room ended
  if lobbyProof then return "menu" end
  -- Back to the lobby and Pause > Main menu are the menu scene even when a test forced the match at the start
  -- (KHY_OPTION_LEVEL, KHY_OPTION_SCENE=match): those built the field and its HUD under the lobby (4f3fe46e4 2-PC run)
  if shared.cb.reopenLobby then return "menu" end -- the win screen's "Back to the lobby"
  if shared.cb.toMenu then shared.cb.toMenu = nil; return "menu" end -- Pause > Main menu (setup.lua, hook CbMainMenu)
  if opt("scene") == "match" or opt("level") then return "match" end
  if opt("scene") == "menu" then return "menu" end
  if shared.cb.scene == nil then return (ui and ui.menuOpen and ui.menuOpen()) and "menu" or "match" end -- the first load
  return shared.cb.scene
end
shared.cb.scene = sceneNow()
shared.cb.inMenu = function() return shared.cb.scene == "menu" end
print("_setup_lobby.lua: the " .. shared.cb.scene .. " scene")

-- the first load (no setup yet): take the lobby's rows now, so arena.lua builds the lobby's map at once
if LOBBY and not shared.cb.setup and not (khy.option and khy.option("proof")) then
  shared.cb.setup = fromLobby()
  print("_setup_lobby.lua: the first load builds the lobby's map, " .. shared.cb.setup.map)
end
