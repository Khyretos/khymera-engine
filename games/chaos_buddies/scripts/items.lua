-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- items.lua: the computers, item pickups and using the items (docs/SPEC.md
-- section 3 rows 8 and 9, section 4; design/04 "The computer", design/05).
--
-- At your team's computer, E (pad Y, the phone's Interact) opens the menu. A double click, 1 to 9, or the arrows and
-- Enter (pad: D-pad or stick picks, A buys, B closes; phone: tap picks, Interact buys) order an item when the crates on your pad pay for it
-- (costs in data/items.json); an item you can't pay for is greyed out and
-- says how many crates are missing. The crates go and the item lies on the
-- pad: walk up and press E to take it (anyone can: steal it!). Left mouse
-- (pad right trigger) uses it. One item at a time: taking a new one drops
-- the old. Every player has their own menu, item and C4 (scripts/_people.lua).
--
-- Explosions tell the other scripts with hook "CbBlast" (pos, radius,
-- push m/s, person damage, who), so bodies and crates get thrown.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

-- G698 log: this file's documents ask for Black Ops One, and Versus loaded it only on its first update (after the scripts built
-- their documents: 'not loaded', Noto Sans). Load the face here first; UiModule::loadFont skips a face it has.
if ui and ui.font then pcall(ui.font, "fonts/BlackOpsOne-Regular.ttf") end
local items = assert(shared.cb.file("items"))
shared.cb = shared.cb or {}
local bases = shared.cb.bases
-- Explosion power (G580, Kees 10 Dec 22:33: matches of 5 to 10 minutes; "at least double ... that would be like 100%",
-- lowerable in the lobby's "Explosion power" row, "solely for the base"): an explosion (a charge, a grenade, a rocket:
-- boom() with no it.fx and blast_impulse >= 1e6, as boomFx tells them) breaks walls with its blast_impulse x BASE_X x
-- the row's percent. Hammer blows, shots and bodies and crates thrown about (CbBlast) stay as they are.
-- Inspector > Game settings > Explosion power
local POWER = tune.table("blastPower", {
  BASE_X = 2.0, -- x blast_impulse at 100% (today's numbers were half of what Kees wants)
  PCT = 0, -- 0: the lobby's row; else this percent (tests, the editor)
}, "Explosion power")
local function powerX()
  local pct = POWER.PCT > 0 and POWER.PCT or (shared.cb.setup and shared.cb.setup.blast_pct) or 100
  return POWER.BASE_X * pct / 100
end
shared.cb.blastPowerX = powerX -- (zz_vn1212's check)
-- Online (online.lua): a joiner's walls follow the host's, so its blasts are the host's to do.
local function blast(...)
  local to = shared.cb.wallBlast
  if to then return to(...) end
  return breakable.blast(...)
end
if not bases then
  print("items.lua: no bases yet (arena.lua failed?)")
  return
end

-- C4 is one button (Kees 9 Dec 22:30): use throws or sticks it; then the hand holds the detonator (h.detonator) and
-- the same button sets your charges off; held longer than a tap it takes the next C4 out and charges its throw
local c4Press = {} -- pid -> when use went down with the detonator in hand
local AIMED = { pistol = true, smg = true, shotgun = true, grenade = true, c4 = true, bazooka = true } -- aim zooms over the shoulder
-- (G538, Kees 10 Dec 21:51: "like with every weapon, you should be in a position of aiming"): every weapon and tool you
-- hold aims with LT too (the sledgehammer and the chain weapons lost their alt fire on 9 Dec); not the vehicles
for key, it in pairs(items) do
  if type(it) == "table" and (it.slot == "weapon" or it.slot == "tool") and it.class ~= "VEHICLE" and not it.summon and not it.cart then
    AIMED[key] = true
  end
end
shared.cb.aimable = function(key) return AIMED[key] == true end
-- menu order, keys 1 to 9 and 0 (the guns together, 2026-11-27)
local ORDER = { "sledgehammer", "pistol", "smg", "shotgun", "bazooka", "grenade", "c4", "meteor_hammer", "morning_star", "drone", "motorbike" }
-- helpers that come by parachute instead of lying on the pad (ally.lua, items.json "summon"); after the
-- 10 numbered cards: picked with up/down or a click, ordered with Enter
if items.ally then ORDER[#ORDER + 1] = "ally" end
-- the other buddy kinds (Kees 10 Dec): ninja, soldier, cyborg, superpower
for _, extra in ipairs({ "buddy_ninja", "buddy_soldier", "buddy_cyborg", "buddy_super" }) do if items[extra] then ORDER[#ORDER + 1] = extra end end
for _, extra in ipairs({ "cart_small", "cart_big", "pickup_truck" }) do if items[extra] then ORDER[#ORDER + 1] = extra end end
-- boxing gloves (G553, Kees 10 Dec): slot "hand", so they sit on the Fists tab before the fist moves
if items.gloves then ORDER[#ORDER + 1] = "gloves" end
-- The shop's pages (Kees 2026-12-09): weapons, tools (C4, grenades, the drone, the helper) and vehicles (and the carts). Each
-- panel shows one page; the cards, the picked card and the number keys count within it.
-- (Kees 9 Dec 20:47: a Fists tab first, a white line icon on each tab): the slap's moves are the fist's; items with
-- slot "hand" (the boxing gloves, G553) are listed there
-- (Kees 10 Dec: weapons, then tools, then fists, then vehicles)
-- (Kees 10 Dec: "the ally is not a tool. The ally should be another separate tab"): Buddies, before Vehicles
local TABS = { { name = "Weapons", icon = "gun" }, { name = "Tools", icon = "tool" }, { name = "Fists", icon = "hand" }, { name = "Buddies", icon = "buddy" },
  { name = "Vehicles", icon = "vehicle" } }
local function tabOf(it)
  if it.class == "VEHICLE" or it.cart then return 5 end -- (the carts stand in the world and are pushed: items_cart.lua)
  if it.summon then return 4 end
  if it.slot == "hand" then return 3 end
  if it.slot == "weapon" then return 1 end
  return 2
end
for _, key in ipairs(ORDER) do
  local t = TABS[tabOf(items[key])]
  t.keys = t.keys or {}
  t.keys[#t.keys + 1] = key
end
for _, t in ipairs(TABS) do t.keys = t.keys or {} end
local MOST = 0
for _, t in ipairs(TABS) do MOST = math.max(MOST, #t.keys) end
local tabNow = { 1, 1, 1, 1 } -- per panel (1: Weapons, the first tab; Kees 10 Dec order Weapons, Tools, Fists, Vehicles)
local function listFor(n) return TABS[tabNow[n] or 1].keys end
local function orderKey(i) return i == 10 and "0" or i > 10 and "" or tostring(i) end
-- Keyboard: arrows pick, Enter or 1 to 9 and 0 order, E closes. Pad: the D-pad or the left stick picks, Y (the use
-- button) buys, B closes. Mouse and touch: a click or tap picks a card, a double click or tap buys it. Buying keeps the
-- menu open and says what you got, with a sound (Kees 2026-12-08). While it is open the pad drives only the menu: you
-- don't walk, jump or vault.

-- The Synty model for an item (data/items.json "model"); said once in the
-- log when it isn't installed, and the coloured stand-in is used.
local loaded, missing = {}, {}
local function model(name)
  if not name or not models then return nil end
  if loaded[name] == nil then
    loaded[name] = models.load(name) or false
    if not loaded[name] and not missing[name] then
      missing[name] = true
      print("items.lua: model " .. name .. " is not installed (run tools/gather_assets for chaos_buddies); a stand-in shows")
    end
  end
  return loaded[name] or nil
end

-- What each person has (the slots, D38, below) and the pickups on the ground.
-- Kept in shared, so saving this script while the game runs (it reloads) does not empty everyone's
-- slots while the body still holds the item (Kees 2026-11-27: the hammer on the back, not in the bar).
-- A new match (cb.restart) starts clean (G585, Kees 10 Dec 22:46: "I spawned in with the last weapon I had from last match"):
-- the slots are kept only across this script's own reload, and the hands let go at the first tick (clearHands).
local MATCH = cb and cb.match and cb.match() or 0
local clearHands = false
if shared.cb.itemMatch ~= MATCH then
  clearHands = shared.cb.itemMatch ~= nil
  shared.cb.itemBag, shared.cb.itemHeld, shared.cb.itemMatch = {}, {}, MATCH
end
shared.cb.itemBag = shared.cb.itemBag or {}
shared.cb.itemHeld = shared.cb.itemHeld or {}
local bag = shared.cb.itemBag   -- person id -> {weapon = rec, tool = rec, active = "weapon" | "tool", stowed}
local held = shared.cb.itemHeld -- person id -> the record in hand: {key, left, next, slot}
local placePickupAt -- an item lying on the ground (pickups, below)

-- ---------------------------------------------------------------- spots
-- A place you press E at: a computer, an item on a pad. Player 1 gets an
-- engine button (its prompt shows); player 2's E is checked here.
local spots = {}
-- Player 1's engine buttons are made and removed in this script's own Think (below): a button belongs
-- to the script whose hook placed it, and a spot can come and go from another script's hook (the rival
-- taking an item, a friend's hit online delivering an order). A team's spot has its button on only for
-- player 1's team (online, a joiner's player 1 plays blue).
local function makeButton(spot)
  -- (a computer's press is handled in the menu's Think, from "interact": the
  -- engine button never saw the pad's Y, PC MVP26 "menu by pad" FAIL)
  spot.button = button.add { pos = spot.pos, label = spot.label, reach = spot.reach,
    press = function() if not spot.computer then spot.use(shared.cb.people.p1) end end }
  -- its shape for the white outline while its prompt shows (outline.lua): spot.shape() -> centre, half, yaw
  if spot.shape then
    if callout and button.prompt then button.prompt(spot.button, false) end -- the pickup callout says it
    shared.cb.outlineShapes = shared.cb.outlineShapes or {}
    shared.cb.outlineShapes[spot.button] = spot.shape
  end
end
local function addSpot(spot)
  spots[#spots + 1] = spot
  return spot
end
local deadButtons = {}
local function removeSpot(spot)
  for i, s in ipairs(spots) do
    if s == spot then table.remove(spots, i) break end
  end
  if spot.button then
    if shared.cb.outlineShapes then shared.cb.outlineShapes[spot.button] = nil end
    deadButtons[#deadButtons + 1] = spot.button
    spot.button = nil
  end
end
local touchNow = input.style and input.style() == "touch"
hook.Add("InputStyle", "cb.items.touch", function(style) touchNow = style == "touch" end)
local function updateButtons()
  if not button then return end
  local dead = deadButtons
  deadButtons = {}
  for _, id in ipairs(dead) do button.remove(id) end
  local p1 = shared.cb.people.p1
  for _, spot in ipairs(spots) do
    if not spot.button then makeButton(spot); spot.on = true end
    -- (a phone has no tappable "Use" on the computer: Interact, over Jump, opens it; Kees 2026-12-08)
    local want = (not spot.team or (p1 ~= nil and spot.team == p1.team)) and not spot.hidden and not (spot.computer and touchNow)
    if spot.on ~= want and button.enabled then button.enabled(spot.button, want); spot.on = want end
  end
end
hook.Add("Think", "cb.items.buttons", updateButtons)
-- What you would use: the item you look at wins over the nearest one (G582, Kees 10 Dec 22:37). Player 1's engine prompt
-- weighs the camera's look by LOOK_M metres (player.interactLook); player 2's spot here the same way, from their eye.
local LOOK_M = tune.number("items.lookWeight", 2.5, 0, 6, "Pick-up: looking at it counts (m)",
  "Choosing what you would pick up: an item straight where you look counts as this many metres nearer than one beside you")
if player and player.interactLook then player.interactLook(LOOK_M) end
local function spotNear(person)
  local here = person.pos()
  local _, look = person.eye()
  look = look and Vec(look.x, 0, look.z)
  local best, bestScore
  for _, s in ipairs(spots) do
    local d = (s.pos - here):length()
    if d <= s.reach and (not s.team or s.team == person.team) then
      local to = Vec(s.pos.x - here.x, 0, s.pos.z - here.z)
      local looked = (look and look:length() > 1e-3 and to:length() > 1e-3) and (1 - to:normalized():dot(look:normalized())) or 0
      local score = d + LOOK_M * looked
      if not bestScore or score < bestScore then best, bestScore = s, score end
    end
  end
  return best
end
shared.cb.nearSpot = spotNear

-- ---------------------------------------------------------------- menus
-- The computer's screen (Kees 2026-12-08, phone: "occupy the screen like the main menu", "the styling of the game", text
-- that fits): it covers the view as the title menu does (in split screen each player's own half), in the game's one
-- menu look (the yellow one, data/menu.rcss; Kees 2026-12-09 dropped the other room looks). On a phone held upright
-- it stops above the stick and the buttons, so Interact (over Jump) buys the picked card.
local menu = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f4f4; }
  div { display: block; }
  .panel { display: none; position: absolute; top: 0; bottom: 0; left: 0; right: 0; background-color: #0b0b0bd0; }
  /* split screen (G517, up to 4): each panel covers its player's own view (placePanels sets left/top/right/bottom) */
  .sheet { position: absolute; top: 4%; height: 84%; left: 50%; width: 1000dp; margin-left: -500dp; padding: 14dp 22dp;
           background-color: #141414f2; border-top: 8dp #f4c430; overflow: hidden; }
  body.split .sheet { left: 3%; width: 88%; margin-left: 0; }
  .head { display: block; height: 52dp; }
  .title { float: left; font-family: Black Ops One; font-size: 36dp; line-height: 46dp; color: #f4c430; font-effect: shadow(3dp 3dp #000000); }
  .close { float: right; font-family: Black Ops One; font-size: 20dp; color: #1b1b1b; background-color: #f4c430; padding: 8dp 16dp; margin-top: 4dp; }
  .close:hover { background-color: #ffe07a; }
  /* the button bar along the sheet's bottom (Kees 2026-12-09: "at the bottom of the interface ... you see the button buy
     or close ... use glyphs"): each button is the action's own glyph for the device in hand and its word, and a click or
     a tap on it does it too */
  .sheet { padding-bottom: 74dp; }
  .bar { position: absolute; left: 22dp; right: 22dp; bottom: 12dp; height: 50dp; }
  .btn { float: right; margin-left: 12dp; padding: 6dp 16dp; font-family: Black Ops One; font-size: 20dp; line-height: 36dp;
         color: #1b1b1b; background-color: #f4c430; }
  .btn:hover { background-color: #ffe07a; }
  .btn img { height: 30dp; width: auto; vertical-align: middle; margin-right: 6dp; }
  .pad { clear: both; font-family: Black Ops One; font-size: 19dp; color: #1b1b1b; background-color: #f4c430; padding: 2dp 10dp; display: inline-block; }
  .how { font-size: 15dp; color: #d0d0d0; margin: 6dp 0 10dp 0; }
  .cards { display: block; overflow: hidden; }
  .card { float: left; box-sizing: border-box; width: 49.25%; height: 96dp; padding: 6dp 10dp 6dp 6dp; margin: 0 1.5% 7dp 0;
          background-color: #2a2a2a; border-left: 6dp #f4c430; font-size: 18dp; position: relative; }
  .card.right { margin-right: 0; }
  .ipic { position: absolute; left: 6dp; top: 6dp; width: 76dp; height: 76dp; background-color: #9a9a9a; }
  .ipic img { width: 76dp; height: 76dp; }
  .ipic .ti { display: block; width: 76dp; height: 76dp; line-height: 76dp; text-align: center; font-family: tabler-icons;
              font-size: 52dp; color: #ffffff; font-effect: outline(2dp #1c1424); } /* a line icon where no picture is (the buddy) */
  .itext { margin-left: 86dp; }
  .name { font-family: Black Ops One; font-size: 19dp; }
  .key { color: #f4c430; }
  .cls { font-size: 13dp; color: #f4c430; margin-left: 6dp; }
  /* at most two lines, so the words end above the price in the bottom right (PC check 10 Dec: the Superpower buddy's
     and the carts' words ran on under the price); the full words show in the info line */
  .about { font-size: 14dp; line-height: 16dp; max-height: 32dp; overflow: hidden; color: #d6d6d6; }
  /* the price (Kees 2026-12-09: "on the bottom right, you just put like the number and the crate icon"): no words */
  .cost { position: absolute; right: 8dp; bottom: 4dp; font-family: Black Ops One; font-size: 22dp; line-height: 30dp; color: #f4f4f4; }
  .cost img { width: 30dp; height: 30dp; vertical-align: middle; margin-left: 4dp; }
  .cost .box { display: inline-block; width: 22dp; height: 22dp; margin-left: 4dp; background-color: #b5793a; border: 2dp #6b4421; }
  .cost .part { margin-left: 8dp; }
  /* the tabs (Kees 2026-12-09: "a page of weapons ... a page of tools ... a page of vehicles"): LB / RB on a pad, Q / R
     on keys, a click or a tap */
  .tabs { clear: both; height: 44dp; margin: 4dp 0 6dp 0; }
  .tab { float: left; font-family: Black Ops One; font-size: 19dp; line-height: 34dp; padding: 2dp 18dp; margin-right: 6dp;
         color: #f4c430; background-color: #2a2a2a; }
  .tab.on { color: #1b1b1b; background-color: #f4c430; }
  .tabico { display: inline-block; width: 26dp; height: 26dp; vertical-align: middle; margin-right: 6dp; }
  .tab .ti { display: block; width: 26dp; height: 26dp; line-height: 26dp; text-align: center; font-family: tabler-icons;
             font-size: 20dp; color: #ffffff; }
  .tab.on .ti { color: #1b1b1b; }
  .gunico { display: block; position: relative; width: 26dp; height: 26dp; }
  .gunico .gb { position: absolute; left: 4dp; top: 7dp; width: 15dp; height: 4dp; border-width: 2dp; border-color: #ffffff; border-radius: 1dp; }
  .gunico .gg { position: absolute; left: 5dp; top: 11dp; width: 4dp; height: 7dp; border-width: 2dp; border-color: #ffffff; transform: rotate(14deg); }
  .gunico .gt { position: absolute; left: 11dp; top: 12dp; width: 3dp; height: 3dp; border-width: 0dp 2dp 2dp 2dp; border-color: #ffffff; }
  .tab.on .gunico .gb, .tab.on .gunico .gg, .tab.on .gunico .gt { border-color: #1b1b1b; }
  .tabkey { float: left; line-height: 40dp; margin-right: 6dp; }
  .tabkey img { height: 40dp; width: auto; vertical-align: middle; } /* (Kees 9 Dec 20:47: bigger LB / RB) */
  .card.off { color: #8a8a8a; background-color: #1d1d1d; border-left-color: #6a5a20; }
  .card.off .ipic { opacity: 0.45; }
  .card.off .about { color: #707070; }
  .card.off .cost { color: #8a8a8a; }
  .card:hover { background-color: #3a3a3a; }
  .card.sel, .card.sel:hover { color: #1b1b1b; background-color: #f4c430; border-left-color: #1b1b1b; }
  .card.sel .key, .card.sel .cls, .card.sel .about, .card.sel .cost { color: #1b1b1b; }
  /* (Kees 9 Dec 20:03 "when I pressed buy ... the font changed": the buy notice asked for a bold Noto Sans, which is not
     loaded, so another face stood in) the notice and the info line in the shop's own face, no bold */
  .info { display: none; font-family: Black Ops One; }
  .got { font-size: 18dp; color: #9be59b; font-family: Black Ops One; min-height: 24dp; margin: 2dp 0 4dp 0; }
  .got.bad { color: #e08a7a; }
  /* a phone held upright: the sheet takes the width, starts under the FPS box and stops above the stick and the buttons;
     the picture shrinks and the words flow round it, so names, what it does and the price all show (n126: cut off). The
     hint and the buy notice sit above the cards and the cards share what room is left (n130 phone: a fixed card height
     pushed the notice off the sheet's bottom, so no notice showed) */
  @media (orientation: portrait) {
    /* the sheet is the one thing on screen: no separate dim box round it (Kees 9 Dec: the grey box and the sheet sat
       apart, one off centre), centred, a full outline in the room's colour */
    .panel { bottom: 32%; background-color: transparent; }
    .sheet, body.split .sheet { top: 10%; height: 88%; left: 3%; width: 94%; margin-left: 0; padding: 10dp 10dp;
                                box-sizing: border-box; border-width: 3dp; border-color: #f4c430; border-radius: 6dp; }
        .title { font-size: 26dp; line-height: 38dp; }
    .close { font-size: 17dp; padding: 6dp 12dp; margin-top: 2dp; }
    .head { height: 40dp; padding-right: 56dp; } /* (Close clear of the pause button; the sheet starts under the FPS box) */
    .how { display: none; }
    .pad { font-size: 16dp; margin-bottom: 6dp; }
    .cards { position: absolute; top: 214dp; bottom: 66dp; left: 3%; width: 94%; }
    .bar { left: 3%; right: 3%; bottom: 8dp; height: 52dp; }
    .btn { font-size: 19dp; padding: 6dp 22dp; }
    .card { height: 15.6%; padding: 4dp 6dp; margin-bottom: 1.2%; overflow: hidden; }
    .ipic { position: static; float: left; width: 50dp; height: 50dp; margin: 0 6dp 2dp 0; }
    .ipic img { width: 50dp; height: 50dp; }
    .ipic .ti { width: 50dp; height: 50dp; line-height: 50dp; font-size: 34dp; }
    .itext { margin-left: 0; }
    .name { font-size: 20dp; }
    .cls { display: none; }
    .about { display: none; }
    .cost { font-size: 18dp; }
    .tab { font-size: 16dp; padding: 2dp 10dp; }
    .info { display: block; font-size: 17dp; min-height: 46dp; margin: 0 0 2dp 0; }
    .got { font-size: 17dp; min-height: 40dp; }
  }
</style></head>
<body id="shopbody" class="site">
]] .. (function()
  local out = {}
  for n = 1, 4 do
    out[#out + 1] = string.format([[<div class="panel" id="panel%d"><div class="sheet"><div class="head"><div class="title" id="title%d">Computer</div></div>
<div class="pad" id="pad%d"></div><div class="how" id="how%d"></div><div class="got" id="got%d"></div><div class="info" id="info%d"></div>
<div class="tabs" id="tabs%d"></div>
<div class="cards" id="cards%d"></div>
<div class="bar" id="bar%d"></div></div></div>]], n, n, n, n, n, n, n, n, n)
  end
  return table.concat(out, "\n")
end)() .. [[
</body>
</rml>]])

-- The bar's buttons follow the device in hand (hook InputStyle): the action's glyph and its word (input.promptText), no
-- written instructions (Kees 2026-12-09: "do not use letters to indicate how to buy something ... use glyphs"). A pad buys
-- with A and closes with Y (the same button that opened it); keys buy with Enter and close with E; a touch screen gets
-- plain Buy and Close buttons to tap. Mouse: a click on the button, or a double-click on the card.
local BAR = {
  keyboard = { buy = "{cb_menu_buy} Buy", close = "{interact} Close" },
  pad = { buy = "{cb_menu_buy} Buy", close = "{cb_menu_close} Close" },
}
local regBar -- (set where order() and setOpen() are known): the clicks on the freshly made buttons
local barDrawn = {}
local function barFor(n, style)
  local b = BAR[style == "keyboard" and "keyboard" or "pad"]
  local gb, gc = "", ""
  if style ~= "touch" and input.promptText then
    -- (pcall: a game started with one local player has no player 2 yet, and input.* raise on a missing player)
    local okB, buy = pcall(input.promptText, b.buy:match("^%b{}"), n)
    local okC, close = pcall(input.promptText, b.close:match("^%b{}"), n)
    gb, gc = okB and buy or "", okC and close or ""
  end
  -- made like the tabs are (ui.rml): words put into a button made in the page itself never showed
  local text = string.format('<div class="btn" id="close%d" data-khy-tap="1">%s%s</div><div class="btn" id="buy%d" data-khy-tap="1">%s%s</div>',
    n, gc, "Close", n, gb, "Buy")
  if barDrawn[n] ~= text then barDrawn[n] = text; ui.rml(menu, "bar" .. n, text); if regBar then regBar(n) end end
end
local function hintFor(style)
  barFor(1, style)
  local ok2, style2 = pcall(input.style, 2)
  barFor(2, ok2 and style2 or "pad") -- (player 2 is on a pad)
end
hook.Add("InputStyle", "cb.items.hint", hintFor)
-- (first drawn below the input.define lines: drawn here, cb_menu_buy was not an action yet and showed as its name)
local open = {} -- person id -> true while their menu is open
local openedAt = {} -- person id -> when it opened (the opening E is not also a closing one)
local computerSpot = {} -- team -> its computer's spot

local picked = {} -- person id -> the card picked (pad up/down, or a click)
local drawn = {}  -- panel -> the cards' text last written (rewritten only when it changes: a rewrite
                  -- between mouse down and up lost the click)
local CRATE_ICON = { model = (shared.cb.file("crates") or {}).model or "POLYGON_Construction/SM_Prop_Crate_01" }
-- the crate tiers by the colour players see (Kees 10 Dec: "a blue crate or a purple crate or a gold crate")
local TIER_WORD = { rare = "blue", epic = "purple", legendary = "gold" }
local TIER_HEX = { rare = "#4f8dff", epic = "#b552ff", legendary = "#ffc93a" }
-- The price as its recipe (Kees 10 Dec 16:49: "you need one blue, one normal ... with the icons, not with colour
-- thingies"): per crate colour the count and the crate's own picture in that colour, e.g. "1 [blue crate] 2 [crate]"
-- (a box in that colour until the picture is drawn).
local function priceOf(it)
  local file = shared.cb.picOf and shared.cb.picOf(CRATE_ICON)
  local src = file and (file:gsub("&", "&amp;"):gsub('"', "&quot;"))
  local out = {}
  for _, part in ipairs(shared.cb.recipeOf and shared.cb.recipeOf(it) or { { tier = "regular", n = it.cost or 0 } }) do
    local hex = TIER_HEX[part.tier]
    local icon
    if src then icon = string.format('<img src="%s"%s/>', src, hex and string.format(' style="image-color: %s;"', hex) or "")
    else icon = string.format('<span class="box"%s></span>', hex and string.format(' style="background-color: %s;"', hex) or "") end
    out[#out + 1] = string.format('<span class="part">%d%s</span>', part.n, icon)
  end
  return #out > 0 and table.concat(out) or "free"
end
-- "1 blue + 2 crates" for the messages
local function recipeWords(it)
  local out = {}
  for _, part in ipairs(shared.cb.recipeOf and shared.cb.recipeOf(it) or { { tier = "regular", n = it.cost or 0 } }) do
    local w = TIER_WORD[part.tier]
    out[#out + 1] = w and string.format("%d %s", part.n, w) or string.format("%d crate%s", part.n, part.n == 1 and "" or "s")
  end
  return table.concat(out, " + ")
end
local tabsDrawn = {}
local regTabs -- (set where drawMenu is known): a click on a tab, put on its freshly drawn element
local function drawTabs(n)
  local parts = {}
  local okP, prev = pcall(input.promptText, "{cb_menu_tab_prev}", n)
  local okN, nxt = pcall(input.promptText, "{cb_menu_tab_next}", n)
  if okP and prev and prev ~= "" then parts[#parts + 1] = '<div class="tabkey">' .. prev .. '</div>' end
  for k, t in ipairs(TABS) do
    local ico = shared.cb.lineIcon and shared.cb.lineIcon(t.icon) or ""
    parts[#parts + 1] = string.format('<div class="tab%s" id="tab%d_%d" data-khy-tap="1"><span class="tabico">%s</span>%s</div>', k == tabNow[n] and " on" or "", n, k, ico, t.name)
  end
  if okN and nxt and nxt ~= "" then parts[#parts + 1] = '<div class="tabkey">' .. nxt .. '</div>' end
  local text = table.concat(parts)
  if tabsDrawn[n] ~= text then tabsDrawn[n] = text; ui.rml(menu, "tabs" .. n, text); if regTabs then regTabs(n) end end
end
-- The slaps (all free, always in your hands): shown in the Fists tab. A move's picture is its model's (models.icon).
local GLOVE = "POLYGON_Prototype/SM_Prop_BoxingGlove_01"
local FIST_MOVES = {
  { label = "Slap", model = GLOVE, about = "Tap use with empty hands: a quick shove. A slapped carrier drops their crate." },
  { label = "Charged slap", model = GLOVE, about = "Hold use, let go in the white sweet spot of the ring: knocks them out and they drop what they hold." },
  { label = "Air slap", model = GLOVE, about = "Slap while in the air: double damage and a knock-out." },
  { label = "Slide slap", model = GLOVE, about = "Sprint, crouch to slide, slap: knocks out, pushes 1.5x along the slide, reaches further." },
  { label = "Slide-jump slap", model = GLOVE, about = "Jump out of a slide and slap in the air: an air slap that pushes twice as far." },
  { label = "Rocket slap", model = GLOVE, about = "Run, hold use and let go: you dash forward and the slap lands at the end, a knock-out." },
  { label = "Dunk slap", model = GLOVE, about = "Charge a jump (hold jump), then a charged slap in the air: you slam the ground and throw everyone round you." },
}
-- the player at panel n (their team's buddies and crates)
local function person0(n) return (shared.cb.people and shared.cb.people["p" .. n]) or { team = "red" } end
local function drawCards(n, have, sel)
  local rows = {}
  local picOf = shared.cb.picOf
  drawTabs(n)
  for i, key in ipairs(listFor(n)) do
    local it = items[key]
    local short = (shared.cb.canPay and not shared.cb.canPay(person0(n).team, it)) and 1 or (shared.cb.canPay and 0 or it.cost - have)
    -- the item's own picture (hud.lua's models.icon cache); nothing while it is drawn
    local file = picOf and picOf(it)
    -- a buddy: that kind's portrait in your team's paint (ally_hud.lua), never the model file's T-pose (Kees 10 Dec);
    -- nothing until it is drawn
    if it.summon then file = shared.cb.buddyPortrait and shared.cb.buddyPortrait(person0(n).team, it.summon) or nil end
    local pic = file and string.format('<img src="%s"/>', (file:gsub("&", "&amp;"):gsub('"', "&quot;"))) or ""
    -- (no number on the card, Kees 2026-12-09; the number keys still order within the page)
    rows[#rows + 1] = string.format('<div class="card%s%s%s" id="card%d_%d" data-khy-tap="1"><div class="ipic">%s</div><div class="itext"><span class="name">%s</span>'
      .. '<span class="cls">%s</span><div class="about">%s</div></div><div class="cost">%s</div></div>',
      short > 0 and " off" or "", i == sel and " sel" or "", i % 2 == 0 and " right" or "", n, i, pic, it.label,
      it.card_kind or (it.class == "VEHICLE" and "vehicle" or it.slot == "tool" and "tool" or "weapon"), it.about or "", priceOf(it))
  end
  if TABS[tabNow[n] or 1].name == "Fists" then
    -- Kees's slaps (voice notes 24 Nov, TASKS 1.33; Kees 10 Dec: "add the entries for the fists or the slaps I invented"):
    -- each its own card after anything for sale, free and always known, with how to do it
    for j, mv in ipairs(FIST_MOVES) do
      local file = picOf and picOf(mv)
      local pic = file and string.format('<img src="%s"/>', (file:gsub("&", "&amp;"):gsub('"', "&quot;")))
        or (shared.cb.lineIcon and shared.cb.lineIcon("hand") or "")
      local i = #rows + 1
      rows[i] = string.format('<div class="card%s" id="cardfist%d_%d"><div class="ipic">%s</div><div class="itext"><span class="name">%s</span>'
        .. '<span class="cls">fists</span><div class="about">%s</div></div><div class="cost">known</div></div>',
        i % 2 == 0 and " right" or "", n, j, pic, mv.label, mv.about)
    end
  end
  -- a phone held upright shows only name, picture and price on the cards (big enough to read); what the picked one
  -- does goes in the line above them (Kees 8 Dec: the shop big and workable; n130's 13dp cards read as 9 px)
  local it = items[listFor(n)[sel] or ""]
  ui.text(menu, "info" .. n, it and string.format("%s: %s", it.label, it.about or "") or "")
  local text = table.concat(rows)
  if drawn[n] ~= text then drawn[n] = text; ui.rml(menu, "cards" .. n, text) end
end
local function drawMenu(person)
  local n = person.n
  local have = #shared.cb.padCrates(person.team) -- (each crate counts one; the colours are kinds of money)
  ui.text(menu, "title" .. n, string.format("%s computer", shared.cb.teamName and shared.cb.teamName(person.team) or person.team or "Your"))
  ui.text(menu, "pad" .. n, string.format("You have %d crate%s on your pad", have, have == 1 and "" or "s"))
  ui.text(menu, "how" .. n, "Crates are money; blue and purple ones buy the better items. A gold crate alone buys anything at once.")
  drawCards(n, have, picked[person.id] or 1)
end

-- Each player's panel covers their own view (G517 split screen, players.view through shared.cb.view): the whole window
-- with one player.
local lastSplit, lastBox = nil, {}
local function placePanels()
  -- G744 (Kees 2026-12-13, 4 views: "I'm seeing the shop in the first playing perspective"): the views the engine draws
  -- decide, not how many of the scripts' people play (players brought in by anything else counted 1: the shop took the
  -- whole window): a player with a view of their own gets the panel in it
  local boxes, split = {}, false
  for n = 1, 4 do
    local x, y, w, h = shared.cb.view(n)
    if not (w and h and w > 0.01 and h > 0.01) then x, y, w, h = 0, 0, 1, 1 end
    boxes[n] = { x, y, w, h }
    if w < 0.99 or h < 0.99 then split = true end
  end
  if split ~= lastSplit then
    lastSplit = split
    ui.class(menu, "shopbody", "split", split) -- (two columns of cards; in split screen each panel fits its own view)
  end
  for n = 1, 4 do
    local x, y, w, h = boxes[n][1], boxes[n][2], boxes[n][3], boxes[n][4]
    local box = string.format("%.4f %.4f %.4f %.4f", x, y, w, h)
    if lastBox[n] ~= box then
      lastBox[n] = box
      local id = "panel" .. n
      ui.property(menu, id, "left", string.format("%.2f%%", x * 100))
      ui.property(menu, id, "top", string.format("%.2f%%", y * 100))
      ui.property(menu, id, "right", string.format("%.2f%%", (1 - x - w) * 100))
      ui.property(menu, id, "bottom", string.format("%.2f%%", (1 - y - h) * 100))
    end
  end
end

local closedAt = {} -- person id -> when their menu last shut (shared.cb.inShop below)
local function setOpen(person, on)
  open[person.id] = on or nil
  placePanels()
  ui.property(menu, "panel" .. person.n, "display", on and "block" or "none")
  openedAt[person.id] = on and khy.time() or nil
  if not on then closedAt[person.id] = khy.time() end
  -- player 1 clicks the cards: the mouse pointer shows while the menu is open,
  -- and the "Use computer" prompt steps aside (it sat over the cards; E still closes)
  if person.id == "p1" then
    if player.freeMouse then player.freeMouse(on and true or false) end
    local spot = computerSpot[person.team]
    if spot then spot.hidden = on and true or nil end -- (its button follows in this script's Think)
  end
  -- the pad drives only the menu while it is open: no walking, jumping or vaulting (the stick picks cards; Kees 8 Dec)
  -- (it lets go 0.3 s after closing: the B that closed it is not also a crouch, nor the E a pick-up)
  if person.still then
    if on then person.still(true)
    else timer.Simple(0.3, function() if not open[person.id] then person.still(false) end end) end
  end
  if on then ui.text(menu, "got" .. person.n, "") end
  if on then drawMenu(person) end
end

-- the shop has this person's buttons: while it is open and a moment after it shuts (the B or E that closed it is not
-- also a pick-up, a slap or a door: Kees 2026-12-08, "inputs never bleed between the shop and the game")
shared.cb.inShop = function(pid) return open[pid] ~= nil or khy.time() - (closedAt[pid] or -1) < 0.3 end

local openAsked = {} -- person -> on: another script's ask, done in this script's Think (its menu is this script's)
shared.cb.openMenu = function(person, on) openAsked[person] = on and true or false end -- (zz_proof's shopbuy)
-- shared.cb.shopTab(person, name): the open shop turns to that page, as a tab click does (zz_proof1214's gloveshop, G553:
-- the Fists page with the Gloves card) -> true when the page is there and the shop is open
-- (BUILD b302d76a4: 251 errors "ui.text: 24 is not a document this script opened": drawMenu ran in the caller's script,
-- and the menu is this script's. The page turns here at once; the drawing waits for this script's Think.)
local redrawAsked = {} -- person -> true: draw their menu in this script's Think
shared.cb.shopTab = function(person, name)
  if not (person and open[person.id]) then return false end
  for k, t in ipairs(TABS) do
    if t.name == name then
      tabNow[person.n], picked[person.id] = k, 1
      redrawAsked[person] = true
      return true
    end
  end
  return false
end
for i = 1, math.min(10, MOST) do input.define("cb_order" .. i, "Computer: order item " .. i .. " of the page", orderKey(i)) end
input.define("cb_menu_tab_prev", "Computer: previous page", "Q", "lb")
input.define("cb_menu_tab_next", "Computer: next page", "R", "rb")
input.define("cb_menu_up", "Computer: pick the item above", "Up", "dpad_up")
input.define("cb_menu_down", "Computer: pick the item below", "Down", "dpad_down")
input.define("cb_menu_left", "Computer: pick the item to the left", "Left", "dpad_left")
input.define("cb_menu_right", "Computer: pick the item to the right", "Right", "dpad_right")
-- (Kees 2026-12-09: "it makes more sense to buy with A and then close with a Y": Y is also the button that opened it)
input.define("cb_menu_close", "Computer: close", nil, "b")
input.define("cb_menu_buy", "Computer: buy the picked item", "Return", "a")
if input.style then hintFor(input.style()) else hintFor("keyboard") end -- (a phone starts on touch: no InputStyle comes)

-- ---------------------------------------------------------------- pickups
-- The item where its last crate broke, lying on whatever is under that spot
-- (the crates left in the stack, or the pad), its bottom on the surface and
-- turning slowly so you see it (Kees 2026-11-23: it floated inside the crate
-- below). When you are close enough to take it, it glows (a pulsing tint:
-- the engine has no outline yet). Dropped items (a full slot) lie the same
-- way, for anyone.
local pickups = {} -- team (or "loose") -> list
-- (from just over the spot, not 4 m: indoors a ray from that high found the ceiling's or the next floor's top, and a
-- dropped item hung there out of reach: Kees 10 Dec 17:01)
local function restOn(at, m, scale)
  local top = Vec(at.x, at.y + 0.4, at.z)
  local hit = physics.raycast(top, Vec(0, -1, 0), 40)
  local y = hit and hit.pos.y or at.y
  local lift = 0
  if m then
    local lo = models.bounds(m)
    lift = -lo.y * (scale or 1)
  end
  return Vec(at.x, y + lift + 0.01, at.z), y
end

-- Online (online.lua): every item put down or taken is told to the other PCs (hooks CbPickupPlaced,
-- CbPickupTaken); its id starts with the PC's own tag, so two PCs never make the same one.
local pickupCount = 0
local function takeAway(p)
  if p.gone then return end -- (its button can outlive it by a frame)
  p.gone = true
  hook.Run("CbPickupTaken", p.id)
  if p.body then physics.remove(p.body) end
  -- models.glow changes every copy of the model, the hammer in your hands too: a pickup taken while it
  -- pulsed left that glow on, and the held item stayed yellow (Kees 2026-11-27). Off before it goes.
  if p.inst and p.glowing and models.glow then models.glow(p.inst, nil, Vec(0, 0, 0)) end
  if p.inst then models.remove(p.inst) end
  if p.light then light.remove(p.light); p.light = nil end
  removeSpot(p.spot)
  local list = pickups[p.team]
  for i, x in ipairs(list) do if x == p then table.remove(list, i) break end end
end

-- An item's box as it stands and turns now (for its outline): centre, half size, yaw.
local function itemBox(p)
  local it = items[p.key]
  local m = model(it.model)
  local scale = it.show_scale or 1
  if not m then return p.at + Vec(0, 0.13, 0), Vec(0.25, 0.13, 0.25), 0 end
  local lo, hi = models.bounds(m)
  local c = (lo + hi) * (0.5 * scale)
  local r = math.rad(p.spin)
  local cs, sn = math.cos(r), math.sin(r)
  local centre = p.at + Vec(c.x * cs + c.z * sn, c.y, -c.x * sn + c.z * cs)
  return centre, (hi - lo) * (0.5 * scale), p.spin
end

local function placePickup(team, key, where, left, id)
  local it = items[key]
  local m = model(it.model)
  local scale = it.show_scale or 1
  local at, floor = restOn(where or bases[team].pad.centre, m, scale)
  if not id then pickupCount = pickupCount + 1; id = (shared.cb.netTag or "") .. pickupCount end
  local p = { key = key, team = team, at = at, spin = 0, left = left, id = id, bornAt = khy.time() }
  if m then
    p.inst = models.spawn(m, { pos = at, scale = scale })
  else
    p.body = physics.box { pos = Vec(at.x, floor + 0.13, at.z), size = Vec(0.5, 0.25, 0.5), color = Vec(0.95, 0.8, 0.2), static = true }
  end
  p.spot = addSpot { pos = at + Vec(0, 0.2, 0), label = "Take " .. it.label, reach = 1.8,
    shape = function() local c, h, y = itemBox(p); return c, h, y, it.label, "Take" end, use = function(person)
    if p.gone then return end
    if shared.cb.equipBlocked and shared.cb.equipBlocked(person, key) then return end
    takeAway(p)
    shared.cb.equip(person, key, p.left)
  end }
  pickups[team] = pickups[team] or {}
  table.insert(pickups[team], p)
  hook.Run("CbPickupPlaced", id, team, key, at, left)
end
-- Dropped items on the ground: at most LOOSE_MAX (each has a button, and a
-- script has 32; a 30-minute soak hit that limit and equipping failed). The
-- oldest one goes first.
local K = tune.table("items", { -- Inspector > Game settings > Items (Kees 2026-12-06 editor-first)
  LOOSE_MAX = 12,
  LOOSE_LIFE_S = 10, -- s a dropped item lies before it goes (G583, Kees 10 Dec 22:41); it blinks its last LOOSE_BLINK_S
  LOOSE_BLINK_S = 2,
  DOUBLE_CLICK_S = 0.5, -- s between the two clicks (or taps) on a card that buy it
  SPOT_M = 0.7, -- m: a hit this near an earlier one is the same spot
  -- The sledgehammer's charge (Kees 2026-12-09: "charging the sledgehammer ... at max would be 2 times the force, but
  -- hitting it with the sweet spot is 2.5 times"): hold use past the tap (shared.cb.tapS) and the ring fills over
  -- HAMMER_CHARGE_S; let go and the swing hits 1x..HAMMER_FULL x as hard. Let go with the ring in its last HAMMER_SWEET
  -- share (before it has been full for HAMMER_OVER_S) for HAMMER_SWEET_X. A tap is the plain 1x swing.
  HAMMER_CHARGE_S = 0.7, -- (was 1.0: Kees 9 Dec 20:05 "it takes too long for it to charge")
  HAMMER_FULL = 2.0,
  HAMMER_SWEET = 0.85, -- the sweet spot starts at this share of the charge
  HAMMER_OVER_S = 0.25,
  HAMMER_SWEET_X = 2.5,
  -- A wall part that breaks falls out along the swing (Kees 2026-12-09: "make the wall like fall out ... not explode,
  -- but feel the impact"): the broken pieces get this push (m/s), times the hit's force share, not the old burst of 7
  HAMMER_FALL_PUSH = 3.2,
  -- 1: the sledgehammer swings with an authored clip in front of him (player.strike / player.windup); 0: the made-up
  -- two-hand swing, as KD's sledge swings it (Kees 9 Dec 21:51: "the sledgehammer looks worse ... put back the
  -- procedural animation ... with an actual sledgehammer swing from Creative Destruction ... a little bit force"):
  -- pressed, the swing starts and waits in its wind-up, further back the longer it charges; let go, it comes through.
  HAMMER_CLIP = 0,
  -- (Kees 15 Dec 22:18: "the swing needs to be faster", about twice: it was 1.15 s whole, the hit 0.6 s in)
  HAMMER_SWING_S = 0.58, -- s, the whole swing (KD's sledge: 1.3)
  HAMMER_HIT_AT = 0.3,   -- s into it: the head meets the wall (KD: 0.6)
  HAMMER_WIND_EXTRA = 0.35, -- a full charge winds that share further back
  HAMMER_TWIST_EXTRA = 0.3, -- and turns the shoulders that share further round
}, "Items")
placePickupAt = function(key, pos, left, id)
  local loose = pickups.loose
  while loose and #loose >= K.LOOSE_MAX do takeAway(loose[1]) end
  placePickup("loose", key, pos, left, id)
end
-- online: another PC put an item down / took one. Done in this script's own hook (below): a pickup's
-- button belongs to the script that placed it, and only that one can remove it.
local netQueue = {}
local function netApply(job)
  if job.take then
    for _, list in pairs(pickups) do
      for _, p in ipairs(list) do if p.id == job.id then return takeAway(p) end end
    end
    return
  end
  if not items[job.key] then return end
  for _, list in pairs(pickups) do for _, p in ipairs(list) do if p.id == job.id then return end end end
  if job.team == "loose" then placePickupAt(job.key, job.at, job.left, job.id) else placePickup(job.team, job.key, job.at, job.left, job.id) end
end
shared.cb.netPickup = function(id, team, key, at, left)
  netQueue[#netQueue + 1] = { id = id, team = team, key = key, at = at, left = left }
end
shared.cb.netTake = function(id) netQueue[#netQueue + 1] = { id = id, take = true } end
hook.Add("Think", "cb.items.net", function()
  if #netQueue == 0 then return end
  local jobs = netQueue
  netQueue = {}
  shared.cb.netItemsMirroring = true -- (online.lua: these are a friend's, not sent back)
  for _, job in ipairs(jobs) do netApply(job) end
  shared.cb.netItemsMirroring = nil
end)

-- Dropped items nobody takes go after LOOSE_LIFE_S, blinking first (G583); the ones on a pad (bought) stay.
hook.Add("Think", "cb.items.expire", function()
  local now = khy.time()
  local loose = pickups.loose
  if not loose then return end
  for i = #loose, 1, -1 do
    local p = loose[i]
    local age = now - (p.bornAt or now)
    if not p.gone and K.LOOSE_LIFE_S > 0 then
      if age >= K.LOOSE_LIFE_S then
        if fx and fx.play then fx.play("dust", p.at, { scale = 0.5 }) end
        print(string.format("items: a dropped %s went after %.0f s", p.key, age))
        takeAway(p)
      elseif p.inst and models.visible and age >= K.LOOSE_LIFE_S - K.LOOSE_BLINK_S then
        local on = math.floor(age * 8) % 2 == 0
        if p.blinkOn ~= on then p.blinkOn = on; models.visible(p.inst, on) end
      end
    end
  end
end)

-- (the item you can take gets its white outline from its button's shape, placePickup / outline.lua)
hook.Add("Think", "cb.items.spin", function(dt)
  for _, list in pairs(pickups) do
    for _, p in ipairs(list) do
      if p.inst then
        p.spin = (p.spin + 60 * dt) % 360
        models.move(p.inst, p.at, p.spin)
        if p.glowing and models.glow then models.glow(p.inst, nil, Vec(0, 0, 0)); p.glowing = nil end -- (the old pulse)
      end
    end
  end
end)
-- where a team's items lie now (crates.lua dropSpot keeps new ones off them)
shared.cb.pickupsAt = function(team)
  local out = {}
  for _, p in ipairs(pickups[team] or {}) do if not p.gone then out[#out + 1] = p.at end end
  return out
end
-- The same with what each one is (the minimap draws its icon: Kees 10 Dec "show where it drops with an icon").
shared.cb.pickupsInfo = function(team)
  local out = {}
  for _, p in ipairs(pickups[team] or {}) do if not p.gone then out[#out + 1] = { pos = p.at, key = p.key } end end
  return out
end
-- For the rival: the first item lying on a pad (its spot) or nil.
shared.cb.pickupOn = function(team) return pickups[team] and pickups[team][1] end
shared.cb.takePickup = function(team)
  local p = pickups[team] and pickups[team][1]
  if not p then return nil end
  takeAway(p)
  return p.key
end

-- Buddies fetching items (ally.lua, Kees 10 Dec: "point at an item ... assign a buddy to pick it up"): any item lying
-- anywhere (pads and loose), by id. Taking one and putting one down are queued and done in this script's own Think
-- (an item's model and button belong to this script); done(key) is called once it is taken, nothing if it was gone.
shared.cb.allPickups = function()
  local out = {}
  for _, list in pairs(pickups) do
    for _, p in ipairs(list) do if not p.gone then out[#out + 1] = { id = p.id, key = p.key, pos = p.at } end end
  end
  return out
end
-- the item whose "Take" prompt shows for player 1 now (interact.focus / button.near): the one you point at
shared.cb.focusedPickup = function()
  local f = (interact and interact.focus and interact.focus()) or (button and button.near and button.near())
  if not f then return nil end
  for _, list in pairs(pickups) do
    for _, p in ipairs(list) do
      if not p.gone and p.spot and p.spot.button == f then return { id = p.id, key = p.key, pos = p.at } end
    end
  end
end
local buddyJobs = {}
shared.cb.buddyTake = function(id, done) buddyJobs[#buddyJobs + 1] = { id = id, done = done } end
shared.cb.buddyPut = function(key, pos) buddyJobs[#buddyJobs + 1] = { key = key, pos = pos } end
hook.Add("Think", "cb.items.buddy", function()
  if #buddyJobs == 0 then return end
  local jobs = buddyJobs
  buddyJobs = {}
  for _, job in ipairs(jobs) do
    if job.id then
      local found
      for _, list in pairs(pickups) do
        for _, p in ipairs(list) do if p.id == job.id and not p.gone then found = p end end
      end
      if found then takeAway(found); if job.done then job.done(found.key) end end
    elseif items[job.key] then
      placePickupAt(job.key, job.pos)
    end
  end
end)

-- An order: the top crates of your stack turn yellow; break them (slap,
-- hammer, shoot) and the item is inside, on the pad (D28). One order at a
-- time per pad.
-- what breaking the yellow crates gives: an item on the pad, or (items.json "summon") a drop from the sky (ally.lua)
local function deliver(team, key, at)
  local it = items[key]
  if it.summon and shared.cb.summon then return shared.cb.summon(team, it.summon, at) end
  -- a vehicle is not held: it comes down by parachute (vehicles.lua)
  if it.class == "VEHICLE" and shared.cb.dropVehicle then return shared.cb.dropVehicle(team, key, at) end
  -- a cart is not held either: it stands where the parachute put it down, to be pushed (items_cart.lua)
  if it.cart and shared.cb.cartSpawn then return shared.cb.cartSpawn(team, key, at) end
  placePickup(team, key, at)
end
-- What a buy says in the menu (it stays open) and as a sound: the item and what comes next (Kees 2026-12-08: "some kind
-- of a small notification ... you just got an ally, or you just got a gun"); a buy that can't be says why.
local function bought(person, it, ok, why)
  local text
  if ok then
    local kind = it.card_kind or (it.slot == "tool" and "tool" or "weapon")
    if kind == "buddy" then text = string.format("Your %s is on its way: it parachutes onto your pad!", it.label:lower())
    else text = string.format("You got the %s (%s)! Watch the map: it comes down by parachute near your pad.", it.label, kind) end
  else
    text = why
  end
  ui.text(menu, "got" .. person.n, text)
  ui.class(menu, "got" .. person.n, "ok", ok and true or false)
  ui.class(menu, "got" .. person.n, "bad", not ok)
  if audio and audio.event then audio.event(ok and "ui.activate" or "ui.error", {}) end
  -- a bought item rings the till (Kees 9 Dec: "some kind of a ping ... sound to indicate like, hey, you just bought something")
  if ok and audio and audio.event then pcall(audio.event, "money.tier4", { volume = 0.8 }) end
  drawMenu(person)
end
local function order(person, i)
  local key = listFor(person.n)[i]
  local it = key and items[key]
  if not it then return end
  if it.summon and shared.cb.canSummon and not shared.cb.canSummon(person.team, it.summon) then
    return bought(person, it, false, it.label .. ": your team already has one.")
  end
  if shared.cb.canPay and not shared.cb.canPay(person.team, it) then
    return bought(person, it, false, string.format("%s costs %s (or one gold crate).", it.label, recipeWords(it)))
  end
  -- online, a joiner's order is the host's to build (its crates are the host's)
  if shared.cb.hostDecides and shared.cb.sendOrder then
    shared.cb.sendOrder(person.team, key)
    return bought(person, it, true)
  end
  if not shared.cb.startBuild(person.team, it, function(at)
    deliver(person.team, key, at)
    if fx then fx.play("confetti", at + Vec(0, 0.6, 0)) end
  end, it.class == "VEHICLE" or it.summon ~= nil, it.tier, key) then
    return bought(person, it, false, "Not enough crates on your pad.")
  end
  print(string.format("%s ordered %s for %s: it comes down in front of the pad", person.id, it.label, recipeWords(it)))
  bought(person, it, true)
end
shared.cb.order = function(team, key)
  local it = items[key]
  if it.summon and shared.cb.canSummon and not shared.cb.canSummon(team, it.summon) then return false end
  return shared.cb.startBuild(team, it, function(at) deliver(team, key, at) end, it.class == "VEHICLE" or it.summon ~= nil, nil, key)
end

-- A click on a card picks it; a second click on the same card within 0.45 s (a double click)
-- orders it (Enter orders the picked one too). The cards keep their ids when drawn again;
-- a click finds its handler by the id.
-- (The double click once failed because each click redrew the cards: they are rewritten only when their text changes,
-- so the second click lands on the card the first one lit.)
local lastClick = {} -- person id -> {i, t}
shared.cb.menuClick = function(person, i) -- a click or tap on card i: true when it orders
  local last, now = lastClick[person.id], khy.time()
  if last and last.i == i and now - last.t <= K.DOUBLE_CLICK_S then
    lastClick[person.id] = nil
    picked[person.id] = i
    order(person, i)
    return true
  end
  lastClick[person.id] = { i = i, t = now }
  if picked[person.id] ~= i then picked[person.id] = i; drawMenu(person) end
  return false
end
for n = 1, 4 do
  regBar = function(n)
    pcall(ui.onClick, menu, "close" .. n, function()
      shared.cb.each(function(person) if person.n == n and open[person.id] then setOpen(person, false) end end)
    end)
    pcall(ui.onClick, menu, "buy" .. n, function()
      shared.cb.each(function(person) if person.n == n and open[person.id] then order(person, picked[person.id] or 1) end end)
    end)
  end
  regTabs = function(n) -- the pages' tabs: a click or a tap (the tab elements are redrawn with the page, so again each time)
    for k = 1, #TABS do
      pcall(ui.onClick, menu, string.format("tab%d_%d", n, k), function()
        shared.cb.each(function(person)
          if person.n ~= n or not open[person.id] then return end
          tabNow[n], picked[person.id] = k, 1
          drawMenu(person)
        end)
      end)
    end
  end
  drawCards(n, 0, 1) -- the cards exist before their handlers are set
  for i = 1, MOST do
    ui.onClick(menu, string.format("card%d_%d", n, i), function()
      shared.cb.each(function(person)
        if person.n ~= n or not open[person.id] then return end
        shared.cb.menuClick(person, i)
      end)
    end)
  end
end

-- Each team's computer opens that team's menu.
for team, base in pairs(bases) do
  -- its outline: the desk (0.9 m) and the computer on it, about 1.8 m tall
  local deskBox = function() return base.computer + Vec(0, 0.9, 0), Vec(0.55, 0.9, 0.35), 0, "Computer", "Use" end
  computerSpot[team] = addSpot { team = team, computer = true, pos = base.computer + Vec(0, 0.9, 0), label = "Use computer", reach = 2.2,
    shape = deskBox,
    use = function(person) setOpen(person, not open[person.id]) end }
end

local stickWas = {} -- person id -> the way the stick pointed last frame (one card per push)
hook.Add("Think", "cb.items.menu", function()
  for person, on in pairs(openAsked) do openAsked[person] = nil; setOpen(person, on) end
  for person in pairs(redrawAsked) do redrawAsked[person] = nil; if open[person.id] then drawMenu(person) end end
  shared.cb.each(function(person)
    -- player 2's E at a spot (player 1's goes through the engine button), and
    -- anyone's E or pad Y at their computer: opens it (closing is below)
    if person.pressed("interact") and not open[person.id] then
      local s = spotNear(person)
      if s and (person.id ~= "p1" or s.computer) then return s.use(person) end
    end
    if not open[person.id] then return end
    if (bases[person.team].computer - person.pos()):length() > 3.2 then return setOpen(person, false) end
    local settled = khy.time() - (openedAt[person.id] or 0) > 0.25 -- (the press that opened it is not also a buy)
    local style = input.style and input.style(person.n) or "keyboard"
    -- E closes it; on a pad A buys and B closes (Kees 2026-12-09); on a phone Interact or the bar's Buy buys, Close shuts
    if person.pressed("cb_menu_close") and settled then return setOpen(person, false) end
    -- (by the button, not the device style: a pad's A buys even while the last style seen was the keyboard's)
    if person.pressed("cb_menu_buy") and settled then return order(person, picked[person.id] or 1) end
    if person.pressed("interact") and settled then
      if style == "touch" then return order(person, picked[person.id] or 1) end -- (the phone's Interact, over Jump)
      return setOpen(person, false)
    end
    for i = 1, math.min(10, #listFor(person.n)) do
      if person.pressed("cb_order" .. i) then order(person, i) end
    end
    -- the pages: LB / RB (Q / R)
    local turn = (person.pressed("cb_menu_tab_next") and 1 or 0) - (person.pressed("cb_menu_tab_prev") and 1 or 0)
    if turn ~= 0 then
      tabNow[person.n] = (tabNow[person.n] - 1 + turn) % #TABS + 1
      picked[person.id] = 1
      drawMenu(person)
      if audio and audio.event then audio.event("ui.focus", {}) end
    end
    -- two columns of cards: up / down a row, left / right a column; player 1's left stick too, one step per push
    local was = picked[person.id] or 1
    local step = 0
    if person.pressed("cb_menu_up") then step = -2 end
    if person.pressed("cb_menu_down") then step = 2 end
    if person.pressed("cb_menu_left") then step = -1 end
    if person.pressed("cb_menu_right") then step = 1 end
    if person.id == "p1" and input.axis then
      local x, y = input.axis("move")
      local dir = (y or 0) > 0.6 and "up" or (y or 0) < -0.6 and "down" or (x or 0) < -0.6 and "left" or (x or 0) > 0.6 and "right" or nil
      if dir ~= stickWas[person.id] and dir then step = ({ up = -2, down = 2, left = -1, right = 1 })[dir] end
      stickWas[person.id] = dir
    end
    local now = math.max(1, math.min(#listFor(person.n), was + step))
    if now ~= was then
      picked[person.id] = now
      drawMenu(person)
      if audio and audio.event then audio.event("ui.focus", {}) end
    end

  end)
end)
timer.Create("cb.items.menu.redraw", 0.5, 0, function()
  shared.cb.each(function(person) if open[person.id] then drawMenu(person) end end)
end)

-- ---------------------------------------------------------------- holding and using
-- Two slots, as in the original genre (Kees 2026-11-23, D38): one WEAPON
-- (sledgehammer, pistol) and one TOOL (grenade, C4), "slot" in items.json.
-- Taking an item puts it in its slot and in your hand; the one it replaces
-- is dropped at your feet for anyone to take. R (pad d-pad right) swaps
-- hands between the two.
shared.cb.held = function(pid)
  local h = held[pid or "p1"]
  if h then h.stowed = (bag[pid or "p1"] or {}).stowed end
  return h
end
shared.cb.slots = function(pid) return bag[pid or "p1"] end

-- A turn of the item in the hand, in its own space (items.json "hold_turn":
-- degrees about x, y, z): a sledgehammer upright, a C4 flat and face up.
local function turnMatrix(deg)
  local rx, ry, rz = math.rad(deg[1] or 0), math.rad(deg[2] or 0), math.rad(deg[3] or 0)
  local cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
  -- R = Ry * Rx * Rz, column major for player.holdAdjust
  local m = {
    cy * cz + sy * sx * sz, cx * sz, -sy * cz + cy * sx * sz, 0,
    -cy * sz + sy * sx * cz, cx * cz, sy * sz + cy * sx * cz, 0,
    sy * cx, -sx, cy * cx, 0,
    0, 0, 0, 1,
  }
  return m
end

-- An item with "two_hands" in items.json is held and swung by the engine's shared two-handed tool (person.swing,
-- the same as Kreative Destruction's; Kees 2026-11-25: no old Chaos Buddies animations). The old one-hand hold and
-- punch-clip swing are gone (cleanup round 2026-11-29).
local function twoHanded(_, it)
  return it and it.two_hands
end
local noModelSaid = {} -- item key -> true once the log said its hand draws nothing (showHand)
local function showHand(person)
  local h, b = held[person.id], bag[person.id]
  local it = h and items[h.key]
  if h and b and b.stowed and person.stow and person.stowed and twoHanded(person, it) then
    -- a two-handed tool goes on the back (TASKS 1.21), the hands free; taken out, it comes back round
    person.stow(true)
    return
  end
  if not h or (b and b.stowed) or h.detonator then -- (the detonator: an empty hand, the thumb on the button)
    person.hold(nil)
    return
  end
  if person.stow and person.stowed and person.stowed() then person.stow(false) end -- off the back, then held as usual
  -- our own plain stand-in (models/, CC0) when the pack's model is not installed
  local m = model(it.model) or (it.standin and model(it.standin))
  -- G581 r5 on c53eef97d (no C4 in the hand, both runs): say once per item when nothing can be drawn, so a run
  -- without the pack's art (play-editor has no gathered art; set KHY_ASSETS_DIR) shows in the log, not only the film
  if not m and not noModelSaid[h.key] then
    noModelSaid[h.key] = true
    print(string.format("items: %s holds %s with nothing drawn: model %s not installed%s", person.id, it.label, tostring(it.model),
      it.standin and (", stand-in " .. it.standin .. " not found either") or " and it has no stand-in"))
  end
  -- hold_scale (items.json): the pack's model drawn smaller in the hand about its grip (Kees 9 Dec 21:20, PC: the Synty
  -- heavy pistol is 0.39 m long against a 1.83 m mannequin; a real one is ~0.25 m)
  -- arm_swing (items.json, G581): the run's own arm swing with the item in the hand (a C4, a grenade)
  local opts = { low = it.hold_low or false, kg = it.kg or 1.5, scale = it.hold_scale, armSwing = (it.arm_swing or false) and khy.option("arm_swing") ~= "0" }
  -- (KHY_OPTION_ARM_SWING=0: held up still as before, the G581 proof's before)
  if twoHanded(person, it) then
    -- both hands on the handle, the shared hold (Kreative Destruction's: the editor's grips
    -- first, grip/support the fallback); the old one-hand hold is not used for it
    opts = { grip = it.grip or 0.3, support = it.support or 0.06, grab = true, twoHands = true, kg = it.kg or 5.5, scale = it.hold_scale }
  end
  local ok, why = person.hold(m, opts)
  if m and not ok then print(string.format("items: %s can't hold %s (%s)", person.id, it.label, tostring(why))) end
  person.holdAdjust(it.hold_turn and turnMatrix(it.hold_turn) or nil)
end

-- shared.cb.equipBlocked(person, key) -> true when taking `key` would push out the C4 whose charges are still out (G579,
-- Kees 10 Dec 22:36: "C4s were placed but I cannot detonate them anymore": another tool took the C4's slot, and with it the
-- detonator). Says so in the middle of player 1's screen.
shared.cb.equipBlocked = function(person, key)
  local it = items[key]
  local b = it and bag[person.id]
  local old = b and b[it.slot or "weapon"]
  if not (old and old.key == "c4" and key ~= "c4" and shared.cb.c4Out and shared.cb.c4Out(person.id)) then return false end
  if person.id == "p1" and shared.cb.centerNote then shared.cb.centerNote("SET OFF YOUR C4 FIRST", nil, 1.2) end
  return true
end
shared.cb.equip = function(person, key, left)
  local it = items[key]
  -- gloves are worn, not held (G553, gloves.lua): the weapon and the tool stay where they are
  if it.gloves and shared.cb.wearGloves then return shared.cb.wearGloves(person, key) end
  local slot = it.slot or "weapon"
  local b = bag[person.id] or {}
  bag[person.id] = b
  local old = b[slot]
  local count = left or it.rounds or it.count or nil
  if old and old.key == key then
    -- more of the same: its rounds add up (C4: one a crate, up to max_count, D40). G503: a second bazooka used to push
    -- the first out onto the ground (a "TAKE" bazooka at your feet, the hand bar showing something else)
    if count then old.left = (old.left or 0) + count end
    if it.max_count then old.left = math.min(it.max_count, old.left or 1) end
    if it.rounds then old.left = math.min(it.rounds, old.left or 0) end -- a gun: a full magazine, no more (Kees 2026-12-09)
    b.active, b.stowed = slot, false
    -- (more C4 while one of yours is out: the detonator stays in the hand, G579; Kees 10 Dec 22:32: no new C4 before it went)
    if not (key == "c4" and shared.cb.c4Out and shared.cb.c4Out(person.id)) then old.detonator = nil end
    held[person.id] = old
    showHand(person)
    shared.cb.dropCarried(person.id)
    return
  end
  if old and placePickupAt then placePickupAt(old.key, person.pos() + person.facing() * -0.6, old.left) end
  b[slot] = { key = key, left = count, next = 0, slot = slot }
  b.active, b.stowed = slot, false
  held[person.id] = b[slot]
  showHand(person)
  shared.cb.dropCarried(person.id) -- hands full
  print(person.id .. " holds " .. it.label .. " (" .. slot .. ")")
end

local function unequip(person)
  local b, h = bag[person.id], held[person.id]
  if b and h then b[h.slot] = nil end
  held[person.id] = nil
  -- the other slot comes into the hand, if there is one
  if b then
    local other = b.weapon or b.tool
    if other then b.active = other.slot; held[person.id] = other end
  end
  showHand(person)
end

local function swap(person)
  local b = bag[person.id]
  if not b then return end
  local want = b.active == "weapon" and "tool" or "weapon"
  if not b[want] then return end
  b.active = want
  held[person.id] = b[want]
  showHand(person)
end
input.define("cb_swap", "Swap weapon / tool", "R") -- (a pad steps through fist, tool, weapon with LB / RB: cb_item_next)

-- A tap on a toolbar slot (hud.lua, phone): "hand" puts your item away (bare hands slap), "tool" / "weapon" takes
-- that slot's item in hand (out of the pocket if it was put away).
shared.cb.useSlot = function(pid, slot)
  local b, person = bag[pid], shared.cb.people[pid]
  if not b or not person then return end
  if slot == "hand" then
    shared.cb.stow(pid, true)
    return
  end
  if not b[slot] then return end
  if b.active == slot and not b.stowed then return end
  b.active, b.stowed = slot, false
  held[pid] = b[slot]
  showHand(person)
end

-- Stowing (Kees 2026-11-23, D31): picking up a crate puts your item away and
-- letting go of the crate brings it back; G (pad left bumper) puts it away
-- or takes it out by hand. A two-handed tool (the sledgehammer) goes on the
-- back (TASKS 1.21, the engine's Back slot); anything else is hidden for now.
shared.cb.stow = function(pid, on)
  local b, person = bag[pid], shared.cb.people[pid]
  if not b or not held[pid] or not person or (b.stowed or false) == on then return end
  b.stowed = on
  showHand(person)
end
input.define("cb_stow", "Put your item away / take it out", "G")
-- Drop (Kees 2026-12-09: "We could use Y to unequip the items. So basically, you drop the item in front of you on the
-- ground"): the item in your hand goes down in front of you as a pickup (its rounds left with it), the other one comes
-- into your hand. Pad Y (interact moved to pad X: Versus.cpp), keyboard X. Next to a vehicle pad Y gets in (vehicles.lua).
-- (G798, phone 30d4877d1: the touch button showed the whole label and its words ran under the screen's bottom. Phone10
-- e948589f5: cut at " (" the Drop and Slap buttons drew NO word, while "Put your item away / take it out" (cut at " / ")
-- shows: the touch labels use " / ", the button says the words before it, the controls list the whole label)
input.define("cb_drop", "Drop / the item in your hand", "X", "y")
-- Thrown items (Kees 9 Dec: "you don't just place it; you actually throw it always from the hand ... it always falls
-- with an arc, and you can hold it to throw it"): the item's model flies the throw's path (_throw.lua), then lies there
-- as a pickup anyone can take (a buddy too: pass the bazooka).
local thrown = {} -- {key, left, inst, pts, t, yaw}
local function flyItem(key, from, vel, left)
  local pts = shared.cb.throwPath and shared.cb.throwPath(from, vel, 0.12, true) or { from + vel * 0.1 }
  local m = model((items[key] or {}).model)
  thrown[#thrown + 1] = { key = key, left = left, pts = pts, t = 0, spin = math.random() * 360,
    inst = m and models.spawn(m, { pos = from }) or nil }
end
hook.Add("Tick", "cb.items.thrown", function(dt)
  for i = #thrown, 1, -1 do
    local f = thrown[i]
    f.t = f.t + dt * 60 -- (the path has a point every 1/60 s)
    local n = #f.pts
    local at = math.min(n, math.floor(f.t) + 1)
    local p = f.pts[at]
    if at < n then p = p + (f.pts[at + 1] - p) * (f.t - math.floor(f.t)) end
    f.spin = f.spin + dt * 420
    if f.inst then models.move(f.inst, p, f.spin) end
    if f.t >= n - 1 then
      if f.inst then models.remove(f.inst) end
      table.remove(thrown, i)
      if placePickupAt then placePickupAt(f.key, f.pts[n], f.left) end
      if shared.cb.sfx then shared.cb.sfx("wall_knock", f.pts[n], 0.35, "Metal") end
    end
  end
end)

-- Knocked out at 0 health (health.lua, the lobby's "Drop items on death"): every item you have falls round where you
-- went down, a little pop each, for anyone to take.
shared.cb.dropAll = function(pid)
  local b, person = bag[pid] or {}, shared.cb.people[pid]
  if not person then return 0 end
  local n = 0
  for _, slot in ipairs({ "weapon", "tool" }) do
    local h = b[slot]
    if h then
      local a = math.random() * math.pi * 2
      local out = Vec(math.sin(a), 0, math.cos(a))
      flyItem(h.key, person.pos() + Vec(0, 1.0, 0), out * (1.2 + math.random()) + Vec(0, 3, 0), h.left)
      b[slot] = nil
      n = n + 1
    end
  end
  held[pid] = nil
  showHand(person)
  -- the gloves come off too (G553)
  local g = shared.cb.takeOffGloves and shared.cb.takeOffGloves(pid)
  if g then
    flyItem(g, person.pos() + Vec(0, 1.0, 0), Vec(0, 3, 0), nil)
    n = n + 1
  end
  if n > 0 then print(string.format("%s drops %d item(s) on the way down", pid, n)) end
  return n
end

-- k: the throw's charge 0..1 (0: the small throw a tap of Y gives, about half a metre ahead)
shared.cb.dropItem = function(person, k)
  local h, b = held[person.id], bag[person.id]
  if not h or not b or b.stowed or not placePickupAt then return false end
  local from = shared.cb.throwFrom and shared.cb.throwFrom(person) or (person.pos() + Vec(0, 1.3, 0))
  local vel = shared.cb.throwVel and shared.cb.throwVel(person, k or 0) or Vec(0, 2, 0)
  flyItem(h.key, from, vel, h.left)
  unequip(person)
  if person.strike and (k or 0) > 0.2 then person.strike({ "OverhandThrow", "Throw", "Punch_Cross" }, { rate = 1.4 }) end
  if audio and audio.event then pcall(audio.event, "weapon.swing", { pos = from, volume = 0.3 + 0.5 * (k or 0) }) end
  print(string.format("%s throws %s (charge %.2f)", person.id, (items[h.key] or {}).label or h.key, k or 0))
  return true
end

-- Pad (Kees 2026-12-09: "changing from the fist to the tool or whatever other weapon is with the right and left
-- button"): RB / LB step through what you have, in the order fist (bare hands: RT slaps), tool, weapon.
input.define("cb_item_next", "Next item (fist, tool, weapon)", nil, "rb")
input.define("cb_item_prev", "Previous item (fist, tool, weapon)", nil, "lb")
local CYCLE = { "hand", "tool", "weapon" }
shared.cb.cycleItem = function(pid, step)
  local b = bag[pid]
  if not b then return end
  local have = {}
  for _, s in ipairs(CYCLE) do if s == "hand" or b[s] then have[#have + 1] = s end end
  if #have < 2 then return end
  local now = (b.stowed or not held[pid]) and "hand" or b.active
  local i = 1
  for k, s in ipairs(have) do if s == now then i = k end end
  shared.cb.useSlot(pid, have[(i - 1 + step) % #have + 1])
end

-- dir (optional): which way the pieces burst out (a hammer's swing; the
-- engine's rubble bundle takes it, older engines ignore it). Without it (C4,
-- grenade) they blow out from the blast.
local function boom(pos, it, who, dir)
  -- (unpacked: until the base has the rubble bundle, the API index knows 4 arguments)
  local explosive = not it.fx and (it.blast_impulse or 0) >= 1e6 -- (as boomFx below)
  local args = { pos, it.blast_radius, it.blast_impulse * (explosive and powerX() or 1), it.blast_push, dir }
  blast(table.unpack(args, 1, dir and 5 or 4))
  shared.cb.boomFx(pos, it)
  -- friends on other PCs see and hear it too (online.lua)
  if shared.cb.sendBoom then shared.cb.sendBoom(pos, it) end
  -- crates in reach fly, bodies are thrown (crates.lua, slap.lua, rival.lua)
  local reach = it.radius_m or it.blast_radius * 2
  -- a blast ends the blaster's spawn protection first (rules), so it throws them too when they stand too near
  if shared.cb.attack then shared.cb.attack(who) end
  -- the 6th argument: who the blast spares. A hammer blow (it.melee) never hurts the one swinging it;
  -- explosives still hurt everyone, the blaster too (D48)
  hook.Run("CbBlast", pos, reach, it.body_push or it.blast_push, it.person, who, it.melee and who or nil)
end
shared.cb.boom = boom -- the rival sets off its C4 with it
-- What a boom looks and sounds like (it.fx, it.blast_impulse), with no damage: online.lua plays
-- a friend's here.
-- CB's blast effect (BUILD 92cc6a0dd vnbugs 24-33 s: after a C4 a big dark square-edged smoke blotch on screen for
-- ~3 s). The engine's "demolition" smoke puffs are up to 2.5 m wide, the second layer near-black at 0.7, and a puff has
-- no depth fade, so where one cuts the ground or a wall it ends in a hard straight edge [theory; engine soft particles
-- are their own row]. Here the same effect with its smoke sliding along the world (collide: no puff sunk into the
-- ground or a wall), smaller and the dark layer lighter. Tunables: Inspector > Game settings > Blast smoke;
-- ON 0 = the engine's "demolition" (the before).
local BLAST = tune.table("blastFx", {
  ON = 1,
  -- (BUILD 322e12fe7 G721 PARTIAL: a faint dark straight-edged wedge at 28 s: a puff slid against a wall is cut by it
  -- along a straight line (smoke has no soft edge where it meets the world); smaller and fainter dark puffs: 0.6 -> 0.45,
  -- 0.35 -> 0.2)
  SMOKE_R = 0.45,      -- x the engine's puff radius
  DARK_OPACITY = 0.2,  -- the dark smoke layer (engine 0.7)
  DUST_OPACITY = 0.45, -- the light dust layer (engine 0.6)
}, "Blast smoke")
local blastMade, blastAs = false, nil
local function blastName()
  -- (KHY_OPTION_BLAST_FX=0: the engine's smoke, the before of G721's pictures)
  if BLAST.ON ~= 1 or khy.option("blast_fx") == "0" or not (fx and fx.define) then return "demolition" end
  -- G832 r2 (the puff's hard straight left edge was the same with the soft fade off and on): KHY_OPTION_SMOKE_COLLIDE=0
  -- lets the smoke pass through the world, to see whether that edge is puffs piled up where they hit something
  local smokeCollide = khy.option("smoke_collide") ~= "0"
  local now = string.format("%g %g %g %s", BLAST.SMOKE_R, BLAST.DARK_OPACITY, BLAST.DUST_OPACITY, tostring(smokeCollide))
  if blastAs == now then return blastMade and "cb_blast" or "demolition" end
  blastAs = now
  if not smokeCollide then print("items.lua: blast smoke does not collide (KHY_OPTION_SMOKE_COLLIDE=0, G832)") end
  local r = BLAST.SMOKE_R
  blastMade = fx.define("cb_blast", {
    description = "CB's demolition charge: the engine's, with its smoke sliding along the world, smaller and lighter",
    layers = {
      { kind = "glow", count = 6, speed = { 0, 0.5 }, spread = 180, colors = { { 30, 26, 20 } }, radius = { 1.4, 2.0 }, growth = 1.5, life = { 0.08, 0.14 } },
      { kind = "glow", count = 50, speed = { 2, 7 }, spread = 180, jitter = 0.3, colors = { { 14, 7, 2.5 } }, colorEnd = { 3, 0.6, 0.1 },
        radius = { 0.6, 1.1 }, growth = 1.4, life = { 0.35, 0.75 }, drag = 4, rise = 2 },
      { kind = "ring", count = 1, speed = { 0, 0 }, flat = true, colors = { { 7, 4, 2 } }, radius = { 0.3, 0.3 }, growth = 20,
        life = { 0.5, 0.5 }, thickness = 0.22 },
      { kind = "spark", collide = true, count = 70, speed = { 8, 20 }, spread = 80, colors = { { 9, 4.2, 1.2 } }, radius = { 0.015, 0.03 },
        life = { 0.5, 1.3 }, drag = 0.5, rise = -9.81, stretch = 0.05 },
      { kind = "flake", collide = true, count = 45, speed = { 5, 14 }, spread = 70,
        colors = { { 0.45, 0.38, 0.34 }, { 0.3, 0.27, 0.25 }, { 0.2, 0.18, 0.16 } },
        radius = { 0.04, 0.11 }, life = { 2.5, 3.5 }, drag = 0.25, rise = -9.81, spin = { -10, 10 }, flip = { -12, 12 }, shape = "shard" },
      { kind = "smoke", collide = smokeCollide, count = 30, delay = 0.05, speed = { 2, 5 }, spread = 85, jitter = 0.5, colors = { { 0.62, 0.58, 0.52 } },
        brightness = 0.12, radius = { 0.6 * r, 1.0 * r }, growth = 1.6, opacity = BLAST.DUST_OPACITY, life = { 2.5, 3.5 }, drag = 2.2, rise = 0.2 },
      { kind = "smoke", collide = smokeCollide, count = 24, delay = 0.15, speed = { 0.8, 2.5 }, spread = 60, up = true, jitter = 0.5,
        colors = { { 0.1, 0.09, 0.08 } }, colorEnd = { 0.4, 0.4, 0.4 }, brightness = 0.15, radius = { 0.6 * r, 1.0 * r }, growth = 1.5,
        opacity = BLAST.DARK_OPACITY, life = { 3.5, 5 }, drag = 1.4, rise = 1.1 },
    },
  }) and true or false
  if not blastMade then print("items.lua: cb_blast not made, the engine's demolition plays") end
  return blastMade and "cb_blast" or "demolition"
end
shared.cb.boomFx = function(pos, it)
  local explosive = not it.fx and it.blast_impulse >= 1e6 -- a charge, a grenade or a rocket (the hammer passes fx)
  if explosive then
    -- an explosion (Kees 2026-11-24): the demolition effect (fireball, chunks, dust; batch 35, else
    -- the plain explosion), a flash that lights the scene, the bang and the rubble falling after it
    if fx and not fx.play(blastName(), pos, { scale = 1.3 }) then fx.play("explosion", pos) end
    local flash = light and light.flash
    if flash then flash { pos = pos + Vec(0, 0.5, 0), color = Vec(1, 0.8, 0.55), intensity = 14, range = 18, seconds = 0.4 } end
    if audio then
      if not audio.event("explosion", { pos = pos }) then audio.impact(pos, "Stone", 1) end
      shared.cb.sfx("blast_thump", pos, 1) -- the low punch under the bang
      timer.Simple(0.4, function() audio.event("break.stone", { pos = pos }) end) -- the rubble tail
    end
  else
    if fx then fx.play(it.fx or "shockwave", pos) end
    shared.cb.sfx("ground_slam", pos, math.min(1, it.blast_impulse / 1e6), "Stone")
  end
  shared.cb.impact(explosive and "cb_blast" or "cb_hammer", pos, Vec(0, 1, 0), math.min(1, it.blast_impulse / 2e6))
end

-- A sledgehammer blow on the ground or a crate (Kees 2026-11-27: the down slam hurt the wielder and sent
-- out a shockwave). A blow, not an explosion: it breaks what it lands on, chips and dust fly from the spot
-- along the swing, people and crates right round the head are hit, and the one swinging it never is.
local function hammerGround(at, it, who, dir)
  local normal = at.normal or Vec(0, 1, 0)
  blast(at.pos, it.blast_radius, it.blast_impulse, it.blast_push, dir)
  if fx then
    fx.play("stone_chips", at.pos, { normal = normal, scale = 0.8 })
    fx.play("dust", at.pos, { normal = normal, scale = 0.8 })
  end
  local x = it.charged or 1
  if x > 1 and fx then fx.play("shockwave", at.pos, { normal = normal, scale = 0.5 * x }) end
  shared.cb.sfx("ground_slam", at.pos, math.min(1, 0.6 * x), "Stone")
  if x > 1 then shared.cb.sfx("blast_thump", at.pos, math.min(1, 0.35 * x)) end -- the low punch of a charged slam
  shared.cb.impact(x > 1 and "cb_hammer_charged" or "cb_hammer", at.pos, normal, math.min(1, 0.7 * x / 1.5), who)
  if shared.cb.attack then shared.cb.attack(who) end
  hook.Run("CbBlast", at.pos, it.radius_m or it.blast_radius * 2, it.body_push or it.blast_push, it.person, who, who)
end

local charges = {} -- placed C4: {pos, at, mark, inst, it, who}
shared.cb.charges = charges -- read only (the c4ride proof logs where they are)

local use = {}
-- A wall part takes hits_to_break sledgehammer hits (Kees 2026-11-24 22:47,
-- design/05 "How a wall breaks"): each hit chips stone and dust off it and
-- its crack grows; the last one bursts it, the pieces flying out away from
-- the hammer. Anything else (a crate, the ground) takes the hit at once.
local hammered = {} -- hammered spots: {at, hits, cracks = {decal ids}}
local function hammeredNear(at)
  for _, e in ipairs(hammered) do if (e.at - at):length() < K.SPOT_M then return e end end
end
local function hammerWall(at, normal, it, who, swing)
  -- hits count per spot, not per wall part (PC MVP24: the crosshair's ray
  -- met a neighbouring part or a cracked stone after a hit, so the count
  -- started again and the 5th hit never came): a hit within SPOT_M of an
  -- earlier one on this wall adds to it (Kees: hitting the same spot cracks it more)
  local h = hammeredNear(at)
  if not h then
    h = { hits = 0, cracks = {}, at = at }
    hammered[#hammered + 1] = h
  end
  h.at = h.at + (at - h.at) * (1 / (h.hits + 1)) -- the spot's middle
  local need = it.hits_to_break or 5
  -- Real cracks (Kees 2026-11-25: "actually fracture, not a cracking
  -- sticker"; engine rubble v6, breakable.hit / breakable.crack, docs/BREAKABLES.md
  -- "Cracks that grow, hit by hit"): each hit cuts the wall round the spot into
  -- real pieces and opens the crack deeper and wider; once it is through, the
  -- next hit throws the pieces out along the swing. No decal. (Plain lookup:
  -- rawget misses bindings behind __index; an older engine keeps the path below.)
  local engineHit = not shared.cb.wallBlast and breakable.hit -- a joiner online counts the hits itself (online.lua)
  if engineHit then
    -- hits_to_break counts the breaking hit too: the crack is through one hit before it
    -- a sledgehammer breach is about 1.2 m across (engine default 0.6 m, too small to walk through)
    -- spall: the share of the break-out that flies back at the hitter. 0 (Kees 2026-11-27: "it should
    -- go in the direction of where the force is going, not inwards"): every piece goes along the swing.
    -- the break-out: pieces pushed along the swing, gently (they tip out and fall with their weight, not fly)
    local x = it.charged or 1
    breakable.crack { hits = math.max(1, need - 1), burst = K.HAMMER_FALL_PUSH * math.sqrt(x),
      width = it.crack_width or 0.3, widen = it.crack_widen or 0.35, spot = K.SPOT_M,
      spall = it.crack_spall or 0 }
    -- a charged blow counts as x hits on the spot (2x = two hits, 2.5x = two and a half: the half carries to the next)
    h.carry = (h.carry or 0) + x
    local count = math.max(1, math.floor(h.carry + 1e-6))
    h.carry = h.carry - count
    local r
    for _ = 1, count do
      r = engineHit(at, swing or normal * -1, it.blast_impulse or 500000, 0.4) or r
      if not r or (r.flew or 0) > 0 then break end
    end
    if r then
      h.hits = r.hits or (h.hits + 1)
      local burst = (r.flew or 0) > 0
      if fx then
        fx.play("stone_chips", at, { normal = normal, scale = (0.6 + 0.15 * h.hits) * math.sqrt(x) })
        fx.play("dust", at, { normal = normal, scale = burst and 2.2 * math.sqrt(x) or (0.5 + 0.1 * h.hits) * math.sqrt(x) })
        if burst then fx.play("dust", at + (swing or normal * -1) * 0.6, { normal = Vec(0, 1, 0), scale = 1.6 }) end -- (where it falls)
      end
      shared.cb.sfx(burst and "wall_burst" or "wall_hit", at, math.min(1, (burst and 1.0 or 0.35 + 0.1 * h.hits) * x), "Stone")
      if x > 1 then shared.cb.sfx("blast_thump", at, math.min(1, 0.35 * x)) end -- the low punch of a charged blow
      if burst then timer.Simple(0.45, function() if audio then audio.event("break.stone", { pos = at }) end end) end -- the pieces landing
      local kind = burst and "cb_hammer_burst" or (x > 1 and "cb_hammer_charged" or "cb_hammer")
      shared.cb.impact(kind, at, normal, burst and 1 or math.min(1, (0.45 + 0.1 * h.hits) * x), who)
      print(string.format("sledgehammer: hit %d, crack %.0f%% through, %d pieces thrown", h.hits, (r.depth or 0) * 100, r.flew or 0))
      if burst then
        for i, e in ipairs(hammered) do if e == h then table.remove(hammered, i) break end end
        hook.Run("CbWallBurst", at, who)
        hook.Run("CbBlast", at, it.reach_m or 2, (it.burst_push or 7) * math.min(1, 0.5 * x), it.person, who, who) -- crates and bodies round it, not the wielder
      end
      return
    end
  end
  if fx then
    -- chips and dust spray back at the hitter, more as the crack grows (the engine's wall_crack
    -- effect, batch 35; before it, stone chips)
    if not fx.play("wall_crack", at, { normal = normal, scale = 0.8 + (it.crack_m or 0.3) + (it.crack_grow_m or 0.08) * h.hits }) then
      fx.play("stone_chips", at, { normal = normal, scale = 0.6 + 0.15 * h.hits })
    end
    fx.play("dust", at, { normal = normal, scale = 0.5 + 0.1 * h.hits })
  end
  h.hits = h.hits + (it.charged or 1)
  if h.hits < need then
    -- the wall really cracks a little further each hit: bonds break round the
    -- spot, nothing is thrown (crack_* in items.json; from the engine
    -- thread's hammer patch 2026-11-25)
    blast(at - normal * 0.05, (it.crack_m or 0.3) + (it.crack_grow_m or 0.08) * h.hits, it.crack_impulse or 1.5e5, 0)
    if decal then
      local id = decal.place("crack", at, { normal = normal, size = 0.8 + 0.4 * h.hits, angle = h.hits * 1.3 }) -- untinted: the dark split and its pale chipped edges show (engine rubble v4)
      if id then h.cracks[#h.cracks + 1] = id end
    end
    shared.cb.sfx("wall_hit", at, 0.35 + 0.1 * h.hits, "Stone")
    shared.cb.impact("cb_hammer", at, normal, math.min(1, 0.45 + 0.1 * h.hits), who)
    print(string.format("sledgehammer: hit %d of %d on a wall part", h.hits, need))
    return
  end
  -- the last hit: the cracks go with the stones, which burst out
  if decal then for _, id in ipairs(h.cracks) do decal.remove(id) end end
  for i, e in ipairs(hammered) do if e == h then table.remove(hammered, i) break end end
  print(string.format("sledgehammer: hit %d of %d, the wall part bursts", h.hits, need))
  hook.Run("CbWallBurst", at, who)
  -- just inside the face it was hit on, so the stones go out the far side
  -- and round the hammer; dust and stone, no fireball
  if fx and not fx.play("wall_crack", at, { normal = swing or normal * -1, scale = 2 }) then fx.play("stone_chips", at, { normal = normal * -1, scale = 2.2 }) end
  boom(at - normal * 0.08, { blast_impulse = it.burst_impulse or 2e6, blast_radius = it.burst_radius or 1.0,
    blast_push = K.HAMMER_FALL_PUSH * math.sqrt(it.charged or 1), radius_m = it.reach_m, person = it.person, fx = "dust", melee = true }, who, swing or normal * -1)
end
-- What a swing hits (Kees 2026-11-24, TASKS 1.39): the first thing along
-- the crosshair's ray, if it is within the tool's reach of the chest; nil =
-- an empty swing. Returns hit {pos, normal, part?}, wall (a wall part, or
-- nil) and the aim's direction.
local function strikeTarget(person, reach)
  local chest = person.pos() + Vec(0, 1.2, 0)
  local eye, dir = person.eye()
  local from = eye + dir * math.max(0, (chest - eye):dot(dir)) -- from beside the body, not behind it
  local far = reach + 1.5
  local hit = physics.raycast(from, dir, far)
  local wall = shared.cb.rayParts and shared.cb.rayParts(from, dir, far) or nil
  if wall and wall.inside then wall = nil end
  if wall and hit and (hit.pos - from):length() < wall.distance - 0.05 then wall = nil end -- something in front of it
  local at = wall or hit
  if at and (at.pos - chest):length() > reach + 0.3 then at, wall = nil, nil end
  return at, wall, dir
end
-- Where the head lands: the wall spot being hammered, a cracked stone of
-- it, or anything else (taken at once).
local function sledgeLands(person, it, at, wall, dir, x)
  x = x or 1
  if x > 1.01 then
    -- a charged blow: the same hammer, x times the force (the charge, K.HAMMER_*)
    local strong = setmetatable({ blast_impulse = (it.blast_impulse or 5e5) * x, blast_push = (it.blast_push or 2.5) * x,
      person = (it.person or 15) * x, charged = x }, { __index = it })
    it = strong
  end
  -- what the head hits sounds like it (Kees 9 Dec 20:05: "the wall should sound like ... metal hitting concrete ... a
  -- character ... like hitting plastic or wood"): a layer for the surface over the blow's own thump
  local k = math.min(1, 0.55 * x)
  local spot = (wall and wall.pos) or (at and at.pos)
  if spot and audio then
    local body = false
    local function near(other)
      local f = other.id ~= person.id and other.pos and other.pos()
      if f and (Vec(f.x, math.max(f.y, math.min(f.y + 1.8, spot.y)), f.z) - spot):length() < 0.9 then body = true end
    end
    for _, other in pairs(shared.cb.people or {}) do near(other) end
    if shared.cb.eachFriend then shared.cb.eachFriend(near) end
    if body then
      if not (audio.event and audio.event("cb.hammer.body", { pos = spot, volume = 0.6 + 0.4 * k })) then
        audio.impact(spot, "Plastic", k); audio.impact(spot, "Wood", 0.6 * k)
      end
    elseif wall or hammeredNear(spot) then
      if not (audio.event and audio.event("cb.hammer.concrete", { pos = spot, volume = 0.6 + 0.4 * k })) then audio.impact(spot, "Stone", k) end
      audio.impact(spot, "Metal", 0.45 * k) -- the steel head's ring on it
    else
      audio.impact(spot, "Dirt", k)
    end
  end
  if wall then
    hammerWall(wall.pos, wall.normal, it, person.id, dir)
  elseif at and hammeredNear(at.pos) then
    -- a cracked stone of a spot being hammered (it stands proud of the wall
    -- now): still that spot's next hit (PC MVP24: it was a fresh hit, so no burst)
    hammerWall(at.pos, at.normal or dir * -1, it, person.id, dir)
  elseif at then
    hammerGround(at, it, person.id, dir)
  end
  -- someone in front of the head when it comes down (Kees 10 Dec 17:01: "the sledgehammer doesn't do damage anymore"):
  -- the spot is aimed when the swing starts, 0.6 s before it lands, so a player who stood there and moved, or one the
  -- aim ray missed, took nothing. Now: the nearest one within reach in front of the swinger, now, takes the blow too
  -- (once: not when the blast at the spot reaches them already).
  local me = person.pos()
  local f = person.facing()
  f = Vec(f.x, 0, f.z):length() > 0.01 and Vec(f.x, 0, f.z):normalized() or Vec(0, 0, 1)
  local reach = (it.reach_m or 2.2) + 0.4
  local radius = it.radius_m or (it.blast_radius or 1) * 2
  -- (players, the rival and the buddies: PC check 12 Dec, a parked rival in front took nothing, only players were looked at)
  local victim, victimAt, best = nil, nil, nil
  local function consider(id, o, team)
    if id == person.id or not o then return end
    if team and team == person.team then return end -- (not your own buddies)
    local to = Vec(o.x - me.x, 0, o.z - me.z)
    local d = to:length()
    if d < reach and d > 0.05 and to:normalized():dot(f) > 0.45 and math.abs(o.y - me.y) < 1.6 then
      local fromSpot = spot and (o + Vec(0, 1, 0) - spot):length() or 1e9
      if fromSpot >= radius and (not best or d < best) then victim, victimAt, best = id, o, d end
    end
  end
  shared.cb.each(function(other) consider(other.id, other.pos(), nil) end)
  if shared.cb.eachFriend then shared.cb.eachFriend(function(other) consider(other.id, other.pos(), nil) end) end
  local r = shared.cb.rival and shared.cb.rival()
  if r and r.pos and r.pos.y > -50 then consider("rival", r.pos, (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue")) end
  for _, a in ipairs(shared.cb.allies and shared.cb.allies() or {}) do consider(a.id, a.pos, a.team) end
  if victim then
    local chest = victimAt + Vec(0, 1.0, 0)
    hook.Run("CbBlast", chest - f * 0.3, 1.0, it.body_push or it.blast_push, it.person, person.id, person.id)
    print(string.format("items: %s's sledgehammer hits %s", person.id, victim))
  end
end
local landing = {} -- person id -> {it, at, wall, dir, waited, x}: a shared two-handed swing on its way
local swingX = {} -- person id -> the next swing's force (the charge, below); 1 when not set
local hammerCharge, hammerForce -- (set with useHeld below)
-- style: nil = the main swing (horizontal, from the top hand's side), "overhead"
-- = the alt fire (Kees 2026-11-25: back arched, over the head, down onto the spot)
-- The swing's clip: the first one the body's clip set has (UAL2's heavy two-hand swing with the pack, else UAL1's)
-- Each weapon's clip is a pick list in the editor (Inspector, game row: weapon_clip.*), so Kees and Claude can
-- go through them one by one in the pose session (Kees 9 Dec 20:10). The second name is the fallback when the
-- body's clip set lacks the pick (UAL1 only: no UAL2 pack).
local WEAPON_CLIPS = {
  { "sledge", "Sword_Heavy_A", "Sword_Attack", "Sledgehammer swing",
    { "Sword_Heavy_A", "Sword_Heavy_B", "Sword_Heavy_C", "Sword_Heavy_D", "Sword_GroundPound", "Sword_Regular_C", "Sword_Attack", "TreeChopping_Loop", "Mining_Loop" } },
  { "meteor", "Throw", "Punch_Cross", "Meteor hammer lash",
    { "Throw", "OverhandThrow", "Sword_Regular_A", "Sword_Light_B", "Melee_Hook", "Punch_Cross" } },
  { "star", "Melee_Hook", "Punch_Cross", "Morning star hit",
    { "Melee_Hook", "Sword_Regular_A", "Sword_Regular_B", "Sword_Light_A", "Sword_Light_C", "Sword_Heavy_B", "Punch_Cross" } },
  { "pistol", "Pistol_Shoot", "Punch_Cross", "Pistol shot (Kees 9 Dec 20:19: Pistol_Shoot)",
    { "Pistol_Shoot", "OverhandThrow", "Spell_Simple_Shoot", "Punch_Cross" } },
  { "gun", "none", "none", "SMG / shotgun shot (none: the held aim only)",
    { "none", "Pistol_Shoot", "Spell_Simple_Shoot" } },
  { "grenade", "OverhandThrow", "Punch_Cross", "Grenade throw",
    { "OverhandThrow", "Throw", "Spell_Simple_Shoot", "Punch_Cross" } },
  { "throw", "Throw", "Punch_Cross", "C4 / item lob",
    { "Throw", "OverhandThrow", "Spell_Simple_Shoot", "Punch_Cross" } },
  { "place", "Interact", "Punch_Jab", "C4 place / detonate",
    { "Interact", "PickUp_Table", "Fixing_Kneeling", "Punch_Jab" } },
}
local weaponClip = {}
local fireLock = {} -- pid -> true: use is the crate's / the cart's until it is let go
-- person id -> the arms' gun layer is on (the pistol in hand). Every player starts marked as posed, so the first frame
-- of a match takes the layer off: the body (C++) outlives this script, and a new match (cb.restart, every script
-- loaded again) began empty-handed with the last match's pistol aim still on (G587 vnbugs, BUILD 322e12fe7)
local gunPosed = { p1 = true, p2 = true, p3 = true, p4 = true }
tune.text("weapon_clip.pistol_idle", "low", "Pistol held (not aiming)", "low: Pistol_Idle_Loop; aim: always the aim pose", { "low", "aim" })
for _, w in ipairs(WEAPON_CLIPS) do
  local key, default, fallback, label, choices = w[1], w[2], w[3], w[4], w[5]
  local list = { default, fallback }
  weaponClip[key] = list
  list[1] = tune.text("weapon_clip." .. key, default, label, "The clip this weapon plays (first one the body has; else " .. fallback .. ")", choices)
end
-- The clips now: the editor's pick read each time, so a change shows on the next swing.
local function clipsFor(key)
  local list = weaponClip[key]
  local v = tune.get("weapon_clip." .. key)
  if type(v) == "string" and v ~= "" then list[1] = v end
  return list
end
shared.cb.weaponClips = clipsFor
local SLEDGE_CLIPS = clipsFor("sledge")
shared.cb.sledgeClips = SLEDGE_CLIPS
local function sledgeSwing(person, it, style)
  local from = person.pos() + Vec(0, 1.2, 0)
  local at, wall, dir = strikeTarget(person, it.reach_m)
  local flat = Vec(dir.x, 0, dir.z)
  flat = flat:length() > 0.01 and flat:normalized() or person.facing()
  if K.HAMMER_CLIP ~= 0 and person.strike then
    -- the clip plays on the arms in front of him, timed so the head is fastest at hit_at; the hit lands then
    local hitAt = it.hit_at or 0.5
    person.strike(clipsFor("sledge"), { hitAt = hitAt, face = flat })
    landing[person.id] = { it = it, at = at, wall = wall, dir = dir, waited = 0, x = swingX[person.id] or 1, clipAt = hitAt }
    hook.Run("CbMelee", from, flat, it.reach_m, it.person, it.blast_push, person.id)
    return
  end
  local target = at and at.pos or nil
  local face = at and at.normal and at.normal * -1 or nil
  if person.swing { seconds = K.HAMMER_SWING_S, hitAt = K.HAMMER_HIT_AT, target = target, face = face, style = style or "side",
                   stay = 0.4, stayTurn = 25 } then
    -- the hit lands when the swing itself reaches hitAt (it may step up first): the Think hook below
    landing[person.id] = { it = it, at = at, wall = wall, dir = dir, waited = 0, x = swingX[person.id] or 1, hitAt = K.HAMMER_HIT_AT }
    hook.Run("CbMelee", from, flat, it.reach_m, it.person, it.blast_push, person.id)
  end
end
use.sledgehammer = function(person, it) sledgeSwing(person, it) end
-- Alt fire (right mouse / left trigger, the engine's "aim"): none now. The sledgehammer's overhead swing went
-- (Kees 2026-12-09: LT is aim, and the charged blow is the big hit). Kept so callers (proofs, online) still work.
shared.cb.altFire = function(pid) return false end
hook.Add("Think", "cb.items.landing", function(dt)
  for pid, l in pairs(landing) do
    l.waited = l.waited + dt
    local person = shared.cb.people[pid]
    local s = (person and not l.clipAt) and person.swinging() or nil
    local due = l.clipAt and l.waited >= l.clipAt
    if l.charging then l.waited = 0 end -- (waiting in the wind-up: the hit comes after the let go)
    if not l.charging and (due or (not l.clipAt and ((type(s) == "number" and s >= (l.hitAt or l.it.hit_at or 0.5)) or s == nil)) or l.waited > 6) then
      landing[pid] = nil
      if person then sledgeLands(person, l.it, l.at, l.wall, l.dir, l.x) end
    end
  end
end)
-- The guns (2026-11-27: handgun, SMG, shotgun, each with its own feel), all from
-- data/items.json: pellets (shots a pull), spread_deg (how far each strays from the
-- crosshair), every_s (fire rate), auto (holding fire keeps shooting), knock (how hard a
-- hit person or the rival is shoved), recoil (camera kick), sound / pitch / volume.
-- The sounds are the game's own gun recordings (Shapeforms' Sci Fi Weapons preview):
-- there are no Synty sound files in the library.
local GUN_SOUNDS = "assets/sounds/Shapeforms Audio Free Sound Effects/Shapeforms Audio Free Sound Effects/Sci Fi Weapons Cyberpunk Arsenal Preview/AUDIO/"
local gunSounds = {}
local function gunSound(file, at, pitch, volume)
  if not audio then return end
  if file and audio.sound then
    if gunSounds[file] == nil then gunSounds[file] = audio.sound(GUN_SOUNDS .. file) or false end
    if gunSounds[file] then
      audio.play(gunSounds[file], { pos = at, volume = volume or 1, pitch = (pitch or 1) * (0.95 + math.random() * 0.1), range = 70 })
      return
    end
  end
  if not (audio.event and audio.event("gun.pistol", { pos = at })) then audio.impact(at, "Metal", 0.7) end
end
shared.cb.gunSound = gunSound
-- each gun's shot kind is a tunable (EDITOR-FIRST): sound.kind_<item>, default its items.json "sfx"
for key, it in pairs(items) do
  if type(it) == "table" and it.rounds then
    it.shotKind = "sound.kind_" .. key
    tune.text(it.shotKind, it.sfx or "", "Shot sound kind: " .. key, "A data/sfx.json kind for this gun's shot (empty: its own sound file)", nil)
  end
end
-- a direction up to `deg` degrees off `dir`, evenly over the cone
local function spread(dir, deg)
  if not deg or deg <= 0 then return dir end
  local side = dir:cross(Vec(0, 1, 0))
  side = side:length() > 0.01 and side:normalized() or Vec(1, 0, 0)
  local up = side:cross(dir):normalized()
  local r = math.tan(math.rad(deg)) * math.sqrt(math.random())
  local a = math.random() * 2 * math.pi
  return (dir + side * (math.cos(a) * r) + up * (math.sin(a) * r)):normalized()
end
local function gun(person, it, clipKey)
  local from, aim = person.eye()
  local start = from + aim * 1.0
  local muzzle = person.pos() + person.facing() * 0.6 + Vec(0, 1.3, 0)
  if fx then fx.play("muzzle_flash", muzzle, { normal = aim, scale = it.flash or 1 }) end
  -- a gun with an sfx kind (data/sfx.json: the pistol's real handgun + thump, Kees 9 Dec "a 1911") plays it when
  -- the library has every layer; else its own file
  local kind = it.shotKind and tune.get(it.shotKind) or ""
  if not (type(kind) == "string" and kind ~= "" and shared.cb.sfxFull and shared.cb.sfxFull(kind) and shared.cb.sfx(kind, muzzle, it.volume or 1)) then
    gunSound(it.sound, muzzle, it.pitch, it.volume)
  end
  local clips = clipsFor(clipKey or "gun")
  -- Pistol_Shoot plays on the arms' gun layer (over the aim pose, back to it after); another pick is a strike
  if clips[1] == "Pistol_Shoot" and person.gunOnce and person.gunOnce("shoot") then -- (the layer took it)
  elseif clips[1] ~= "none" and person.strike then
    person.strike(clips, { rate = 1.0, face = Vec(aim.x, 0, aim.z) })
  end
  -- the kick (data/impact.json): a shotgun's pellets shake and streak the view, a handgun only ticks it
  if (it.recoil or 0) > 0 then
    shared.cb.impact((it.pellets or 1) > 1 and "cb_shotgun" or "cb_bullet", muzzle, aim * -1, math.min(1, it.recoil * 5), person.id)
  end
  for _ = 1, it.pellets or 1 do
    local dir = spread(aim, it.spread_deg)
    local hit = physics.raycast(start, dir, it.range_m)
    if hit then
      blast(hit.pos, it.blast_radius, it.blast_impulse, it.blast_push)
      if fx then fx.play("sparks", hit.pos, { normal = hit.normal }) end
    end
    -- CbShot(at, dir, damage, who, from, knock): the shot's line from `from` to `at`
    -- (where it hit, or its range's end on a miss); people, the rival and the
    -- drone on that line are hit (slap.lua, rival.lua, drone.lua), shoved by knock
    hook.Run("CbShot", hit and hit.pos or start + dir * it.range_m, dir, it.person, person.id, start, it.knock)
  end
  if shared.cb.attack then shared.cb.attack(person.id) end
end
use.pistol = function(person, it) return gun(person, it, "pistol") end
use.smg = gun
use.shotgun = gun
-- The impact grenade (Kees 2026-11-23, D41): it goes off where it first
-- hits, half as strong as a C4 on walls and half as strong on people.
local throwCharge = {} -- person id -> the charge 0..1 of the throw being let go (the Think below, Kees 9 Dec: the arc)
use.grenade = function(person, it)
  local _, dir = person.eye()
  local at = shared.cb.throwFrom and shared.cb.throwFrom(person) or (person.pos() + Vec(0, 1.5, 0) + person.facing() * 0.6)
  person.strike(clipsFor("grenade"), { rate = 1.4, face = Vec(dir.x, 0, dir.z) })
  if audio and audio.event then pcall(audio.event, "weapon.swing", { pos = at, volume = 0.6 }) end -- the throw's whoosh
  local k = throwCharge[person.id]
  local v = (k and shared.cb.throwVel) and shared.cb.throwVel(person, k) or (dir + Vec(0, 0.25, 0)):normalized() * it.throw_speed
  shared.cb.throwC4(at, v, it, person.id, true)
end
-- C4 as in the destruction demo (task 132, Kees 2026-11-23, D39): aimed at
-- a wall within reach it is stuck on by hand; further away it is thrown and
-- sticks where it first lands (a wall, the floor, a crate). Q (pad D-pad up) sets
-- off all of yours (timer_s > 0 in items.json: also by itself after that long).
-- The nearer of the physics ray and the standing house / wall parts (arena.lua).
local function firstHit(from, dir, maxDist)
  local a = physics.raycast(from, dir, maxDist)
  local b = shared.cb.rayParts and shared.cb.rayParts(from, dir, maxDist) or nil
  if a and b then return ((a.pos - from):length() <= b.distance) and a or b end
  return a or b
end

local flying = {} -- thrown C4: {pos, vel, it, who, inst, mark, spin, gravity, rocket}
local GRAVITY = 9.81
-- impact = true: it goes off where it hits (the impact grenade) instead of sticking.
-- how (optional): {model, gravity, rocket}; a rocket flies nose first, no spin.
shared.cb.throwC4 = function(from, velocity, it, who, impact, how)
  how = how or {}
  local m = model(how.model or it.model)
  local f = { pos = from, vel = velocity, it = it, who = who, spin = 0, impact = impact,
    gravity = how.gravity or GRAVITY, rocket = how.rocket,
    inst = m and models.spawn(m, { pos = from }) or nil }
  if not f.inst then
    f.mark = physics.box { pos = from, size = Vec(0.25, 0.1, 0.18), color = Vec(0.85, 0.75, 0.45), static = true }
  end
  flying[#flying + 1] = f
end
-- Where the crosshair points: the camera's ray, started past the person so
-- it can't find their own body.
local function aimPoint(person, range)
  local eye, dir = person.eye()
  local skip = math.max(0, (person.pos() + Vec(0, 1.2, 0) - eye):dot(dir)) + 0.5
  local from = eye + dir * skip
  local hit = firstHit(from, dir, range)
  -- nothing (the sky): a point 12 m out along the aim, so it isn't thrown blind
  return hit and hit.pos or (from + dir * 12), dir
end

-- The bazooka (Kees voice notes 2026-11-24, TASKS 1.34, design/05 row
-- "Bazooka (RPG)"): a rocket flies where the crosshair points, fast and
-- nearly straight, and goes off where it first hits. Strong on walls, it
-- throws bodies but hardly hurts (an AS item: throw replaces kill).
use.bazooka = function(person, it)
  local target, dir = aimPoint(person, it.range_m or 80)
  local from = person.pos() + Vec(0, 1.45, 0) + person.facing() * 0.7
  local aim = (target - from):length() > 0.5 and (target - from):normalized() or dir
  print(string.format("bazooka: %s fires from %.1f %.1f %.1f toward %.1f %.1f %.1f", person.id, from.x, from.y, from.z, target.x, target.y, target.z))
  if fx then fx.play("muzzle_flash", from, { normal = aim, scale = 2 }) end
  if fx then fx.play("dust", from - aim * 1.2, { normal = aim * -1, scale = 1 }) end -- the back blast
  -- the launch: a deep thump and the rocket's whoosh (2026-11-27)
  gunSound(it.launch_sound, from, it.launch_pitch or 0.5, 1.4)
  if audio and audio.event then pcall(audio.event, "weapon.swing", { pos = from, volume = 0.9 }) end
  shared.cb.impact("cb_launch", from, aim * -1, 1, person.id)
  shared.cb.throwC4(from, aim * (it.rocket_speed or 28), it, person.id, true,
    { model = it.rocket_model, gravity = it.rocket_gravity or 1.5, rocket = true })
  if shared.cb.attack then shared.cb.attack(person.id) end
end

-- A chain weapon's head: its Synty model (head_model in items.json, tinted
-- head_tint, scaled head_scale) moved each frame, or a dark ball standing in
-- without the pack. Keep the returned record; pass it back each frame.
local function headAt(rec, it, p, yaw)
  rec = rec or {}
  if rec.ball then physics.remove(rec.ball); rec.ball = nil end
  local m = model(it.head_model)
  if m then
    if not rec.inst then
      rec.inst = models.spawn(m, { pos = p })
      -- never faded by the camera (G554, BUILD 1bad4bd02: the whirl's wheel at your right side is between the camera and
      -- you, so the camera fade took the head away in most frames; it is held, like a tool in the hand)
      if rec.inst and models.seeThrough then pcall(models.seeThrough, rec.inst, false) end
      if rec.inst and it.head_tint then models.tint(rec.inst, Vec(it.head_tint[1], it.head_tint[2], it.head_tint[3])) end
    end
    if rec.inst then models.move(rec.inst, p, yaw or 0, it.head_scale or 1) return rec end
  end
  rec.ball = physics.sphere { pos = p, radius = 0.16, static = true, color = Vec(0.35, 0.33, 0.32) }
  return rec
end
local function headGone(rec)
  if not rec then return end
  if rec.ball then physics.remove(rec.ball) end
  if rec.inst then models.remove(rec.inst) end
end

-- A chain from `a` to `b`: links of models/chain_link.obj (our own mesh,
-- tools/make_chain_link.py) every CHAIN_PITCH m, each second one turned a
-- quarter round the chain so they hang through each other (TASKS 1.35: they
-- were small balls, made and removed as bodies each frame). The instances
-- are kept in `rec.links` and moved; the spare ones hide. Without the link
-- mesh (or models.aim, an older engine) it draws nothing.
local CHAIN_PITCH = 0.04
local linkModel = models and models.aim and models.load("models/chain_link.obj") or nil
local function chainAt(rec, a, b)
  rec = rec or {}
  rec.links = rec.links or {}
  if not linkModel then return rec end
  local d = b - a
  local len = d:length()
  local n = math.max(0, math.min(240, math.floor(len / CHAIN_PITCH)))
  local fwd = len > 1e-4 and d * (1 / len) or Vec(0, 0, 1)
  local side = fwd:cross(Vec(0, 1, 0))
  if side:length() < 1e-3 then side = Vec(1, 0, 0) end
  side = side:normalized()
  local up = side:cross(fwd)
  for i = 1, n do
    local l = rec.links[i]
    if not l then
      l = models.spawn(linkModel, { pos = a })
      if l and models.seeThrough then pcall(models.seeThrough, l, false) end -- (held: never faded, as the head above)
      rec.links[i] = l
    end
    if l then
      models.visible(l, true)
      models.aim(l, a + fwd * ((i - 0.5) * CHAIN_PITCH), fwd, i % 2 == 0 and up or side)
    end
  end
  for i = n + 1, #rec.links do models.visible(rec.links[i], false) end
  return rec
end
local function chainGone(rec)
  if not rec or not rec.links then return end
  models.remove(rec.links)
  rec.links = {}
end

-- The meteor hammer (Kees voice notes 2026-11-24, TASKS 1.35; reworked Kees 9 Dec 19:37: "it doesn't even hit ... when
-- you hold shoot, you will spin it around ... when you let go, you will do the last motion to hit the player at
-- distance, and it should be physical, so it should hit and bounce off ... a very skill based weapon ... nice chain
-- animations"). A heavy ball on a chain:
--   - hold fire: it whirls round you at waist height, faster the longer you hold (up to spin_s); the whirling ball
--     knocks back whoever it touches (a light hit)
--   - let go: the last lash flings the ball toward the crosshair as a real physics ball (physics.sphere, bounce): it
--     flies, hits, bounces off walls and bodies, the chain pulls it up short at chain_m; a hit hurts by how fast the
--     ball was going (it.person at full speed), so timing and aim are the skill
--   - then the chain reels it back to the hand (or fire again reels it at once)
-- The chain is a rope of points (verlet) between the hand and the ball, drawn link by link, so it sags and swings.
-- Tunables: Inspector > Game settings > Meteor hammer.
local MH = tune.table("meteor_hammer", {
  -- (the whirl's size is Flail whirl's METEOR_R since G554)
  SPIN_MIN = 7,       -- rad/s at the start of the whirl
  SPIN_MAX = 15,      -- rad/s at full speed (spin_s held)
  SPIN_HIT = 0.25,    -- share of it.person a whirling ball deals to whoever it touches
  LASH_MIN = 9,       -- m/s the lash flings the ball, a short whirl
  LASH_MAX = 19,      -- m/s at full speed
  LASH_UP = 0.12,     -- share of the lash going up (a flatter or a higher throw)
  BOUNCE = 0.45,      -- how much the ball bounces off what it hits
  HIT_SPEED = 4,      -- m/s: slower than this the ball no longer hurts
  FULL_SPEED = 16,    -- m/s: this fast or more, a hit does all of it.person
  OUT_S = 1.3,        -- s out before the chain reels it in by itself
  REEL_S = 0.35,      -- s the reel back to the hand takes
  LINKS = 12,         -- rope points of the chain
}, "Meteor hammer")
local meteor = {} -- person id -> {spin = {since, angle}, ball = {body, ...}, reel, rope = {points}, head, chains}

-- The whirl of both flails (G554, Kees 10 Dec 21:57: "the hand rotating in a circling motion and the meteor hammer or
-- the morning star rotating ... with the arm ... like a spinning wheel ... not spinning on top of you"): a wheel at
-- the right side, upright, along the way you face; the right hand goes round a small circle (player.reach) and the
-- chain points out from the hand along the same spoke, so the flail turns with the arm.
-- Tunables: Inspector > Game settings > Flail whirl.
local WHIRL = tune.table("flail_whirl", {
  SIDE_M = 0.3,       -- m: the wheel's centre right of your middle (the right shoulder)
  UP_M = 1.4,         -- m: the wheel's centre above the feet
  FWD_M = 0.15,       -- m: the wheel's centre ahead of you
  ARM_R = 0.3,        -- m: the hand's circle
  OUT_DEG = 12,       -- degrees the wheel leans out, so the flail clears your leg
  FORWARD = 1,        -- 1: over the top going forward (the lash leaves going forward); -1 the other way round
  REACH_W = 0.85,     -- how much the hand follows the circle over the clip (player.reach weight)
  METEOR_R = 1.15,    -- m: the meteor hammer's chain out from the hand while it whirls
  STAR_R = 0.9,       -- m: the morning star's chain out from the hand while it whirls
  DRAWN_HAND = 1,     -- 1: the chain starts at the drawn fist (player.hand); 0: at the circle's point the hand is sent to
}, "Flail whirl")
-- where the chain leaves the hand: the drawn fist when it is near the wheel's point (G554, BUILD 92cc6a0dd: the hand
-- follows the circle at REACH_W and lags it, so a chain from the circle's point hung off the fist in the stills)
local function fistAt(person, want)
  if WHIRL.DRAWN_HAND ~= 1 or not person.hand then return want end
  local ok, at = pcall(person.hand, "right")
  if ok and at and (at - want):length() < 0.6 then return at end
  return want
end
-- the wheel at angle `a` (0 = straight up): the hand, the spoke's direction and the way it moves round
local function whirlAt(person, a)
  local f = person.facing(); f = Vec(f.x, 0, f.z)
  f = f:length() > 0.01 and f:normalized() or Vec(0, 0, 1)
  local right = Vec(-f.z, 0, f.x)
  local up = Vec(0, 1, 0)
  local centre = person.pos() + up * WHIRL.UP_M + right * WHIRL.SIDE_M + f * WHIRL.FWD_M
  local lean = math.rad(WHIRL.OUT_DEG)
  local fw = WHIRL.FORWARD >= 0 and 1 or -1
  local spoke = (f * (math.sin(a) * fw) + up * math.cos(a)) * math.cos(lean) + right * math.sin(lean)
  local along = (f * (math.cos(a) * fw) - up * math.sin(a)) * math.cos(lean)
  local hand = centre + spoke * WHIRL.ARM_R
  if person.reach then person.reach(hand, { hand = "right", hold = 0.1, weight = WHIRL.REACH_W }) end
  return hand, spoke, along
end

local function handOf(person) return person.pos() + Vec(0, 1.15, 0) + person.facing() * 0.25 end
local function chainLen(it) return it.chain_m or 7 end

-- the rope: points from the hand to the ball; each step they fall, keep their swing, and are pulled back to at most
-- one segment apart (only stretched, never pushed: a chain goes slack)
local function ropeStep(m, hand, ball, len, dt)
  local n = math.max(3, math.floor(MH.LINKS))
  local r = m.rope
  if not r or #r ~= n + 1 then
    r = {}
    for i = 0, n do local u = i / n; r[i + 1] = { p = hand + (ball - hand) * u, q = hand + (ball - hand) * u } end
    m.rope = r
  end
  local g = Vec(0, -9.81 * dt * dt, 0)
  for i = 2, n do
    local pt = r[i]
    local v = (pt.p - pt.q) * 0.96
    pt.q = pt.p
    pt.p = pt.p + v + g
  end
  r[1].p, r[1].q = hand, hand
  r[n + 1].p, r[n + 1].q = ball, ball
  local seg = math.max(0.02, len / n)
  for _ = 1, 6 do
    for i = 1, n do
      local a, b = r[i], r[i + 1]
      local d = b.p - a.p
      local l = d:length()
      if l > seg and l > 1e-5 then
        local fix = d * ((l - seg) / l)
        if i == 1 then b.p = b.p - fix
        elseif i == n then a.p = a.p + fix
        else a.p = a.p + fix * 0.5; b.p = b.p - fix * 0.5 end
      end
    end
  end
  -- G554 (BUILD 18d740028: about 15.5 s the chain ran from the hand down through the floor): the links fell with
  -- nothing under them. The ground under the hand holds them up (one ray a frame).
  local hit = physics.raycast(hand + Vec(0, 0.1, 0), Vec(0, -1, 0), 3)
  if hit and hit.pos then
    local floor = hit.pos.y + 0.03
    for i = 2, n do
      local pt = r[i]
      if pt.p.y < floor then pt.p = Vec(pt.p.x, floor, pt.p.z); pt.q = Vec(pt.q.x, math.max(pt.q.y, floor), pt.q.z) end
    end
  end
end
local function ropeDraw(m)
  m.chains = m.chains or {}
  local r = m.rope
  if not r then return end
  for i = 1, #r - 1 do m.chains[i] = chainAt(m.chains[i], r[i].p, r[i + 1].p) end
end
local function ropeGone(m)
  for _, c in ipairs(m.chains or {}) do chainGone(c) end
  m.chains, m.rope = nil, nil
end
local function ballGone(m)
  if m.ball and m.ball.body then pcall(physics.remove, m.ball.body) end
  m.ball = nil
end
local function allGone(m)
  ballGone(m)
  headGone(m.head); m.head = nil
  ropeGone(m)
  m.spin, m.reel = nil, nil
end

-- a hit at `at`: hurts and pushes by the ball's speed (boom: people, buddies, the rival, crates, props, walls)
local function meteorHit(person, it, at, vel, share)
  local speed = vel:length()
  local k = math.min(1, math.max(0, (speed - MH.HIT_SPEED) / math.max(0.1, MH.FULL_SPEED - MH.HIT_SPEED))) * (share or 1)
  if k <= 0.02 then return end
  local dir = speed > 0.01 and vel / speed or person.facing()
  boom(at, { blast_impulse = (it.blast_impulse or 6e5) * k, blast_radius = it.blast_radius or 0.8,
    blast_push = (it.blast_push or 6) * k, radius_m = 0.75, person = (it.person or 20) * k, body_push = (it.body_push or 8) * k,
    fx = "dust", melee = true }, person.id, dir)
  shared.cb.sfx("metal_hit", at, 0.4 + 0.6 * k, "Metal")
  print(string.format("meteor hammer: %s hits at %.1f m/s (%.0f%%)", person.id, speed, k * 100))
end
-- someone other than `pid` within reach of the ball (their body from the feet to 1.8 m up)
local function bodyNear(pid, at, r)
  for id, other in pairs(shared.cb.people or {}) do
    if id ~= pid and other.pos then
      local f = other.pos()
      if f then -- (a buddy that is out has no place)
        local y = math.max(f.y, math.min(f.y + 1.8, at.y))
        if (Vec(f.x, y, f.z) - at):length() < r then return other end
      end
    end
  end
end

use.meteor_hammer = function(person, it)
  local m = meteor[person.id] or {}
  meteor[person.id] = m
  if m.ball then m.reel = m.reel or { t = 0, from = physics.position(m.ball.body) or handOf(person) }; return false end -- out: fire reels it in
  if m.reel then return false end
  m.spin = { since = khy.time(), angle = math.pi } -- from hanging down
  return false -- it flies on letting go (below)
end
-- For filmed proofs: whirl as if fire were held for `seconds`, then let go.
shared.cb.meteorAs = function(pid, seconds)
  local person = shared.cb.people[pid]
  local m = meteor[pid] or {}
  meteor[pid] = m
  if m.ball or m.reel or not person then return false end
  m.spin = { since = khy.time(), angle = math.pi, releaseAt = khy.time() + (seconds or 1) }
  return true
end

local function lash(person, it, m, p, spinK)
  -- the last motion: toward the crosshair, as fast as the whirl was
  local target, dir = aimPoint(person, chainLen(it) + 6)
  local hand = handOf(person)
  local to = target and (target - p) or dir
  local flat = Vec(to.x, 0, to.z)
  flat = flat:length() > 0.01 and flat:normalized() or person.facing()
  local speed = MH.LASH_MIN + (MH.LASH_MAX - MH.LASH_MIN) * spinK
  local v = (flat * (1 - MH.LASH_UP) + Vec(0, MH.LASH_UP, 0)):normalized() * speed
  local start = hand + flat * 0.6
  local body = physics.sphere { pos = start, radius = 0.16, velocity = v, density = math.max(200, (it.kg or 4) / 0.01716),
    bounce = MH.BOUNCE, friction = 0.4, visible = false }
  if not body then return end
  m.ball = { body = body, t = 0, lastVel = v, hitAt = -1, len = 0.8 }
  if person.strike then person.strike(clipsFor("meteor"), { rate = 1.2, face = flat }) end
  shared.cb.sfx("wall_knock", hand, 0.3, "Metal")
  print(string.format("meteor hammer: %s lashes at %.1f m/s", person.id, speed))
end

hook.Add("Tick", "cb.items.meteor", function(dt)
  for pid, m in pairs(meteor) do
    local person = shared.cb.people[pid]
    local h = held[pid]
    local it = items.meteor_hammer
    if not person or not h or h.key ~= "meteor_hammer" then
      allGone(m)
    else
      local hand = handOf(person)
      local now = khy.time()
      if m.spin then
        local s = m.spin
        local spinK = math.min(1, (now - s.since) / (it.spin_s or 1.0))
        local w = MH.SPIN_MIN + (MH.SPIN_MAX - MH.SPIN_MIN) * spinK
        s.angle = s.angle + w * dt
        local r = WHIRL.METEOR_R * (0.5 + 0.5 * math.min(1, (now - s.since) / 0.25)) -- swings out over a quarter second
        local spoke, along
        hand, spoke, along = whirlAt(person, s.angle)
        local p = hand + spoke * r
        m.head = headAt(m.head, it, p, math.deg(s.angle))
        local fist = fistAt(person, hand)
        ropeStep(m, fist, p, (p - fist):length(), dt)
        ropeDraw(m)
        -- the whirling ball knocks back whoever it touches (once every 0.4 s each)
        local other = bodyNear(pid, p, 0.55)
        if other and now >= (s.touchAt or 0) then
          s.touchAt = now + 0.4
          meteorHit(person, it, p, along * (w * (r + WHIRL.ARM_R)), MH.SPIN_HIT)
        end
        if now >= (s.whoosh or 0) then s.whoosh = now + (2 * math.pi / w); shared.cb.sfx("wall_knock", p, 0.12, "Metal") end
        local let = s.releaseAt and now >= s.releaseAt or (not s.releaseAt and not person.held("fire"))
        if let then
          m.spin = nil
          lash(person, it, m, p, spinK)
        end
      elseif m.ball then
        local b = m.ball
        b.t = b.t + dt
        local p = physics.position(b.body)
        local v = physics.velocity(b.body)
        if not p or not v then allGone(m)
        else
          -- the chain pays out as it flies and pulls the ball up short at its length
          local off = p - hand
          local d = off:length()
          b.len = math.min(chainLen(it), math.max(b.len, d))
          if d > chainLen(it) and d > 1e-4 then
            local n = off / d
            p = hand + n * chainLen(it)
            local out = v:dot(n)
            if out > 0 then v = v - n * (out * 1.2) end
            physics.setPosition(b.body, p)
            physics.setVelocity(b.body, v)
          end
          -- a hit: a body in reach, or the ball turned or slowed sharply (it struck something)
          local speedBefore = b.lastVel:length()
          local turned = speedBefore > MH.HIT_SPEED and (v:length() < speedBefore * 0.6 or v:dot(b.lastVel) < 0.3 * speedBefore * v:length())
          local other = speedBefore > MH.HIT_SPEED and bodyNear(pid, p, 0.5)
          if (other or (turned and d < chainLen(it) - 0.05)) and now - b.hitAt > 0.2 then
            b.hitAt = now
            meteorHit(person, it, p, b.lastVel, 1)
            if other then -- bounce off the body
              local away = p - other.pos(); away = Vec(away.x, 0, away.z)
              away = away:length() > 0.01 and away:normalized() or (b.lastVel * -1):normalized()
              v = (b.lastVel - away * (2 * b.lastVel:dot(away))) * MH.BOUNCE
              physics.setVelocity(b.body, v)
            end
          end
          b.lastVel = v
          m.head = headAt(m.head, it, p, b.t * 600)
          ropeStep(m, hand, p, b.len, dt)
          ropeDraw(m)
          if b.t >= MH.OUT_S or (b.t > 0.4 and v:length() < 1.0) then m.reel = { t = 0, from = p } end
          if m.reel then ballGone(m) end
        end
      elseif m.reel then
        local rl = m.reel
        rl.t = rl.t + dt
        local u = math.min(1, rl.t / math.max(0.05, MH.REEL_S))
        local p = rl.from + (hand - rl.from) * (u * u)
        m.head = headAt(m.head, it, p, rl.t * 900)
        ropeStep(m, hand, p, math.max(0.1, (p - hand):length()), dt)
        ropeDraw(m)
        if u >= 1 then allGone(m) end
      end
    end
  end
end)

-- The morning star (Kees voice notes 2026-11-24, TASKS 1.35): a spiked head
-- on a short chain. Hold fire and it whirls at your right side like a wheel
-- turned by the arm (G554, whirlAt above); the longer it whirls (up to
-- spin_s), the harder it hits. Let go: it swings out at the chain's full
-- length (reach_m) toward the crosshair and smashes what is there.
local star = {} -- person id -> {since, angle, head, chain, swing}
local function starClear(st)
  headGone(st.head); st.head = nil
  chainGone(st.chain)
end
local function starDraw(st, hand, p)
  st.yaw = ((st.yaw or 0) + 25) % 360
  st.head = headAt(st.head, items.morning_star, p, st.yaw)
  st.chain = chainAt(st.chain, hand, p)
end
use.morning_star = function(person, it)
  local st = star[person.id] or {}
  star[person.id] = st
  if st.swing then return false end
  st.since, st.angle = khy.time(), math.pi
  return false -- it hits on letting go (below)
end
-- For filmed proofs: whirl for `seconds`, then let go.
shared.cb.starAs = function(pid, seconds)
  local st = star[pid] or {}
  star[pid] = st
  if st.swing then return false end
  st.since, st.angle, st.releaseAt = khy.time(), math.pi, khy.time() + (seconds or 1)
  return true
end
local function starHit(person, it, at, dir, k)
  local wall = shared.cb.rayParts and shared.cb.rayParts(person.pos() + Vec(0, 1.3, 0), dir, (it.reach_m or 2.6) + 0.3)
  print(string.format("morning star: %s swings at %.0f%% strength%s", person.id, k * 100, wall and ", into a wall" or ""))
  boom(wall and wall.pos or at, { blast_impulse = (it.blast_impulse or 4e5) * k, blast_radius = it.blast_radius or 0.7,
    blast_push = (it.blast_push or 5) * k, radius_m = it.radius_m or 1.2, person = (it.person or 18) * k, body_push = (it.body_push or 9) * k,
    fx = "dust" }, person.id, dir)
  if fx then fx.play("stone_chips", wall and wall.pos or at, { normal = dir * -1, scale = 0.8 + k }) end
  hook.Run("CbMelee", person.pos() + Vec(0, 1.2, 0), dir, it.reach_m or 2.6, (it.person or 18) * k, (it.blast_push or 5) * k, person.id)
end
hook.Add("Tick", "cb.items.star", function(dt)
  for pid, st in pairs(star) do
    local person = shared.cb.people[pid]
    local h = held[pid]
    local it = items.morning_star
    if not person or not h or h.key ~= "morning_star" then
      st.since, st.swing, st.releaseAt = nil, nil, nil
      starClear(st)
    else
      local f = person.facing()
      -- the right hand at rest, at the shoulder (the swing and the reel come back to it)
      local hand = person.pos() + Vec(0, WHIRL.UP_M, 0) + Vec(-f.z, 0, f.x) * WHIRL.SIDE_M + f * (WHIRL.FWD_M + WHIRL.ARM_R)
      if st.since then
        -- whirling: the wheel at the right side, turned by the arm
        local held_s = khy.time() - st.since
        st.angle = st.angle + dt * (6 + 8 * math.min(1, held_s / (it.spin_s or 1.2)))
        local spoke
        hand, spoke = whirlAt(person, st.angle)
        local p = hand + spoke * WHIRL.STAR_R
        starDraw(st, fistAt(person, hand), p)
        local let = st.releaseAt and khy.time() >= st.releaseAt or (not st.releaseAt and not person.held("fire"))
        if let then
          local target, dir = aimPoint(person, (it.reach_m or 2.6) + 4)
          local flat = Vec(dir.x, 0, dir.z)
          flat = flat:length() > 0.01 and flat:normalized() or f
          local to = person.pos() + Vec(0, 1.2, 0) + flat * (it.reach_m or 2.6)
          if target and (target - hand):length() < (it.reach_m or 2.6) + 1.2 then to = hand + (target - hand):normalized() * (it.reach_m or 2.6) end
          st.swing = { from = p, to = to, t = 0, dir = flat, k = math.max(0.4, math.min(1, held_s / (it.spin_s or 1.2))) }
          st.since, st.releaseAt = nil, nil
          if person.strike then person.strike(clipsFor("star"), { rate = 1.2, face = flat }) end
        end
      elseif st.swing then
        local sw = st.swing
        sw.t = sw.t + dt
        local out = 0.16
        local u = sw.t < out and sw.t / out or math.max(0, 1 - (sw.t - out - 0.2) / 0.3)
        if not sw.hit and sw.t >= out then sw.hit = true; starHit(person, it, sw.to, sw.dir, sw.k) end
        local p = sw.from + (sw.to - sw.from) * math.min(1, u * 1.0)
        if sw.t > out + 0.2 then p = hand + (sw.to - hand) * u end
        if sw.t > out + 0.5 then st.swing = nil; starClear(st) else starDraw(st, hand, p) end
      end
    end
  end
end)

-- The crate drone (D13, drone.lua): use it and it takes off from above your
-- head; it is gone from your hands. One a team: a second waits in your hands.
use.drone = function(person, it)
  -- (Kees 9 Dec 21:53: "when I press launch, he doesn't launch"): it says why when it can't, and it rises from the
  -- hands (it started 2.2 m up, inside a low roof it was out of sight at once)
  if not shared.cb.launchDrone then
    print("items: drone: no drone script in this level")
    return false
  end
  local ok, why = shared.cb.launchDrone(person.team, person.pos() + Vec(0, 1.4, 0) + person.facing() * 0.6, person.id)
  if not ok then
    print(string.format("items: %s's drone did not launch (%s)", person.id, tostring(why)))
    if shared.cb.feed and person.id == "p1" then shared.cb.feed(why == "flying" and "Your team's drone is already up" or "The drone can't take off here") end
  end
  return ok
end

-- The velocity that lands a throw from `from` on `to` with this flat speed.
local function lob(from, to, speed)
  local d = to - from
  local flat = Vec(d.x, 0, d.z)
  local t = math.max(0.15, flat:length() / speed)
  return Vec(d.x / t, (d.y + 0.5 * GRAVITY * t * t) / t, d.z / t)
end

use.c4 = function(person, it)
  local chest = person.pos() + Vec(0, 1.2, 0)
  local target, dir = aimPoint(person, 40)
  -- a wall within reach: stuck on by hand
  if target and (target - chest):length() <= (it.place_m or 2.4) + 0.3 then
    local n = firstHit(chest, (target - chest):normalized(), (it.place_m or 2.4) + 0.6)
    if n then
      print(string.format("C4: %s sticks one on by hand at %.1f %.1f %.1f", person.id, n.pos.x, n.pos.y, n.pos.z))
      shared.cb.plant(n.pos, n.normal, it, person.id)
      -- the hand presses it on (the demo's Place: UAL's Interact)
      if person.strike then person.strike(clipsFor("place"), { rate = 1.3, face = n.normal * -1 }) end
      return true
    end
  end
  -- further: thrown along the arc that was charged (Kees 9 Dec), else so it lands where the crosshair is
  local from = chest + person.facing() * 0.5
  local v
  local k = throwCharge[person.id]
  if k and shared.cb.throwVel then
    from = shared.cb.throwFrom(person)
    v = shared.cb.throwVel(person, k)
  elseif target then
    v = lob(from, target, it.throw_speed or 11)
  else
    v = (Vec(dir.x, 0, dir.z):normalized() + Vec(0, 0.35, 0)):normalized() * (it.throw_speed or 11)
  end
  print(string.format("C4: %s throws one from %.1f %.1f %.1f at %s", person.id, from.x, from.y, from.z,
    target and string.format("%.1f %.1f %.1f", target.x, target.y, target.z) or "nothing (lob)"))
  shared.cb.throwC4(from, v, it, person.id)
  if person.strike then person.strike(clipsFor("throw"), { rate = 1.2, face = dir }) end
  return true
end
hook.Add("Tick", "cb.items.c4fly", function(dt)
  for i = #flying, 1, -1 do
    local f = flying[i]
    f.vel = f.vel + Vec(0, -f.gravity * dt, 0)
    local step = f.vel * dt
    local len = step:length()
    if f.mark then physics.remove(f.mark); f.mark = nil end
    local hit = len > 1e-5 and firstHit(f.pos, step / len, len + 0.06) or nil
    if hit then
      table.remove(flying, i)
      if f.inst then models.remove(f.inst) end
      if f.impact then
        boom(hit.pos + hit.normal * 0.1, f.it, f.who, f.rocket and f.vel:normalized() or nil)
      else
        print(string.format("C4: %s's thrown one stuck at %.1f %.1f %.1f (normal %.1f %.1f %.1f)", f.who, hit.pos.x, hit.pos.y, hit.pos.z, hit.normal.x, hit.normal.y, hit.normal.z))
        -- landed on the ground at a wall's foot: it goes on the wall instead, low,
        -- so the blast bursts the wall (the engine counts a charge as on the wall
        -- only within 0.6 m of its pieces; engine thread 2026-11-25)
        local pos, normal = hit.pos, hit.normal
        if normal.y > 0.7 and shared.cb.rayParts then
          local best
          for _, d in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }) do
            -- from half a metre back, so a charge right at the face still finds it
            local w = shared.cb.rayParts(pos + Vec(0, 0.45, 0) - d * 0.5, d, 1.7)
            if w and not w.inside and (not best or w.distance < best.distance) then best = w end
          end
          if best then
            pos, normal = best.pos, best.normal
            print(string.format("C4: at a wall's foot, put on the wall at %.1f %.1f %.1f", pos.x, pos.y, pos.z))
          end
        end
        -- on a wall face right at the ground: up to knee height, in the wall
        if math.abs(normal.y) < 0.3 and pos.y < 0.4 then pos = Vec(pos.x, 0.5, pos.z) end
        print(string.format("C4: planted at %.1f %.1f %.1f", pos.x, pos.y, pos.z)) -- where it really is (the line above is the first touch)
        shared.cb.plant(pos, normal, f.it, f.who, f.armOnStick)
      end
    elseif f.pos.y < -5 then
      table.remove(flying, i)
      if f.inst then models.remove(f.inst) end
    else
      f.pos = f.pos + step
      if f.rocket then
        f.spin = math.deg(math.atan(f.vel.x, f.vel.z)) -- nose along the flight
        if fx and khy.time() >= (f.smoke or 0) then f.smoke = khy.time() + 0.05; fx.play("dust", f.pos - f.vel:normalized() * 0.4, { scale = 0.3 }) end
      else
        f.spin = (f.spin + 540 * dt) % 360
      end
      if f.inst then
        models.move(f.inst, f.pos, f.spin)
      else
        f.mark = physics.box { pos = f.pos, size = Vec(0.25, 0.1, 0.18), color = Vec(0.85, 0.75, 0.45), static = true }
      end
    end
  end
end)
local CLICK = audio and audio.clicks and audio.clicks({ 0, 0.07 })
-- How a charge sits on a surface, as in the destruction demo (Kees 2026-11-26:
-- "you could see like the front of the C4"; its onWall, demos/destruction_demo/
-- Tools.cpp): the model's thinnest side is its back, flat on the wall, its +
-- side (the front with the keypad) out along the normal, its long side level.
-- A yaw alone (before) left the flat Synty charge sticking out of the wall face
-- up. Turns `inst` (of model `m`) so; returns how far its front stands out.
local shapes = {}
local function onWall(inst, m, at, n)
  local sh = shapes[m]
  if not sh then
    local lo, hi = models.bounds(m)
    local size = hi - lo
    local thin = (size.x <= size.y and size.x <= size.z) and 1 or (size.y <= size.z and 2 or 3)
    local mid = (lo + hi) * 0.5
    local base = { mid.x, mid.y, mid.z }
    base[thin] = ({ lo.x, lo.y, lo.z })[thin] -- the middle of its back
    sh = { thin = thin, long = thin == 3 and 1 or 3, base = base, depth = ({ size.x, size.y, size.z })[thin] }
    shapes[m] = sh
  end
  local side = math.abs(n.y) < 0.9 and Vec(0, 1, 0):cross(n):normalized() or Vec(1, 0, 0)
  local axis = {}
  axis[sh.thin], axis[sh.long] = n, side
  -- the third axis keeps it right-handed (x cross y = z, and round)
  axis[6 - sh.thin - sh.long] = (sh.long - sh.thin) % 3 == 1 and n:cross(side) or side:cross(n)
  local b = sh.base
  local origin = at - (axis[1] * b[1] + axis[2] * b[2] + axis[3] * b[3])
  models.aim(inst, origin, axis[3], axis[2])
  return sh.depth, axis[sh.thin]:dot(n), axis[sh.long].y
end
shared.cb.onWall = onWall

-- A C4 stuck on a wall: the Synty model's back on it, front out (a small box
-- stands in without the pack). Also used by the rival.
shared.cb.plant = function(pos, normal, it, who, armNow)
  local yaw = math.deg(math.atan(normal.x, normal.z))
  local m = model(it.model)
  local mark, inst, depth
  if m then
    inst = models.spawn(m, { pos = pos })
    local front, level
    depth, front, level = onWall(inst, m, pos, normal)
    if CLICK then audio.play(CLICK, { pos = pos, volume = 0.6, range = 15 }) end -- pressed on (the demo's click)
    print(string.format("C4: back on the surface, front out (front . normal %.2f, long side's slope %.2f)", front, level))
  else
    mark = physics.box { pos = pos + normal * 0.05, size = Vec(0.25, 0.18, 0.1), color = Vec(0.85, 0.75, 0.45), static = true, yaw = yaw }
  end
  local t = it.timer_s or 0
  -- on a wall: pinned to the piece it is on, so it rides that piece when the wall breaks (task 1.29, khy/BreakablePin.h)
  local pin = normal.y < 0.7 and breakable.pin and breakable.pin(pos, normal, 0.3) or nil
  charges[#charges + 1] = { pos = pos, normal = normal, at = t > 0 and khy.time() + t or math.huge, mark = mark, inst = inst, m = m, it = it, who = who, pin = pin,
    depth = depth or 0.1 }
  print(string.format("C4: stuck on %s", pin and "a wall piece (rides it)" or "something that isn't a breakable"))
  -- Interact in front of it takes it back off (Kees 9 Dec 22:30: "you still have a chance to replace it"): a spot of the
  -- thrower's team (player 1: the engine button + outline + callout, player 2: E / X here), gone once it is armed
  local c = charges[#charges]
  if armNow then
    -- set off while it flew (one button: thrown, then pressed again at once): it counts down as it sticks
    c.armed = khy.time() + (it.arm_s or 0.7)
    if shared.cb.c4ArmBeep then audio.play(shared.cb.c4ArmBeep, { pos = pos, volume = 0.7, range = 20 }) end
    return
  end
  local owner = shared.cb.people and shared.cb.people[who]
  if owner then
    c.spot = addSpot { team = owner.team, pos = pos + normal * 0.1, label = "Take C4", reach = 2.0,
      shape = function() return c.pos + c.normal * 0.05, Vec(0.16, 0.12, 0.16), 0, it.label or "C4", "Take back" end,
      use = function(person) shared.cb.takeC4(c, person) end }
  end
end
local function chargeGone(c) if c.spot then removeSpot(c.spot); c.spot = nil end end
-- takes a stuck, not yet armed C4 back into the hand (one more C4 in the bag; the detonator, if out, goes back to C4)
shared.cb.takeC4 = function(c, person)
  if c.armed or (shared.cb.carriedBy and shared.cb.carriedBy(person.id)) then return false end
  for i, x in ipairs(charges) do
    if x == c then
      table.remove(charges, i)
      chargeGone(c)
      if c.light then light.remove(c.light) end
      if c.pin then breakable.unpin(c.pin) end
      if c.mark then physics.remove(c.mark) end
      if c.inst then models.remove(c.inst) end
      if CLICK then audio.play(CLICK, { pos = c.pos, volume = 0.6, range = 15 }) end
      shared.cb.equip(person, "c4", 1)
      print(string.format("C4: %s takes one back off at %.1f %.1f %.1f", person.id, c.pos.x, c.pos.y, c.pos.z))
      return true
    end
  end
  return false
end

-- A pinned C4 goes where its piece goes: falls with a brick, flies with a blown-out chunk.
hook.Add("Tick", "cb.items.c4ride", function()
  for i = #charges, 1, -1 do
    local c = charges[i]
    if c.pin then
      local pos, normal, loose, gone = breakable.pinned(c.pin)
      if not pos or gone then
        breakable.unpin(c.pin); c.pin = nil -- nothing left to ride: c4hold drops it
      elseif loose and (pos - c.pos):length() > 0.005 then
        if not c.rode then
          c.rode = true
          print(string.format("C4: its wall piece broke out, riding it from %.1f %.1f %.1f", c.pos.x, c.pos.y, c.pos.z))
        end
        c.pos, c.normal = pos, normal
        local yaw = math.deg(math.atan(normal.x, normal.z))
        if c.inst then onWall(c.inst, c.m, pos, normal) end
        if c.mark then
          physics.remove(c.mark)
          c.mark = physics.box { pos = pos + normal * 0.05, size = Vec(0.25, 0.18, 0.1), color = Vec(0.85, 0.75, 0.45), static = true, yaw = yaw }
        end
      end
    end
  end
end)

-- A stuck C4 with nothing under it any more drops and sticks where it lands
-- (Kees 2026-11-23, task 1.28). One pinned to a wall piece rides it instead
-- (cb.items.c4ride above) and only drops when the piece is gone.
timer.Create("cb.items.c4hold", 0.5, 0, function()
  for i = #charges, 1, -1 do
    local c = charges[i]
    if not c.pin and c.normal and c.normal.y < 0.7 then -- on a wall, not on the ground
      local back = c.pos + c.normal * 0.3
      -- the stand-in box (no pack) would answer the ray itself: out of the way while it looks
      local size, yaw
      if c.mark then
        physics.remove(c.mark); c.mark = nil
        size, yaw = Vec(0.25, 0.18, 0.1), math.deg(math.atan(c.normal.x, c.normal.z))
      end
      local wall = firstHit(back, c.normal * -1, 0.6)
      if size then
        c.mark = physics.box { pos = c.pos + c.normal * 0.05, size = size, color = Vec(0.85, 0.75, 0.45), static = true, yaw = yaw }
      end
      if not wall then
        table.remove(charges, i)
        chargeGone(c)
        if c.light then light.remove(c.light) end
        if c.mark then physics.remove(c.mark) end
        if c.inst then models.remove(c.inst) end
        shared.cb.throwC4(c.pos + c.normal * 0.12, Vec(0, 0, 0), c.it, c.who)
      end
    end
  end
end)

-- While a C4 is in your hand and a wall is within reach: a green copy where
-- it would stick (as in the destruction demo). Players only.
local ghosts = {}
hook.Add("Think", "cb.items.c4ghost", function()
  shared.cb.each(function(person)
    local h, b = held[person.id], bag[person.id]
    local show = false
    if h and h.key == "c4" and not h.detonator and not (b and b.stowed) and not shared.cb.carriedBy(person.id) then
      local it = items.c4
      local m = model(it.model)
      local chest = person.pos() + Vec(0, 1.2, 0)
      local target = aimPoint(person, 6)
      if m and target and (target - chest):length() <= (it.place_m or 2.4) + 0.3 then
        local n = firstHit(chest, (target - chest):normalized(), (it.place_m or 2.4) + 0.6)
        if n then
          local g = ghosts[person.id]
          if not g then
            g = models.spawn(m, { pos = n.pos })
            models.tint(g, Vec(0.4, 1.8, 0.5))
            ghosts[person.id] = g
          end
          onWall(g, m, n.pos, n.normal)
          models.visible(g, true)
          show = true
        end
      end
    end
    if not show and ghosts[person.id] then models.visible(ghosts[person.id], false) end
  end)
end)

local function detonate(i)
  local c = table.remove(charges, i)
  chargeGone(c)
  if c.light then light.remove(c.light) end
  if c.pin then breakable.unpin(c.pin) end
  if c.mark then physics.remove(c.mark) end
  if c.inst then models.remove(c.inst) end
  boom(c.pos, c.it, c.who)
end

-- How many of `who`'s thrown C4 are still in the air (the rival waits for them to stick).
shared.cb.c4InAir = function(who)
  local n = 0
  for _, f in ipairs(flying) do if f.who == who and not f.rocket then n = n + 1 end end
  return n
end

-- shared.cb.c4Out(who) -> true while a C4 of `who`'s is out and not yet counting down (stuck on, or in the air)
shared.cb.c4Out = function(who)
  for _, c in ipairs(charges) do if c.who == who and not c.armed then return true end end
  for _, f in ipairs(flying) do if f.who == who and not f.rocket and not f.armOnStick then return true end end
  return false
end

-- Chains (G579, Kees 10 Dec 22:36: "throw a grenade on it and they both explode and they will both do their combined
-- damage"): a blast (not a hammer blow: those spare their swinger) sets off every C4 in its reach a moment later, and a
-- shot that passes within c4.shotReach of a C4 sets it off at once.
local CHAIN_S = tune.number("c4.chainSeconds", 0.15, 0, 1, "C4: chain delay (s)", "A C4 in a blast's reach goes off this long after it")
local SHOT_REACH = tune.number("c4.shotReach", 0.3, 0.05, 1, "C4: shot reach (m)", "A shot passing this close to a C4 sets it off")
hook.Add("CbBlast", "cb.items.c4chain", function(at, reach, _, _, who, spare)
  if spare ~= nil or not at then return end
  local now = khy.time()
  for _, c in ipairs(charges) do
    if (not c.armed or c.armed > now + CHAIN_S) and (c.pos - at):length() <= (reach or 0) then
      c.armed = now + CHAIN_S
      chargeGone(c)
      print(string.format("C4: %s's charge set off by a blast of %s", tostring(c.who), tostring(who)))
    end
  end
end)
hook.Add("CbShot", "cb.items.c4shot", function(at, _, _, who, from)
  if not (at and from) then return end
  local d = at - from
  local len = d:length()
  if len < 1e-3 then return end
  local dir = d * (1 / len)
  local now = khy.time()
  for _, c in ipairs(charges) do
    local t = math.max(0, math.min(len, (c.pos - from):dot(dir)))
    if (not c.armed or c.armed > now) and (from + dir * t - c.pos):length() <= SHOT_REACH then
      c.armed = now
      chargeGone(c)
      print(string.format("C4: %s shot %s's charge", tostring(who), tostring(c.who)))
    end
  end
end)

-- Sets off every C4 `who` has stuck on (a person id or "rival"), and says how many: as in the
-- destruction demo (armCharges, Tools.cpp), a rising arming beep, then they
-- beep and blink fast for arm_s (0.7 s) and go: you know it's coming.
local ARM_BEEP, BEEP = audio and audio.beep and audio.beep(1500, 0.3), audio and audio.beep and audio.beep(2600, 0.05)
shared.cb.c4ArmBeep = ARM_BEEP -- (a thrown C4 set off in the air arms as it sticks: cb.items.c4fly above)
shared.cb.detonate = function(who)
  local n, now = 0, khy.time()
  for _, c in ipairs(charges) do
    if c.who == who and not c.armed then
      n = n + 1
      c.armed = now + (c.it.arm_s or 0.7)
      chargeGone(c) -- counting down: no taking it back
      if ARM_BEEP then audio.play(ARM_BEEP, { pos = c.pos, volume = 0.7, range = 20 }) end
    end
  end
  -- still in the air (thrown a moment ago): it goes off as soon as it sticks
  for _, f in ipairs(flying) do
    if f.who == who and not f.rocket and not f.impact then f.armOnStick = true; n = n + 1 end
  end
  print(string.format("C4: %s sets off %d (they go in %.1f s)", who, n, items.c4.arm_s or 0.7))
  -- the thumb on the detonator (the demo's Place on arming)
  local person = shared.cb.people and shared.cb.people[who]
  if n > 0 and person and person.strike then person.strike(clipsFor("place"), { rate = 1.3 }) end
  return n
end
-- The phone's "Set off your C4" button shows only while there is C4 to set off: a charge of yours out
-- (phone n108, 7 Dec: offered with only the fist). Player 1's touch controls; keys and pads are untouched.
local c4Offered = nil
hook.Add("Think", "cb.items.c4offer", function()
  if not input.offer then return end
  -- only while a charge of yours is out (stuck or thrown) and not counting down: C4 still in the bag sets nothing
  -- off (phone n109: the button stayed with C4 only in the bag, G416)
  local any = false
  for _, c in ipairs(charges) do
    if c.who == "p1" and not c.armed then any = true end
  end
  if any ~= c4Offered then c4Offered = any; input.offer("cb_detonate", any) end
end)
-- The countdown: a beep every 0.15 s from each charge, then the blast.
hook.Add("Tick", "cb.items.c4arm", function()
  local now = khy.time()
  for i = #charges, 1, -1 do
    local c = charges[i]
    if c.armed then
      local tick = math.floor(math.max(c.armed - now, 0) / 0.15)
      if tick ~= c.tick then
        c.beeps = (c.beeps or 0) + 1
        if BEEP then audio.play(BEEP, { pos = c.pos, volume = 0.5, pitch = 1.2, range = 25 }) end
      end
      c.tick = tick
      if now >= c.armed then
        print(string.format("C4: %s's charge goes off after %d beeps", c.who, c.beeps or 0))
        detonate(i)
      end
    end
  end
end)
-- The red light on each charge's front: a short blink every 0.8 s while it
-- waits, fast (every 0.15 s) once armed (the demo's blink, Tools.cpp).
hook.Add("Think", "cb.items.c4blink", function()
  if not (light and light.point) then return end
  local now = khy.time()
  for _, c in ipairs(charges) do
    local every = c.armed and 0.15 or 0.8
    local on = (now % every) < (c.armed and 0.075 or 0.12)
    local at = c.pos + c.normal * (c.depth + 0.03)
    if not c.light then
      c.light = light.point { pos = at, color = Vec(1, 0.1, 0.05), intensity = 3, range = 0.8 }
    end
    if c.light then
      light.move(c.light, at)
      light.set(c.light, { on = on })
    end
  end
end)
input.define("cb_detonate", "Set off your C4 / phone button", nil) -- pad: tap LT with C4 in hand (the right stick click is the camera, Kees 2026-12-09) -- (D-pad orders the buddies since Kees 2026-12-09: right stick click) -- (pad: RB / LB pick items since Kees 2026-12-09)
-- Uses the item in a person's hand once (left mouse / right trigger; tests call it too).
-- The sledgehammer's charge (K.HAMMER_*): held seconds -> the blow's force
hammerCharge = {} -- person id -> {start} while use is held with the hammer
local function hammerShare(t) -- 0..1 of the ring, nil for a tap
  local tap = shared.cb.tapS and shared.cb.tapS() or 0.1
  if t < tap then return nil end
  return math.min(1, (t - tap) / K.HAMMER_CHARGE_S)
end
local function hammerOverAt() return (shared.cb.tapS and shared.cb.tapS() or 0.1) + K.HAMMER_CHARGE_S + K.HAMMER_OVER_S end
hammerForce = function(t)
  local k = hammerShare(t)
  if not k then return 1 end
  if k >= K.HAMMER_SWEET and t <= hammerOverAt() then return K.HAMMER_SWEET_X end
  return 1 + (K.HAMMER_FULL - 1) * k
end
-- for slap_ring.lua: held seconds, the share, where the sweet spot starts and when it is past (nil: not charging)
shared.cb.hammerRing = function(pid)
  local hc = hammerCharge[pid]
  if not hc then return nil end
  local t = khy.time() - hc.start
  local k = hammerShare(t)
  if not k then return nil end
  return t, k, K.HAMMER_SWEET, hammerOverAt()
end

-- Ammo (a crate's drop, crates.lua): fills share (0..1) of a magazine into each gun in the bag that is not full.
-- Returns true if any gun took some.
-- shared.cb.addAmmo(pid, share, all [, rounds]) -> took, added: a share of a magazine (or `rounds` bullets) into the first
-- gun short of rounds (all: every one). added = the bullets put in (crates.lua's "+N" over the head).
shared.cb.addAmmo = function(pid, share, all, rounds)
  local b = bag[pid]
  if not b then return false, 0 end
  local took, added = false, 0
  for _, slot in ipairs({ "weapon", "tool" }) do
    local h = b[slot]
    local it = h and items[h.key]
    if it and it.rounds and (h.left or 0) < it.rounds then
      local before = h.left or 0
      local give = rounds or math.max(1, math.ceil(it.rounds * share))
      h.left = math.min(it.rounds, before + give)
      added = added + (h.left - before)
      -- the pistol in the hand plays Pistol_Reload as the rounds go in (Kees 9 Dec 20:21)
      if h.key == "pistol" and held[pid] == h then
        local person = shared.cb.people and shared.cb.people[pid]
        if person and person.gunOnce then person.gunOnce("reload") end
      end
      took = true
      if not all then break end
    end
  end
  return took, added
end
-- does any gun of this person want rounds (crates.lua: ammo is left lying for someone who can use it)
shared.cb.needsAmmo = function(pid)
  local b = bag[pid]
  if not b then return false end
  for _, slot in ipairs({ "weapon", "tool" }) do
    local h = b[slot]
    local it = h and items[h.key]
    if it and it.rounds and (h.left or 0) < it.rounds then return true end
  end
  return false
end
-- the magazine of a held record (hud.lua, item_hints.lua): nil for anything that is not a gun
shared.cb.magOf = function(rec) local it = rec and items[rec.key]; return it and it.rounds or nil end

shared.cb.useHeld = function(pid)
  local person, h = shared.cb.people[pid], held[pid]
  if not person or not h or khy.time() < h.next then return false end
  local it = items[h.key]
  -- a gun keeps its magazine (Kees 2026-12-09: "instead of being unequipped when they have 0 ... 12 of 12 or 0 of 12"):
  -- empty, it clicks and stays in the hand until a crate's ammo fills it (crates.lua, shared.cb.addAmmo)
  if it.rounds and (h.left or 0) <= 0 then
    -- (Kees 9 Dec 20:55): every gun clicks dry, and "No ammo" with the ammo icon shows in the middle
    h.next = khy.time() + 0.3
    local at = person.pos() + Vec(0, 1.3, 0)
    local dry = tune.get("sound.gun_empty")
    if not (type(dry) == "string" and dry ~= "" and shared.cb.sfxFile and shared.cb.sfxFile(dry, at, 0.9))
      and not (shared.cb.sfxFull and shared.cb.sfxFull("gun_dry") and shared.cb.sfx("gun_dry", at, 1)) then
      if not (audio and audio.event and audio.event("gun.dry_fire", { pos = at })) and audio then
        -- no click in the library: a short metal tick, loud enough to hear (PC check 12 Dec: 0.12 went unheard)
        local k = tune.number and tune.number("sound.dryTick", 0.5, 0, 1, "Dry click tick (no sound file)",
          "How loud the made-up metal tick is when the library has no dry-click recording (0..1)") or 0.5
        audio.impact(at, "Metal", k)
      end
    end
    if person.id == "p1" and shared.cb.centerNote then shared.cb.centerNote("NO AMMO", "ammo", 1.0) end
    if shared.cb.feed and khy.time() >= (h.toldAt or 0) + 6 then
      h.toldAt = khy.time()
      shared.cb.feed(person.id == "p1" and "Break a crate off the pad for more ammo" or "Player 2: out of ammo")
    end
    return false
  end
  h.next = khy.time() + (it.swing_s or it.every_s or 0.5)
  local spent = use[h.key](person, it)
  -- any weapon used ends your spawn protection (rules.lua; the cloud hammer
  -- film still showed "protection 2 s" after four hits on a wall)
  if spent ~= false and it.slot == "weapon" and shared.cb.attack then shared.cb.attack(person.id) end
  if h.left and spent ~= false then
    h.left = h.left - 1
    if h.key == "c4" then
      -- stuck on or thrown: the detonator comes into the hand at once, even with the last one gone (Kees 9 Dec 22:30)
      h.detonator = true
      showHand(person)
    elseif h.left <= 0 and not it.rounds then unequip(person) end -- (a gun stays, empty: 0/12)
  end
  return spent ~= false
end
-- a throw let go now, as the use button's let go does (the standard throw, or the aimed one while aiming): the proof
-- runs (zz_vn1212.lua KHY_OPTION_PROOF=g538)
shared.cb.throwNow = function(pid)
  throwCharge[pid] = 1
  local ok = shared.cb.useHeld(pid)
  throwCharge[pid] = nil
  return ok
end

-- the charged throws' state and their arc (player 1's line: _throw.lua, throw_arc.lua)
local THROWN = { grenade = true, c4 = true }
local dropAt, throwHold, arcShown = {}, {}, {}
local function arcOn(person, k)
  arcShown[person.id] = true
  if shared.cb.throwShow then shared.cb.throwShow(person, math.max(0, k)) end
end
local function arcOff(person)
  if arcShown[person.id] and shared.cb.throwShow then shared.cb.throwShow(person, nil) end
  arcShown[person.id] = nil
end
local function c4WallInReach(person, it)
  local chest = person.pos() + Vec(0, 1.2, 0)
  local target = aimPoint(person, 40)
  return target ~= nil and (target - chest):length() <= ((it and it.place_m) or 2.4) + 0.3
end

hook.Add("Think", "cb.items.use", function()
  if clearHands then -- a new match: what the bodies still held from the last one goes (G585)
    clearHands = false
    shared.cb.each(function(person)
      if person.stow then person.stow(false) end
      person.hold(nil)
      if person.aim then person.aim(false) end
    end)
    print("items: new match " .. tostring(MATCH) .. ": slots and hands empty")
  end
  if shared.cb.over then return end
  shared.cb.each(function(person)
    if open[person.id] or (shared.cb.isDown and shared.cb.isDown(person.id)) -- the menu, or knocked out (knockout.lua)
       or (shared.cb.ringOpen and shared.cb.ringOpen(person.id)) -- or a D-pad ring / the map open (rings.lua)
       or (shared.cb.inVehicle and shared.cb.inVehicle(person.id)) then -- or driving: RT / LT are the pedals (vehicles.lua)
      if person.aim then person.aim(false) end
      return
    end
    local h, b = held[person.id], bag[person.id]
    local stowed = b and b.stowed
    if h and person.pressed("cb_stow") and not shared.cb.carriedBy(person.id)
        and not (shared.cb.plankHeld and shared.cb.plankHeld(person.id)) then shared.cb.stow(person.id, not stowed) end
    if b and not stowed and person.pressed("cb_swap") and not open[person.id] then swap(person) end
    -- drop: not with a crate or plank in your arms, not by a vehicle (pad Y gets in there: shared.cb.nearVehicle)
    -- (Kees 9 Dec: a tap throws it a little way from the hand at once; held, the arc grows; let go throws it that far)
    if h and not stowed and person.pressed("cb_drop") and not shared.cb.carriedBy(person.id)
       and not (h.key == "c4" and shared.cb.c4Out and shared.cb.c4Out(person.id)) -- (the detonator stays while yours are out: G579)
       and not (shared.cb.plankHeld and shared.cb.plankHeld(person.id))
       and not (shared.cb.nearVehicle and shared.cb.nearVehicle(person)) then dropAt[person.id] = khy.time() end
    local da = dropAt[person.id]
    if da then
      local k = shared.cb.throwK and shared.cb.throwK(khy.time() - da) or 0
      if not h or stowed or shared.cb.carriedBy(person.id) then dropAt[person.id] = nil; arcOff(person)
      elseif not person.held("cb_drop") then
        dropAt[person.id] = nil
        arcOff(person)
        shared.cb.dropItem(person, k)
        h = held[person.id]
      elseif k > 0 then arcOn(person, k) end
    end
    if b and not shared.cb.carriedBy(person.id) and not (shared.cb.plankHeld and shared.cb.plankHeld(person.id)) then
      if person.pressed("cb_item_next") then shared.cb.cycleItem(person.id, 1)
      elseif person.pressed("cb_item_prev") then shared.cb.cycleItem(person.id, -1) end
    end
    -- a slap beats a gun: just slapped, you can't fire (slap.lua)
    -- an automatic gun (items.json auto: the SMG) keeps firing while the button is held
    local auto = h and items[h.key] and items[h.key].auto
    local pull = person.pressed("fire") or (auto and person.held("fire"))
    -- (Kees 9 Dec 20:55: "when you hold a crate and you want to throw it, you actually shoot a bullet"): with a crate
    -- in your arms the use button is the crate's (crates.lua: let go throws), never the item's; after the crate leaves
    -- your hands the item waits until use is let go, so the throw's own press never fires it
    if shared.cb.carriedBy(person.id) or (shared.cb.cartPushing and shared.cb.cartPushing(person.id)) then
      fireLock[person.id] = true
    elseif fireLock[person.id] and not person.held("fire") then
      fireLock[person.id] = nil
    end
    if fireLock[person.id] then pull = false end
    -- the detonator in the hand (after a C4 went out): a tap of use sets them off; held past a tap with more C4 in the
    -- bag, the next one comes out and its throw charges as usual (Kees 9 Dec 22:30: one button for C4)
    if h and h.key == "c4" and h.detonator and not stowed then
      local mine = (shared.cb.c4InAir and shared.cb.c4InAir(person.id) or 0) > 0
      if not mine then for _, c in ipairs(charges) do if c.who == person.id and not c.armed then mine = true; break end end end
      local at = c4Press[person.id]
      if person.pressed("fire") and not fireLock[person.id] then c4Press[person.id] = khy.time(); at = c4Press[person.id] end
      local tap = tune.number("c4.tapSeconds", 0.25, 0.1, 0.6, "C4: tap sets off",
        "With the detonator in hand a press of use shorter than this sets your C4 off; held longer takes the next C4 out")
      if at and not person.held("fire") then
        c4Press[person.id] = nil
        if mine then shared.cb.detonate(person.id) end
        h.detonator = nil
        if (h.left or 0) <= 0 then unequip(person) else showHand(person) end
        h = held[person.id]
      elseif at and not mine and khy.time() - at > tap and (h.left or 0) > 0 then
        -- the next C4 out: the throw's charge counts from the press (only with none of yours out any more: G579, Kees 10 Dec
        -- 22:32 "you should not be able to throw C4 before the C4 you already thrown is detonated"; held, it waits for the
        -- let-go and sets them off)
        c4Press[person.id] = nil
        h.detonator = nil
        showHand(person)
        throwHold[person.id] = { start = at }
      elseif not at and not mine and khy.time() >= h.next + 0.5 then
        -- nothing of yours out any more (blown, or picked back up): the C4 back in the hand, or the hand empty
        h.detonator = nil
        if (h.left or 0) <= 0 then unequip(person) else showHand(person) end
        h = held[person.id]
      end
      pull = false
    else
      c4Press[person.id] = nil
    end
    -- thrown by hand (grenade, C4 out of reach of a wall): use held charges the throw and shows its arc, let go throws
    -- (Kees 9 Dec: "any throwable ... should have the charging arc ... so that they can measure their throws")
    if h and not stowed and THROWN[h.key] and not h.detonator and not shared.cb.carriedBy(person.id) then
      local tc = throwHold[person.id]
      if pull and not tc and khy.time() >= h.next and not (h.key == "c4" and c4WallInReach(person, items[h.key])) then
        throwHold[person.id] = { start = khy.time() }
        pull = false
      elseif tc then
        pull = false
        local k = shared.cb.throwK and shared.cb.throwK(khy.time() - tc.start) or 0
        -- (G538: no charge any more, a press throws: the standard arc, or the aimed one while LT is held)
        if shared.cb.throwCharges and not shared.cb.throwCharges() then k = 1 end
        if not person.held("fire") then
          throwHold[person.id] = nil
          arcOff(person)
          throwCharge[person.id] = k
          if not (shared.cb.gunBlocked and shared.cb.gunBlocked(person.id)) then shared.cb.useHeld(person.id) end
          throwCharge[person.id] = nil
        else arcOn(person, k) end
      end
      -- aiming (LT) with it in hand: the aimed arc shows before you throw (G538, Kees: "when you're aiming with LT, you
      -- should see the aiming arc"); a C4 by a wall is planted, no arc
      if not throwHold[person.id] and not dropAt[person.id] then
        if shared.cb.throwAiming and shared.cb.throwAiming(person) and not (shared.cb.throwCharges and shared.cb.throwCharges())
           and not (h.key == "c4" and c4WallInReach(person, items[h.key])) then arcOn(person, 1)
        elseif arcShown[person.id] then arcOff(person) end
      end
    elseif throwHold[person.id] then throwHold[person.id] = nil; arcOff(person)
    elseif arcShown[person.id] and not dropAt[person.id] then arcOff(person) end
    -- the sledgehammer charges while use is held (K.HAMMER_*); the swing goes on the let go
    local hc = hammerCharge[person.id]
    if h and h.key == "sledgehammer" and not stowed and not shared.cb.carriedBy(person.id) then
      if pull and not hc and khy.time() >= h.next then hc = { start = khy.time() }; hammerCharge[person.id] = hc end
      pull = false
      -- the made-up swing (HAMMER_CLIP 0), player 1: as in KD, the swing starts on the press and waits in its wind-up
      -- while use is held (player.charge / chargeTick); let go, it comes through and lands at HAMMER_HIT_AT
      if hc and K.HAMMER_CLIP == 0 and person.id == "p1" and player and player.chargeTick and person.swing then
        local now = khy.time()
        local t = now - hc.start
        if not hc.live then
          hc.live, hc.last = true, now
          if player.charge then
            player.charge({ max_s = K.HAMMER_CHARGE_S, wind_back = 1, sweet = { K.HAMMER_SWEET, 1 }, sweet_over_s = K.HAMMER_OVER_S,
                            sweet_bonus = 1, force = { 1, 1 }, radius = { 1, 1 }, tap_s = shared.cb.tapS and shared.cb.tapS() or 0.1,
                            wind_extra = K.HAMMER_WIND_EXTRA, twist_extra = K.HAMMER_TWIST_EXTRA })
          end
          swingX[person.id] = 1
          sledgeSwing(person, items[h.key])
          swingX[person.id] = nil
          h.next = now + K.HAMMER_SWING_S
          player.chargeTick(0, true)
          if landing[person.id] then landing[person.id].charging = true end
        end
        local dt = math.max(0, now - hc.last)
        hc.last = now
        local st = player.chargeTick(dt, person.held("fire") and t < K.HAMMER_CHARGE_S + 2)
        local l = landing[person.id]
        if not (st and st.charging) then
          hammerCharge[person.id] = nil
          if l then
            l.charging = nil
            l.x = hammerForce(t)
            if l.x > 1 then print(string.format("sledgehammer: charged blow x%.2f (held %.2f s)", l.x, t)) end
          end
        end
        hc = nil -- (the clip and old paths below are not this one's)
      end
      -- the wind-up: the swing's own clip held back further the longer it charges (player.windup; past the tap only)
      if hc and person.held("fire") and K.HAMMER_CLIP ~= 0 and person.windup then
        local t = khy.time() - hc.start
        local tap = shared.cb.tapS and shared.cb.tapS() or 0.1
        if t >= tap then person.windup(clipsFor("sledge"), 0.9 * math.min(1, (t - tap) / K.HAMMER_CHARGE_S)) end
      end
      if hc and not person.held("fire") then
        hammerCharge[person.id] = nil
        swingX[person.id] = hammerForce(khy.time() - hc.start)
        if not (shared.cb.gunBlocked and shared.cb.gunBlocked(person.id)) then shared.cb.useHeld(person.id) end
        if swingX[person.id] > 1 then print(string.format("sledgehammer: charged blow x%.2f (held %.2f s)", swingX[person.id], khy.time() - hc.start)) end
        swingX[person.id] = nil
      end
    elseif hc then hammerCharge[person.id] = nil end
    if not stowed and pull and not (shared.cb.gunBlocked and shared.cb.gunBlocked(person.id)) then shared.cb.useHeld(person.id) end
    if not stowed and person.pressed("aim") then shared.cb.altFire(person.id) end
    -- Aiming over the shoulder (SPEC 3 #12) with what you shoot or throw: held right mouse / left trigger.
    -- The sledgehammer and the chain weapons use that button for their alt fire, so they don't zoom.
    if person.aim then person.aim(not stowed and h ~= nil and AIMED[h.key] == true and person.held("aim")) end
    -- The pistol's arms (Kees 9 Dec 20:21): aimed = Pistol_Aim_Down/Neutral/Up blended by where you look,
    -- else weapon_clip.pistol_idle ("low": Pistol_Idle_Loop, "aim": always up). Nothing for other items.
    if person.gun then
      local pistol = not stowed and h ~= nil and h.key == "pistol" and not shared.cb.carriedBy(person.id)
      if pistol then
        local _, look = person.eye()
        local pitch = math.deg(math.asin(math.max(-1, math.min(1, look.y))))
        local idle = tune.get("weapon_clip.pistol_idle") or "low"
        person.gun((person.held("aim") or idle == "aim") and "aim" or "low", pitch)
        gunPosed[person.id] = true
      elseif gunPosed[person.id] then
        person.gun("none")
        gunPosed[person.id] = nil
      end
    end
    if person.pressed("cb_detonate") then shared.cb.detonate(person.id) end -- (the phone's own button)
  end)
end)

hook.Add("Tick", "cb.items.fuses", function()
  local now = khy.time()
  for i = #charges, 1, -1 do
    if now >= charges[i].at then detonate(i) end
  end
end)

print(string.format("items: %d on the computer (%s)", #ORDER, table.concat(ORDER, ", ")))

-- For online.lua: what a person has in hand (the item's key, nil for empty or on the back), the
-- items in menu order (their number goes over the network) and an item's model here.
shared.cb.itemOrder = ORDER
shared.cb.heldKey = function(id)
  local h, b = held[id], bag[id]
  if h and not (b and b.stowed) then return h.key end
end
shared.cb.itemModel = function(key)
  local it = items[key]
  return it and (model(it.model) or (it.standin and model(it.standin))) or nil
end
