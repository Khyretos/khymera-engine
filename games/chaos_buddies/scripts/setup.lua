-- setup.lua: the match setup screen (2026-11-30). Before the first match, and from the win screen's
-- "New match setup", you choose:
--   Mode         Demolition (the only mode so far)
--   Bases        2 or 4 (4 needs a level with 4 bases: the arena has 2, so it is shown but can't start yet)
--   Players      1 or 2 on this machine (player 2 presses A on a controller to join; the engine has 2 local players)
--   CPUs         0 or 1 (the rival, rival.lua, plays blue; a base with a person can't also have a CPU)
--   Crate drops  sparse / normal / plenty (data/crates.json presets)
--   Win at       how much of a base must be down
--   Time limit   none, 5, 10 or 15 minutes
-- Start keeps the choices in shared.cb.setup and starts a fresh match (cb.restart: every script loads
-- again and reads them; rules.lua, crates.lua and rival.lua do). While the screen is open the match
-- waits: no drops, no rival, the player stands still.
-- Mouse: click the arrows and Start. Keys: Up/Down pick a row, Left/Right change it, Enter starts.
-- Pad: D-pad, A starts.
-- KHY_OPTION_SETUP=0 skips the screen (straight into a match with the defaults); proof runs skip it too.

local match = assert(shared.cb.file("match"))
local crateData = assert(shared.cb.file("crates"))
shared.cb = shared.cb or {}

local function basesInLevel()
  local n = 0
  for _ in pairs(shared.cb.bases or {}) do n = n + 1 end
  return n
end

-- ---------------------------------------------------------------- the rows
-- Each: key, label, options (shown words), values, and a note shown under the panel when the row is picked.
local ROWS = {
  { key = "mode", label = "Mode", words = { "Demolition" }, values = { "demolition" },
    note = "Knock the other base down before they knock yours. More modes later." },
  { key = "bases", label = "Bases", words = { "2", "4" }, values = { 2, 4 },
    note = "How many teams. 4 needs a map with 4 bases." },
  { key = "players", label = "Players", words = { "1", "2" }, values = { 1, 2 },
    note = "People on this computer. Player 2 presses A on a controller to join (split screen)." },
  { key = "cpus", label = "CPU opponents", words = { "0", "1" }, values = { 0, 1 },
    note = "Computer players. The CPU plays the blue base." },
  { key = "crate_preset", label = "Crate drops", words = { "Few", "Normal", "Lots" }, values = { "sparse", "normal", "plenty" },
    note = "" },
  { key = "win_pct", label = "Win when a base is", words = { "50% down", "75% down", "90% down", "100% down" }, values = { 50, 75, 90, 100 },
    note = "How much of a base has to be gone to win." },
  { key = "time_limit_min", label = "Time limit", words = { "None", "5 min", "10 min", "15 min" }, values = { 0, 5, 10, 15 },
    note = "When time is up, the base with less damage wins." },
}

-- the crate rows' notes say how often
for _, r in ipairs(ROWS) do
  if r.key == "crate_preset" then
    local p = crateData.presets or {}
    r.note = string.format("A crate every %d s (Few), %d s (Normal) or %d s (Lots).",
      (p.sparse or {}).every_s or 12, (p.normal or {}).every_s or 7, (p.plenty or {}).every_s or 4)
  end
end

-- The choices now: the last match's, else the defaults from data/match.json.
local DEFAULT = shared.cb.setupDefaults -- _setup_lobby.lua
local choice = {}
for k, v in pairs(DEFAULT) do choice[k] = v end
for k, v in pairs(shared.cb.setup or {}) do choice[k] = v end

local function indexOf(row, v)
  for i, x in ipairs(row.values) do if x == v then return i end end
  return 1
end

-- What can't be: returns the reason Start is off, or nil.
local function problem()
  local have = basesInLevel()
  if choice.bases > have then
    return string.format("This map has %d bases. 4 bases needs a 4-base map (coming with the new maps).", have)
  end
  if choice.players + choice.cpus > choice.bases then
    return "More players and CPUs than bases."
  end
  if choice.players + choice.cpus < 1 then return "Somebody has to play." end
  return nil
end

-- Keep the numbers sensible after a change: CPUs fill the bases people don't.
local function fix(changed)
  local free = math.max(0, choice.bases - choice.players)
  if changed ~= "cpus" then choice.cpus = math.min(1, free) end
  if choice.cpus > free then choice.cpus = free end
end

-- ---------------------------------------------------------------- the panel
local rowsRml = {}
for i, r in ipairs(ROWS) do
  rowsRml[#rowsRml + 1] = string.format(
    '<div class="row" id="row%d"><span class="label">%s</span>' ..
    '<span class="arrow" id="prev%d">&lt;</span><span class="val" id="val%d"></span><span class="arrow" id="next%d">&gt;</span></div>',
    i, r.label, i, i, i)
end

local panel = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f2f4f8; }
  div { display: block; }
  #shade { display: none; position: absolute; left: 0; top: 0; width: 100%; height: 100%; background-color: #0a0c12b0; }
  #panel { position: absolute; top: 12%; left: 50%; margin-left: -330dp; width: 660dp; padding: 22dp 28dp;
           background-color: #141a26f2; border-radius: 18dp; border-width: 3dp; border-color: #ffcc44; }
  #title { font-size: 38dp; font-weight: bold; color: #ffcc44; text-align: center; }
  #sub { font-size: 16dp; color: #aeb6c8; text-align: center; margin-bottom: 14dp; }
  .row { height: 46dp; line-height: 46dp; padding: 0 12dp; margin-bottom: 6dp; border-radius: 10dp; background-color: #222a3c;
         border-width: 2dp; border-color: #222a3c; }
  .row.sel { border-color: #ffcc44; background-color: #33384a; }
  .label { display: inline-block; width: 300dp; font-size: 20dp; }
  .arrow { display: inline-block; width: 40dp; text-align: center; font-size: 24dp; font-weight: bold; color: #ffcc44; border-radius: 8dp; }
  .arrow:hover { background-color: #4a5370; }
  .val { display: inline-block; width: 170dp; text-align: center; font-size: 20dp; font-weight: bold; }
  .val.bad { color: #e08a7a; }
  #note { font-size: 15dp; color: #c9d0de; min-height: 40dp; margin: 10dp 4dp 6dp 4dp; }
  #why { font-size: 15dp; color: #e08a7a; min-height: 20dp; margin: 0 4dp 10dp 4dp; }
  #start { display: block; width: 260dp; margin-left: auto; margin-right: auto; padding: 12dp 0; text-align: center; font-size: 26dp;
           font-weight: bold; background-color: #ffcc44; color: #1a1a1a; border-radius: 12dp; }
  #start:hover { background-color: #ffe08a; }
  #start.off { background-color: #5a5a5a; color: #9a9a9a; }
  #keys { font-size: 13dp; color: #8d95a8; text-align: center; margin-top: 10dp; }
  #home { display: none; position: absolute; left: 0; top: 0; width: 100%; height: 100%; background-color: #0a0c12; }
  #bigtitle { position: absolute; top: 24%; width: 100%; text-align: center; font-size: 84dp; font-weight: bold; color: #ffcc44; }
  #tagline { position: absolute; top: 40%; width: 100%; text-align: center; font-size: 22dp; color: #aeb6c8; }
  #play { position: absolute; top: 56%; left: 50%; margin-left: -150dp; width: 300dp; padding: 16dp 0; text-align: center;
          font-size: 32dp; font-weight: bold; background-color: #ffcc44; color: #1a1a1a; border-radius: 14dp; }
  #play:hover { background-color: #ffe08a; }
  #homekeys { position: absolute; top: 70%; width: 100%; text-align: center; font-size: 15dp; color: #8d95a8; }
</style></head>
<body>
<div id="home">
  <div id="bigtitle">Chaos Buddies</div>
  <div id="tagline">Knock their base down before they knock yours.</div>
  <div id="play">Play</div>
  <div id="homekeys">Click Play, or press Enter (A on a controller).</div>
</div>
<div id="shade">
<div id="panel">
  <div id="title">Chaos Buddies</div>
  <div id="sub">Match setup</div>
  ]] .. table.concat(rowsRml, "\n  ") .. [[
  <div id="note"></div>
  <div id="why"></div>
  <div id="start">Start match</div>
  <div id="keys">Click the arrows, or Up/Down and Left/Right (D-pad). Enter or A starts.</div>
</div></div></body>
</rml>]])

local isOpen, sel = false, 1

local function draw()
  for i, r in ipairs(ROWS) do
    local k = indexOf(r, choice[r.key])
    ui.text(panel, "val" .. i, r.words[k])
    ui.class(panel, "row" .. i, "sel", i == sel)
    local bad = (r.key == "bases" and choice.bases > basesInLevel())
    ui.class(panel, "val" .. i, "bad", bad)
  end
  ui.text(panel, "note", ROWS[sel].note or "")
  local why = problem()
  ui.text(panel, "why", why or "")
  ui.class(panel, "start", "off", why ~= nil)
end

local function change(i, step)
  local r = ROWS[i]
  local k = indexOf(r, choice[r.key]) + step
  if k < 1 then k = #r.values elseif k > #r.values then k = 1 end
  choice[r.key] = r.values[k]
  fix(r.key)
  sel = i
  draw()
end

local function freeze(on)
  local p1 = shared.cb.people and shared.cb.people.p1
  if p1 and p1.still then p1.still(on and true or false) end -- (speed 0 is refused: speedScale is 0.1 .. 4)
  if player and player.freeMouse then player.freeMouse(on and true or false) end
end

local function open()
  isOpen = true
  shared.cb.over = true -- the match waits (drops, rules, rival, items all stop on this)
  shared.cb.inSetup = true
  ui.property(panel, "shade", "display", "block")
  freeze(true)
  draw()
end
-- other scripts (the win screen) ask for it; it opens in this script's Think (only this script may change its page)
local wantOpen = false
shared.cb.openSetup = function() wantOpen = true end

local function start()
  if problem() then return end
  local s = {}
  for k, v in pairs(choice) do s[k] = v end
  shared.cb.setup = s
  isOpen = false
  shared.cb.inSetup = nil
  ui.property(panel, "shade", "display", "none")
  freeze(false)
  print(string.format("setup: start %s, %d bases, %d player(s), %d CPU, crates %s, win at %d%%, time %s",
    s.mode, s.bases, s.players, s.cpus, s.crate_preset, s.win_pct, s.time_limit_min > 0 and (s.time_limit_min .. " min") or "none"))
  cb.restart() -- every script loads again and reads shared.cb.setup
end
local wantStart = false
shared.cb.startMatch = function() wantStart = true end -- (for tests: the same as pressing Start)

for i in ipairs(ROWS) do
  ui.onClick(panel, "prev" .. i, function() change(i, -1) end)
  ui.onClick(panel, "next" .. i, function() change(i, 1) end)
  ui.onClick(panel, "row" .. i, function() sel = i; draw() end)
end
ui.onClick(panel, "start", start)

input.define("cb_setup_up", "Match setup: row above", "Up", "dpad_up")
input.define("cb_setup_down", "Match setup: row below", "Down", "dpad_down")
input.define("cb_lobby_reroll", "Lobby: roll the Random map again", "R", "y")
input.define("cb_setup_left", "Match setup: previous choice", "Left", "dpad_left")
input.define("cb_setup_right", "Match setup: next choice", "Right", "dpad_right")
input.define("cb_setup_start", "Match setup: start", "Return", "a")

-- ---------------------------------------------------------------- the main menu (title page)
-- Shown once when the game starts, before the match options; Play goes on to them.
local onHome = false
local homeOpenedAt = 0
local function openHome()
  onHome = true
  homeOpenedAt = khy.time()
  shared.cb.over = true
  shared.cb.inSetup = true
  ui.property(panel, "home", "display", "block")
  freeze(true)
end
local function leaveHome()
  onHome = false
  ui.property(panel, "home", "display", "none")
  open()
end
ui.onClick(panel, "play", function() if onHome then leaveHome() end end)
local wantHome = false
-- (for tests: show the main menu, and press its Play)
local wantPlay = false
shared.cb.showHome = function() wantHome = true end
shared.cb.pressPlay = function() wantPlay = true end

hook.Add("Think", "cb.setup", function()
  if wantHome then
    if ui.menuOpen and ui.menuOpen() then return end
    wantHome = false
    openHome()
  end
  if onHome then
    if wantPlay then wantPlay = false; leaveHome(); return end
    if input.pressed("cb_setup_start") and khy.time() - homeOpenedAt > 0.2 then leaveHome() end
    return
  end
  if wantStart then wantStart = false; if isOpen then start() end end
  if wantOpen and not isOpen then
    -- after the game's own title menu has closed
    if ui.menuOpen and ui.menuOpen() then return end
    wantOpen = false
    open()
  end
  if not isOpen then return end
  if input.pressed("cb_setup_up") then sel = (sel - 2) % #ROWS + 1; draw() end
  if input.pressed("cb_setup_down") then sel = sel % #ROWS + 1; draw() end
  if input.pressed("cb_setup_left") then change(sel, -1) end
  if input.pressed("cb_setup_right") then change(sel, 1) end
  if input.pressed("cb_setup_start") then start() end
end)

-- ---------------------------------------------------------------- the lobby (G153)
-- With the game's lobby (cblobby, src/Versus.cpp) the engine's title menu is the main menu and these
-- choices are rows on the lobby card (Map, CPU opponents, Crate drops, Win when a base is, Time limit):
-- this screen and its own title page stay shut, and a changed row loads the match scripts again with it.
local LOBBY = cblobby and cblobby.options and cblobby.isOpen
-- the lobby's rows as a setup: _setup_lobby.lua (it loads before arena.lua, so the first load already builds the
-- lobby's map: no second load at the start, Kees 2026-12-06 n89 "more than 10 seconds to load")
local fromLobby, newSeed = shared.cb.fromLobby, shared.cb.newSeed
local LIVE_KEYS = { mode = true, crate_preset = true, win_pct = true, time_limit_min = true }
local function same(a, b)
  for k, v in pairs(a) do if b[k] ~= v then return false end end
  return true
end
-- online, a joiner plays the host's match: its map, seed, teams, rules and colours (scripts/online.lua "cb.setup"), not
-- this PC's lobby rows; once offline (or the scene is the menu) its own rows again
local function hostSetup()
  if not shared.cb.netSetup then return nil end
  local role, on
  if cbnet and cbnet.state then role, on = cbnet.state() end
  if on and role == "client" then return shared.cb.netSetup end
  shared.cb.netSetup, shared.cb.netSetupKey = nil, nil
  if cblobby and cblobby.setNetTeams then cblobby.setNetTeams(nil) end
  return nil
end
if LOBBY then
  local was = shared.cb.setup
  shared.cb.setup = hostSetup() or fromLobby()
  if shared.cb.reopenLobby then shared.cb.reopenLobby = nil; cblobby.open() end
  local menu = shared.cb.inMenu and shared.cb.inMenu()
  if not (was and same(was, shared.cb.setup)) then
    -- (the first load read the lobby's rows already: _setup_lobby.lua set shared.cb.setup before arena.lua ran)
    print("setup: from the lobby, map " .. shared.cb.setup.map .. ((was or menu) and "" or "; the match loads again with the lobby's rows"))
    if not was and not menu then cb.restart() end
  end
  shared.cb.openSetup = function() shared.cb.reopenLobby = true; cb.restart() end -- the win screen: back to the lobby (the menu scene)
  -- Pause > Main menu (Kees 2026-12-09: "unload the map and load in the scene of the guys again"): the match is unloaded
  -- (every script loads again in the menu scene: no field, no bases, no HUD) and the buddies' room stands under the title.
  hook.Add("CbMainMenu", "cb.setup.scene", function()
    if menu then return end
    shared.cb.toMenu, shared.cb.coloursPending, shared.cb.over = true, nil, nil
    print("setup: Main menu: the match is unloaded, the menu scene loads")
    cb.restart()
  end)
  -- the walk out of the room ended (lobby_room.lua): from the menu scene the match scene is built now, with every row and
  -- colour as picked (one load); in a match, colours picked since the field was built paint it now
  hook.Add("CbLobbyWalkedOut", "cb.setup.scene", function()
    if menu then
      shared.cb.toMatch, shared.cb.coloursPending = true, nil
      print("setup: Start: the match scene loads (" .. shared.cb.setup.map .. ", " .. tostring(shared.cb.setup.bases) .. " teams)")
      cb.restart()
      return
    end
    if not shared.cb.coloursPending then return end
    shared.cb.coloursPending = nil
    print("setup: the match loads once with the colours picked in the lobby")
    cb.restart()
  end)
  -- The 2-PC run's next match (KHY_OPTION_NETCHECK_MATCHES=2, zz_netcheck.lua): the host is back in the lobby after
  -- the win; 4 s later it presses Start, so the joiner (waiting on its win screen) builds the host's next match.
  local wantMatches = tonumber(khy.option and khy.option("netcheck_matches") or "") or 1
  if menu and wantMatches > 1 and (shared.cb.netcheckOvers or 0) < wantMatches and cblobby.start then
    local role, on
    if cbnet and cbnet.state then role, on = cbnet.state() end
    if on and role == "host" then
      -- (a picture of the lobby first: the host's lobby with no match HUD over it, cbnet.shot / KHY_NETCHECK_SHOTS)
      timer.Simple(3, function() if cbnet.shot then cbnet.shot(string.format("host-lobby-%d", shared.cb.netcheckOvers or 0)) end end)
      timer.Simple(4, function()
        print(string.format("setup: netcheck: the host starts match %d of %d", (shared.cb.netcheckOvers or 0) + 1, wantMatches))
        cblobby.start()
      end)
    end
  end
  local nextLook = 0
  hook.Add("Think", "cb.setup.lobby", function()
    if not cblobby.isOpen() or khy.time() < nextLook then return end
    nextLook = khy.time() + 0.25
    -- online, a joiner plays the host's match: its own lobby rows wait until it is offline again (they used to take over
    -- at the next look and load this PC's own match under the host's key: the 2-PC run on ab8748a00, match 0/109)
    if shared.cb.netSetup then
      local role, on
      if cbnet and cbnet.state then role, on = cbnet.state() end
      if on and role == "client" then return end
    end
    local s = fromLobby()
    local rolls = cblobby.rerolls and cblobby.rerolls() or 0
    local rolled = rolls ~= (shared.cb.mapRolls or 0)
    shared.cb.mapRolls = rolls
    if s.map == "random" and (rolled or (input and input.pressed and input.pressed("cb_lobby_reroll"))) then
      s.seed = newSeed()
      print("setup: the Random map rolled again, seed " .. s.seed)
    end
    if not same(s, shared.cb.setup) then
      -- Rows the running scripts take as they are (Kees 2026-12-06 n89: "changing any value ... reloads the character, a
      -- T pose"): Game, Crate drops, Win when, Time limit change at once (hook CbSetupLive: rules.lua, crates.lua,
      -- hud.lua). Only the map, the enemies, the colours and the Random seed build the field again.
      local live, changed, colours = true, {}, false
      for k, v in pairs(s) do
        if shared.cb.setup[k] ~= v then
          changed[#changed + 1] = k .. " " .. tostring(shared.cb.setup[k]) .. " -> " .. tostring(v)
          if k == "colours" then colours = true
          elseif not LIVE_KEYS[k] then live = false end
        end
      end
      table.sort(changed)
      shared.cb.setup = s
      -- the menu scene builds no match: a row only changes what Start will build (the room's people take colours at once)
      if menu then
        print("setup: lobby row changed (" .. table.concat(changed, ", ") .. "); the match is built after Start")
        if colours then hook.Run("CbColoursPicked") end
        return
      end
      -- A colour pick (Kees 2026-12-09 n143: "everytime i change color the character tposes"): the match loaded again
      -- on every click to repaint the bases. Now the room's people take the colour at once (lobby_room.lua) and the
      -- field is painted once, after Start, when the walk out of the room ends (below); nothing loads while picking.
      if colours and live then
        shared.cb.coloursPending = true
        print("setup: colours picked (" .. table.concat(changed, ", ") .. "); the field takes them after Start")
        hook.Run("CbColoursPicked")
        if #changed > 1 then hook.Run("CbSetupLive", s) end
      elseif live then
        print("setup: lobby row changed, applied without a reload (" .. table.concat(changed, ", ") .. ")")
        hook.Run("CbSetupLive", s)
      else
        shared.cb.coloursPending = nil -- (this load paints them)
        shared.cb.reopenLobby = true -- (it stays open; the room is shown again after the reload)
        print("setup: lobby row changed, the match loads again with it (" .. table.concat(changed, ", ") .. ")")
        cb.restart()
      end
    end
  end)
  return
end

-- ---------------------------------------------------------------- first start
local skip = khy.option and (khy.option("setup") == "0" or khy.option("proof") or khy.option("hudproof"))
if skip and not shared.cb.setup then
  shared.cb.setup = {}
  for k, v in pairs(DEFAULT) do shared.cb.setup[k] = v end
end
if shared.cb.setup then
  local s = shared.cb.setup
  print(string.format("setup: playing %s, %d bases, %d player(s), %d CPU, crates %s, win at %d%%, time %s",
    s.mode, s.bases, s.players, s.cpus, s.crate_preset, s.win_pct, s.time_limit_min > 0 and (s.time_limit_min .. " min") or "none"))
else
  print("setup: no match chosen yet, the main menu opens (then the match options)")
  wantHome = true
end
