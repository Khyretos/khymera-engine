-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- hud.lua: the HUD and the win screen (docs/SPEC.md section 3, rows 4 and 14).
-- Top: both bases' demolition gauges and the match time.
-- Bottom left: what you carry (a crate, or the item and its rounds left),
-- your health, the slap charge and the spawn protection countdown (MVP 1.8 and 1.10).
-- The win screen opens on the MatchOver hook (rules.lua); "Play again" or
-- Enter / A starts a new match (cb.restart).

local match = assert(cb.data("match"))
local WIN = match.win_demolish_pct or 90

local hud = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  div { display: block; }
  #top { position: absolute; top: 14dp; left: 50%; margin-left: -260dp; width: 520dp; }
  .team { width: 240dp; float: left; margin: 0 10dp; font-size: 18dp; }
  .bar { height: 14dp; background-color: #00000080; border-radius: 7dp; margin-top: 4dp; }
  .fill { height: 14dp; border-radius: 7dp; width: 0%; }
  #redfill { background-color: #e0463c; }
  #bluefill { background-color: #3f6fe0; }
  #greenfill { background-color: #3fb04c; }
  #yellowfill { background-color: #e6cc33; }
  #clock { clear: both; text-align: center; font-size: 16dp; color: #d8d4cc; padding-top: 6dp; }
  #win { display: none; position: absolute; top: 30%; left: 50%; margin-left: -260dp; width: 520dp; padding: 26dp;
         background-color: #141a24ee; border-radius: 16dp; text-align: center; }
  #wintitle { font-size: 40dp; font-weight: bold; }
  #winline { font-size: 20dp; color: #c9cbd2; margin: 10dp 0 20dp 0; }
  #again { display: inline-block; padding: 10dp 26dp; background-color: #ffcc44; color: #1a1a1a; border-radius: 10dp; font-size: 22dp; }
  #again:hover { background-color: #ffe08a; }
  .me { position: absolute; bottom: 28dp; width: 320dp; font-size: 18dp; }
  #me1 { left: 28dp; }
  #me2 { left: 51%; display: none; }
  .hand { padding: 8dp 12dp; background-color: #10141ec0; border-radius: 9dp; }
  .health { margin-top: 6dp; font-size: 16dp; color: #e8e4dc; }
  .protect { display: none; margin-top: 8dp; padding: 6dp 12dp; background-color: #2d6a3cd0; border-radius: 9dp; }
  .slapbar { height: 8dp; margin-top: 8dp; background-color: #00000080; border-radius: 4dp; }
  .slapbar { position: relative; }
  .slapfill { height: 8dp; width: 0%; background-color: #ffcc44; border-radius: 4dp; }
  .sweet { position: absolute; top: -2dp; height: 12dp; border-width: 2dp; border-color: #7cf08a; border-radius: 4dp; }
  .slots { margin-bottom: 8dp; }
  .slot { display: inline-block; position: relative; width: 76dp; height: 76dp; margin-right: 8dp; background-color: #10141ec0;
          border-radius: 9dp; border-width: 2dp; border-color: #00000000; font-size: 13dp; }
  .slotname { position: absolute; left: 6dp; top: 3dp; font-size: 10dp; color: #9aa3b8; }
  .pic { position: absolute; left: 4dp; top: 4dp; width: 68dp; height: 68dp; text-align: center; background-color: #ffffff1c; border-radius: 34dp; }
  .pic img { width: 68dp; height: 68dp; }
  .pic .word { display: block; padding-top: 26dp; }
  .pic .none { display: block; padding-top: 28dp; color: #6c7488; font-size: 11dp; }
  .count { position: absolute; right: 6dp; bottom: 2dp; font-size: 14dp; font-weight: bold; }
  .hurt { display: none; position: absolute; top: 0; height: 100%; box-sizing: border-box; border-width: 26dp; border-color: #ff2a2a00; }
  #hurt1 { left: 0; width: 100%; }
  #hurt2 { left: 50%; width: 50%; }
</style></head>
<body>
  <div class="hurt" id="hurt1"></div><div class="hurt" id="hurt2"></div>
  <div id="top">
    <div class="team"><div id="redtext">Red base 0%</div><div class="bar"><div class="fill" id="redfill"></div></div></div>
    <div class="team"><div id="bluetext">Blue base 0%</div><div class="bar"><div class="fill" id="bluefill"></div></div></div>
    <div class="team" id="greenteam" style="display: none;"><div id="greentext">Green base 0%</div><div class="bar"><div class="fill" id="greenfill"></div></div></div>
    <div class="team" id="yellowteam" style="display: none;"><div id="yellowtext">Yellow base 0%</div><div class="bar"><div class="fill" id="yellowfill"></div></div></div>
    <div id="clock"></div>
  </div>
  <div class="me" id="me1"><div class="slots"><div class="slot" id="weap1"><div class="pic" id="weappic1"></div><div class="slotname">WEAPON</div><div class="count" id="weapcount1"></div></div><div class="slot" id="tool1"><div class="pic" id="toolpic1"></div><div class="slotname">TOOL</div><div class="count" id="toolcount1"></div></div></div><div class="hand" id="hand1">Hands free</div><div class="health" id="health1">Health 100</div><div class="slapbar"><div class="sweet" id="sweet1"></div><div class="slapfill" id="slapfill1"></div></div><div class="protect" id="protect1"></div></div>
  <div class="me" id="me2"><div class="slots"><div class="slot" id="weap2"><div class="pic" id="weappic2"></div><div class="slotname">WEAPON</div><div class="count" id="weapcount2"></div></div><div class="slot" id="tool2"><div class="pic" id="toolpic2"></div><div class="slotname">TOOL</div><div class="count" id="toolcount2"></div></div></div><div class="hand" id="hand2">Hands free</div><div class="health" id="health2">Health 100</div><div class="slapbar"><div class="sweet" id="sweet2"></div><div class="slapfill" id="slapfill2"></div></div><div class="protect" id="protect2"></div></div>
  <div id="win"><div id="wintitle"></div><div id="winline"></div><div id="again">Play again</div></div>
</body>
</rml>]])

-- The engine's crosshair: its look (cross or dot, pixels wide, thickness) is the player's, in
-- Settings > Controls > CROSSHAIR (Kees 2026-11-24). Shared with Kreative Destruction.
if ui.crosshair then ui.crosshair(true) end
-- Proof switch: KKE_OPTION_VIEW=first (KKE_OPTION_PITCH=-60 looks down) starts in first person.
if kke.option("view") and player.view then player.view(kke.option("view"), tonumber(kke.option("pitch") or "")) end

-- The title or pause menu (engine hook "Menu") and the lobby (G153) cover the match: the HUD hides while
-- either is up and comes back when both are gone.
local menuOpen, lobbyOpen = false, false
-- The walk out of the lobby room (scripts/lobby_room.lua) is still the lobby: it ends with CbLobbyWalkedOut.
local function showHud()
  local on = not menuOpen and not lobbyOpen
  ui.show(hud, on)
  if ui.crosshair then ui.crosshair(on) end
end
hook.Add("Menu", "cb.hud", function(open) menuOpen = open and true or false; showHud() end)
hook.Add("CbLobbyOpen", "cb.hud", function() lobbyOpen = true; showHud() end)
hook.Add("CbLobbyWalkedOut", "cb.hud", function() lobbyOpen = false; showHud() end)

local function pct(v) return math.floor(v * 100 + 0.5) end

-- One meter per base the level has (G154: up to four teams, red, blue, green, yellow).
local function title(team) return team:sub(1, 1):upper() .. team:sub(2) end
local TEAMS = (shared.cb and shared.cb.teams) or { "red", "blue" }
for _, team in ipairs({ "green", "yellow" }) do
  local here = false
  for _, t in ipairs(TEAMS) do here = here or t == team end
  ui.property(hud, team .. "team", "display", here and "block" or "none")
end
local shown, shownSec = {}, nil
hook.Add("Think", "cb.hud", function()
  local d = shared.cb and shared.cb.demolished
  if not d then return end
  for _, team in ipairs(TEAMS) do
    local p = pct(d[team] or 0)
    if p ~= shown[team] then
      shown[team] = p
      ui.text(hud, team .. "text", string.format("%s base %d%% demolished", title(team), p))
      ui.property(hud, team .. "fill", "width", string.format("%d%%", math.min(100, math.floor(p * 100 / WIN))))
    end
  end
  -- the clock: only when the second it shows changes (it was a string and a UI update every frame)
  local left = shared.cb.timeLeft and shared.cb.timeLeft()
  local sec = left and math.floor(left) or -1
  if sec ~= shownSec then
    shownSec = sec
    ui.text(hud, "clock", left and string.format("%d:%02d left, %d%% wins", math.floor(left / 60), math.floor(left % 60), WIN)
      or (#TEAMS > 2 and string.format("No time limit: a base %d%% demolished is out, the last one standing wins", WIN)
          or string.format("No time limit: first base to %d%% demolished loses", WIN)))
  end
end)

-- Bottom left, only redrawn when its text changes.
local last = {}
local function set(id, text)
  if last[id] ~= text then last[id] = text; ui.text(hud, id, text) end
end
local function prop(id, name, value)
  local k = id .. "." .. name
  if last[k] ~= value then last[k] = value; ui.property(hud, id, name, value) end
end
local items = cb.data("items") or {}
-- Each item's picture (Kees 2026-11-25 22:36: icons, not text; "a snapshot of the item itself with a
-- transparent background"): the engine draws the model once into the picture cache (models.icon); until
-- it is there, or without the pack, the slot shows the item's name.
local pics, picTried = {}, {}
local function picOf(it)
  if not (it and models and models.icon) then return nil end
  local name = it.model or it.standin
  if not name then return nil end
  if pics[name] then return pics[name] end
  if (picTried[name] or 0) > kke.time() then return nil end
  local file = models.icon(name)
  if not file and it.standin and it.standin ~= name then file = models.icon(it.standin) end
  if file then pics[name] = file else picTried[name] = kke.time() + 0.3 end
  return file
end
if shared.cb then shared.cb.picOf = picOf end -- the computer menu and the wheel use the same pictures
local function rmlText(t) return (tostring(t):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end
local function rmlAttr(t) return (rmlText(t):gsub('"', "&quot;")) end
local KEYBOARD = { put = "E puts it down, hold E throws", use = "left mouse uses it, R swaps, G puts it away", slap = "F slaps", stow = "G" }
local PAD = { put = "Y puts it down, hold Y throws", use = "right trigger uses it, d-pad right swaps, LB puts it away", slap = "X slaps", stow = "LB" }
local KEYS = { p1 = KEYBOARD, p2 = PAD } -- player 2 always plays on a pad
-- Player 1's words follow the device in hand (hook InputStyle): a pad gets the pad's buttons.
hook.Add("InputStyle", "cb.hud.keys", function(style)
  KEYS.p1 = (style == "keyboard" or style == "touch") and KEYBOARD or PAD
end)
local hurtAt = {} -- when each person was last hurt: the health line flashes red
hook.Add("CbHurt", "cb.hud.hurt", function(who) hurtAt[who] = kke.time() end)
-- What changes at a person's pace (the hand line, the slots, health, protection) is
-- redrawn 10 times a second; the slap bar and the hurt edge every frame (they move).
-- (All of it every frame was about 0.11 ms of Lua a frame: the rubble thread's profile, 2026-11-26.)
local nextSlow = 0
local sweetSet = {}
hook.Add("Think", "cb.hud.me", function()
  local cbs = shared.cb
  if not (cbs and cbs.each) then return end
  local now = kke.time()
  local slow = now >= nextSlow
  if slow then nextSlow = now + 0.1 end
  if slow then prop("me2", "display", cbs.count() > 1 and "block" or "none") end
  cbs.each(function(person)
    local n, keys = person.n, KEYS[person.id] or KEYS.p1
    -- every frame: the slap charge and the hurt edge
    local charge = cbs.slapCharge and cbs.slapCharge(person.id) or 0
    if charge > 0 or last["slapfill" .. n .. ".width"] ~= "0%" then
      prop("slapfill" .. n, "width", string.format("%d%%", math.floor(charge * 100)))
      if cbs.slapSweet then prop("slapfill" .. n, "background-color", charge >= cbs.slapSweet() and "#7cf08a" or "#ffcc44") end
    end
    local hurt = hurtAt[person.id] or -10
    local since = now - hurt
    if since < 0.7 or last["hurt" .. n .. ".display"] ~= "none" then
      -- a red edge round your view that fades in 0.6 s (PC MVP12: the red health text alone was easy to miss)
      local a = since < 0.6 and math.floor(170 * (1 - since / 0.6)) or 0
      prop("hurt" .. n, "display", a > 0 and "block" or "none")
      if a > 0 then
        prop("hurt" .. n, "border-color", string.format("#ff2a2a%02x", a))
        prop("hurt" .. n, "width", cbs.count() > 1 and "50%" or "100%")
      end
      prop("health" .. n, "color", since < 0.6 and "#ff5544" or "#e8e4dc")
    end
    -- the sweet spot (slap.lua): a green band on the bar, set once
    if cbs.slapSweet and not sweetSet[n] then
      sweetSet[n] = true
      local lo, hi = cbs.slapSweet()
      prop("sweet" .. n, "left", string.format("%d%%", math.floor(lo * 100)))
      prop("sweet" .. n, "width", string.format("%d%%", math.floor((hi - lo) * 100)))
    end
    if not slow then return end
    local held = cbs.held and cbs.held(person.id)
    if cbs.carriedBy and cbs.carriedBy(person.id) then -- (none when crates.lua stopped: no arena)
      set("hand" .. n, "Carrying a crate (" .. keys.put .. ")" .. (held and ", " .. ((items[held.key] or {}).label or held.key) .. " put away" or ""))
    elseif held and held.stowed then
      set("hand" .. n, string.format("%s put away (%s takes it out)", (items[held.key] or {}).label or held.key, keys.stow))
    elseif held then
      local it = items[held.key] or {}
      local left = held.left and string.format(", %d left", held.left) or ""
      set("hand" .. n, string.format("%s%s (%s)", it.label or held.key, left, keys.use))
    else
      set("hand" .. n, "Hands free (" .. keys.slap .. ")")
    end
    -- the two slots (D38): what is in each, the one in your hand outlined
    local slots = cbs.slots and cbs.slots(person.id) or {}
    for _, slot in ipairs({ "weap", "tool" }) do
      local rec = slots[slot == "weap" and "weapon" or "tool"]
      local it = rec and items[rec.key] or nil
      local file = picOf(it)
      local inner = not it and '<span class="none">empty</span>'
        or file and string.format('<img src="%s"/>', rmlAttr(file))
        or '<span class="word">' .. rmlText(it.label) .. '</span>'
      local k = slot .. "pic" .. n
      if last[k] ~= inner then last[k] = inner; ui.rml(hud, k, inner) end
      set(slot .. "count" .. n, rec and rec.left and rec.left > 1 and string.format("x%d", rec.left) or "")
      local active = rec and slots.active == rec.slot and not slots.stowed
      prop(slot .. n, "border-color", active and "#ffcc44" or "#00000000")
    end
    if cbs.health then
      local h = math.ceil(cbs.health(person.id))
      if last["hp" .. n] ~= h then last["hp" .. n] = h; set("health" .. n, string.format("Health %d", h)) end
    end
    local p = cbs.protectedFor and cbs.protectedFor(person.id) or 0
    if p > 0 then
      prop("protect" .. n, "display", "block")
      set("protect" .. n, string.format("Spawn protection %d s (attacking ends it)", math.ceil(p)))
    else
      prop("protect" .. n, "display", "none")
    end
  end)
end)

input.define("cb_again", "Play again (win screen)", "Return", "a")
local over = false
hook.Add("MatchOver", "cb.hud.win", function(winner, loser)
  over = true
  ui.text(hud, "wintitle", title(winner) .. " wins!")
  ui.text(hud, "winline", string.format("The %s base is %d%% demolished.", loser, pct(shared.cb.demolished[loser])))
  ui.property(hud, "win", "display", "block")
end)
ui.onClick(hud, "again", function() cb.restart() end)
hook.Add("Think", "cb.hud.again", function()
  if over and input.pressed("cb_again") then cb.restart() end
end)
