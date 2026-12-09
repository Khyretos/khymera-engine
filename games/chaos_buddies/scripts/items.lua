-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- items.lua: the computers, item pickups and using the items (docs/SPEC.md
-- section 3 rows 8 and 9, section 4; design/04 "The computer", design/05).
--
-- At your team's computer, E (pad Y, the phone's Interact) opens the menu. A double click, 1 to 9, or the arrows and
-- Enter (pad: D-pad or stick picks, Y buys, B closes; phone: tap picks, Interact buys) order an item when the crates on your pad pay for it
-- (costs in data/items.json); an item you can't pay for is greyed out and
-- says how many crates are missing. The crates go and the item lies on the
-- pad: walk up and press E to take it (anyone can: steal it!). Left mouse
-- (pad right trigger) uses it. One item at a time: taking a new one drops
-- the old. Every player has their own menu, item and C4 (scripts/_people.lua).
--
-- Explosions tell the other scripts with hook "CbBlast" (pos, radius,
-- push m/s, person damage, who), so bodies and crates get thrown.

local items = assert(shared.cb.file("items"))
shared.cb = shared.cb or {}
local bases = shared.cb.bases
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

local AIMED = { pistol = true, smg = true, shotgun = true, grenade = true, c4 = true, bazooka = true } -- aim zooms over the shoulder
-- menu order, keys 1 to 9 and 0 (the guns together, 2026-11-27)
local ORDER = { "sledgehammer", "pistol", "smg", "shotgun", "bazooka", "grenade", "c4", "meteor_hammer", "morning_star", "drone", "motorbike" }
-- helpers that come by parachute instead of lying on the pad (ally.lua, items.json "summon"); after the
-- 10 numbered cards: picked with up/down or a click, ordered with Enter
if items.ally then ORDER[#ORDER + 1] = "ally" end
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
local function spotNear(person)
  local here = person.pos()
  for _, s in ipairs(spots) do
    if (s.pos - here):length() <= s.reach and (not s.team or s.team == person.team) then return s end
  end
end
shared.cb.nearSpot = spotNear

-- ---------------------------------------------------------------- menus
-- The computer's screen (Kees 2026-12-08, phone: "occupy the screen like the main menu", "the styling of the game", text
-- that fits): it covers the view as the title menu does (in split screen each player's own half), in the lobby room's
-- look (data/menu.rcss: site = Demolition Crew, garage = Cardboard & Marker, treehouse = Toy Box). On a phone held upright
-- it stops above the stick and the buttons, so Interact (over Jump) buys the picked card.
local menu = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f4f4; }
  div { display: block; }
  .panel { display: none; position: absolute; top: 0; bottom: 0; left: 0; right: 0; background-color: #0b0b0bd0; }
  body.split #panel1 { right: 50%; }
  body.split #panel2 { left: 50%; }
  .sheet { position: absolute; top: 4%; height: 84%; left: 50%; width: 1000dp; margin-left: -500dp; padding: 14dp 22dp;
           background-color: #141414f2; border-top: 8dp #f4c430; overflow: hidden; }
  body.split .sheet { left: 3%; width: 88%; margin-left: 0; }
  .head { display: block; height: 52dp; }
  .title { float: left; font-family: Black Ops One; font-size: 36dp; line-height: 46dp; color: #f4c430; font-effect: shadow(3dp 3dp #000000); }
  .close { float: right; font-family: Black Ops One; font-size: 20dp; color: #1b1b1b; background-color: #f4c430; padding: 8dp 16dp; margin-top: 4dp; }
  .close:hover { background-color: #ffe07a; }
  .pad { clear: both; font-weight: bold; font-size: 19dp; color: #1b1b1b; background-color: #f4c430; padding: 2dp 10dp; display: inline-block; }
  .how { font-size: 15dp; color: #d0d0d0; margin: 6dp 0 10dp 0; }
  .cards { display: block; overflow: hidden; }
  .card { float: left; box-sizing: border-box; width: 49.25%; height: 90dp; padding: 6dp 10dp 6dp 6dp; margin: 0 1.5% 7dp 0;
          background-color: #2a2a2a; border-left: 6dp #f4c430; font-size: 18dp; position: relative; }
  .card.right { margin-right: 0; }
  .ipic { position: absolute; left: 6dp; top: 6dp; width: 76dp; height: 76dp; background-color: #9a9a9a; }
  .ipic img { width: 76dp; height: 76dp; }
  .itext { margin-left: 86dp; }
  .name { font-family: Black Ops One; font-size: 19dp; }
  .key { color: #f4c430; }
  .cls { font-size: 13dp; color: #f4c430; margin-left: 6dp; }
  .about { font-size: 14dp; color: #d6d6d6; }
  .cost { font-size: 14dp; font-weight: bold; color: #f4c430; }
  .card.off { color: #8a8a8a; background-color: #1d1d1d; border-left-color: #6a5a20; }
  .card.off .ipic { opacity: 0.45; }
  .card.off .about { color: #707070; }
  .card.off .cost { color: #a08a40; }
  .card:hover { background-color: #3a3a3a; }
  .card.sel, .card.sel:hover { color: #1b1b1b; background-color: #f4c430; border-left-color: #1b1b1b; }
  .card.sel .key, .card.sel .cls, .card.sel .about, .card.sel .cost { color: #1b1b1b; }
  .info { display: none; font-weight: bold; }
  .got { font-size: 18dp; color: #9be59b; font-weight: bold; min-height: 24dp; margin: 2dp 0 4dp 0; }
  .got.bad { color: #e08a7a; }
  body.garage .got { color: #1d6b1d; }
  body.garage .got.bad { color: #a3271b; }
  .hint { clear: both; font-size: 16dp; font-weight: bold; color: #1b1b1b; background-color: #f4c430; padding: 4dp 10dp; margin-top: 6dp; }
  /* the lobby room's other looks (data/menu.rcss) */
  body.garage .sheet { background-color: #c99b5f; border-top: 4dp #6b4a2b; color: #2a1d10; }
  body.garage .title, body.garage .name, body.garage .close { font-family: Permanent Marker; color: #2a1d10; font-effect: none; }
  body.garage .close, body.garage .pad, body.garage .hint { background-color: #ffe27a; color: #2a1d10; }
  body.garage .how, body.garage .about { font-family: Patrick Hand; color: #3d2a16; }
  body.garage .card { background-color: #e7c690; border-left-color: #6b4a2b; color: #2a1d10; }
  body.garage .key, body.garage .cls, body.garage .cost { color: #c0392b; }
  body.garage .card.sel { background-color: #fff5dc; }
  body.treehouse .sheet { background-color: #231a3af2; border-top: 6dp #ffd23f; }
  body.treehouse .title, body.treehouse .name, body.treehouse .close { font-family: Lilita One; font-effect: none; }
  body.treehouse .title { color: #ffd23f; }
  body.treehouse .close, body.treehouse .pad, body.treehouse .hint { background-color: #ffd23f; color: #231a3a; }
  body.treehouse .how, body.treehouse .about { font-family: Fredoka; }
  body.treehouse .card { background-color: #fffaf0; color: #231a3a; border-left-color: #e8443a; }
  body.treehouse .about { color: #4a3f66; }
  body.treehouse .key, body.treehouse .cls, body.treehouse .cost { color: #e8443a; }
  body.treehouse .card.sel { background-color: #ffd23f; }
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
    body.garage .sheet { border-width: 3dp; border-color: #6b4a2b; }
    body.treehouse .sheet { border-width: 3dp; border-color: #ffd23f; }
    .title { font-size: 26dp; line-height: 38dp; }
    .close { font-size: 17dp; padding: 6dp 12dp; margin-top: 2dp; }
    .head { height: 40dp; padding-right: 56dp; } /* (Close clear of the pause button; the sheet starts under the FPS box) */
    .how { display: none; }
    .pad { font-size: 16dp; margin-bottom: 6dp; }
    .cards { position: absolute; top: 214dp; bottom: 6dp; left: 3%; width: 94%; }
    .card { height: 15.6%; padding: 4dp 6dp; margin-bottom: 1.2%; overflow: hidden; }
    .ipic { position: static; float: left; width: 50dp; height: 50dp; margin: 0 6dp 2dp 0; }
    .ipic img { width: 50dp; height: 50dp; }
    .itext { margin-left: 0; }
    .name { font-size: 20dp; }
    .cls { display: none; }
    .about { display: none; }
    .cost { font-size: 17dp; }
    .tail { display: none; } /* "costs 1 crate" on one line (n133 phone: with a two-line name the rest was cut off;
                               a card you can't afford is greyed anyway) */
    .info { display: block; font-size: 17dp; min-height: 46dp; margin: 0 0 2dp 0; }
    .got { font-size: 17dp; min-height: 40dp; }
    .hint { font-size: 15dp; padding: 3dp 8dp; }
  }
</style></head>
<body id="shopbody" class="site">
<div class="panel" id="panel1"><div class="sheet"><div class="head"><div class="title" id="title1">Computer</div><div class="close" id="close1" data-khy-tap="1">Close</div></div>
<div class="pad" id="pad1"></div><div class="how" id="how1"></div><div class="hint" id="hint1">Double-click an item to buy it (or press its number; 0 is 10). E or Close shuts it.</div><div class="got" id="got1"></div><div class="info" id="info1"></div>
<div class="cards" id="cards1"></div></div></div>
<div class="panel" id="panel2"><div class="sheet"><div class="head"><div class="title" id="title2">Computer</div><div class="close" id="close2" data-khy-tap="1">Close</div></div>
<div class="pad" id="pad2"></div><div class="how" id="how2"></div><div class="hint">D-pad or stick picks, Y buys, B closes.</div><div class="got" id="got2"></div><div class="info" id="info2"></div>
<div class="cards" id="cards2"></div></div></div>
</body>
</rml>]])

-- Player 1's hint follows the device in hand (hook InputStyle): a pad gets the D-pad words.
local KEYS_HINT = "Double-click an item to buy it (or press its number; 0 is 10). E or Close shuts it."
local TOUCH_HINT = "Tap an item, then Interact buys it (or double-tap it). Close shuts it."
local PAD_HINT = "D-pad or stick picks, Y buys, B closes."
-- the lobby room's look (Versus.cpp's rooms, data/menu.rcss's classes)
local ROOM_LOOK = { ["Site office"] = "site", ["Garage clubhouse"] = "garage", ["Treehouse"] = "treehouse" }
local function lookFor(room)
  local want = ROOM_LOOK[room or ""] or "site"
  for _, c in pairs(ROOM_LOOK) do ui.class(menu, "shopbody", c, c == want) end
end
hook.Add("CbLobbyRoom", "cb.items.look", lookFor)
lookFor(cblobby and cblobby.room and cblobby.room())
local function hintFor(style)
  ui.text(menu, "hint1", style == "keyboard" and KEYS_HINT or style == "touch" and TOUCH_HINT or PAD_HINT)
end
hook.Add("InputStyle", "cb.items.hint", hintFor)
if input.style then hintFor(input.style()) end -- (a phone starts on touch: no InputStyle comes, n126 said "Double-click")
local open = {} -- person id -> true while their menu is open
local openedAt = {} -- person id -> when it opened (the opening E is not also a closing one)
local computerSpot = {} -- team -> its computer's spot

local picked = {} -- person id -> the card picked (pad up/down, or a click)
local drawn = {}  -- panel -> the cards' text last written (rewritten only when it changes: a rewrite
                  -- between mouse down and up lost the click)
local function drawCards(n, have, sel)
  local rows = {}
  local picOf = shared.cb.picOf
  for i, key in ipairs(ORDER) do
    local it = items[key]
    local short = it.cost - have
    -- the item's own picture (hud.lua's models.icon cache); nothing while it is drawn
    local file = picOf and picOf(it)
    local pic = file and string.format('<img src="%s"/>', (file:gsub("&", "&amp;"):gsub('"', "&quot;"))) or ""
    rows[#rows + 1] = string.format('<div class="card%s%s%s" id="card%d_%d" data-khy-tap="1"><div class="ipic">%s</div><div class="itext"><span class="name"><span class="key">%s</span> %s</span>'
      .. '<span class="cls">%s</span><div class="about">%s</div><div class="cost">costs %d crate%s<span class="tail">%s</span></div></div></div>',
      short > 0 and " off" or "", i == sel and " sel" or "", i % 2 == 0 and " right" or "", n, i, pic, orderKey(i), it.label, it.card_kind or (it.slot == "tool" and "tool" or "weapon"), it.about or "",
      it.cost, it.cost == 1 and "" or "s",
      short > 0 and string.format(', you need %d more', short) or ", you can buy it")
  end
  -- a phone held upright shows only name, picture and price on the cards (big enough to read); what the picked one
  -- does goes in the line above them (Kees 8 Dec: the shop big and workable; n130's 13dp cards read as 9 px)
  local it = items[ORDER[sel] or ""]
  ui.text(menu, "info" .. n, it and string.format("%s: %s", it.label, it.about or "") or "")
  local text = table.concat(rows)
  if drawn[n] ~= text then drawn[n] = text; ui.rml(menu, "cards" .. n, text) end
end
local function drawMenu(person)
  local n = person.n
  local have = shared.cb.padValue and shared.cb.padValue(person.team) or #shared.cb.padCrates(person.team) -- worth, with the tiers
  ui.text(menu, "title" .. n, string.format("%s computer", shared.cb.teamName and shared.cb.teamName(person.team) or person.team or "Your"))
  ui.text(menu, "pad" .. n, string.format("You have %d crate%s on your pad", have, have == 1 and "" or "s"))
  ui.text(menu, "how" .. n, "Crates are money. An item costs 1 to 3 crates: order it and that many crates on your pad turn "
    .. "yellow. Break them (slap, hit or shoot) and the item is inside.")
  drawCards(n, have, picked[person.id] or 1)
end

-- Player 1's panel: the right of the whole window alone, the right of the
-- left half in split screen. Player 2's is always at the far right.
local lastSplit
local function placePanels()
  local split = shared.cb.count() > 1
  if split == lastSplit then return end
  lastSplit = split
  ui.class(menu, "shopbody", "split", split) -- (two columns of cards; in split screen each panel fits its own half)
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
  if on then ui.text(menu, "got" .. person.n, ""); lookFor(cblobby and cblobby.room and cblobby.room()) end
  if on then drawMenu(person) end
end

-- the shop has this person's buttons: while it is open and a moment after it shuts (the B or E that closed it is not
-- also a pick-up, a slap or a door: Kees 2026-12-08, "inputs never bleed between the shop and the game")
shared.cb.inShop = function(pid) return open[pid] ~= nil or khy.time() - (closedAt[pid] or -1) < 0.3 end

local openAsked = {} -- person -> on: another script's ask, done in this script's Think (its menu is this script's)
shared.cb.openMenu = function(person, on) openAsked[person] = on and true or false end -- (zz_proof's shopbuy)
for i = 1, math.min(10, #ORDER) do input.define("cb_order" .. i, "Computer: order item " .. i, orderKey(i)) end
input.define("cb_menu_up", "Computer: pick the item above", "Up", "dpad_up")
input.define("cb_menu_down", "Computer: pick the item below", "Down", "dpad_down")
input.define("cb_menu_left", "Computer: pick the item to the left", "Left", "dpad_left")
input.define("cb_menu_right", "Computer: pick the item to the right", "Right", "dpad_right")
input.define("cb_menu_order", "Computer: order the picked item", "Return")
input.define("cb_menu_close", "Computer: close (pad B)", nil, "b")
input.define("cb_menu_buy", "Computer: buy the picked item (pad Y)", nil, "y")

-- ---------------------------------------------------------------- pickups
-- The item where its last crate broke, lying on whatever is under that spot
-- (the crates left in the stack, or the pad), its bottom on the surface and
-- turning slowly so you see it (Kees 2026-11-23: it floated inside the crate
-- below). When you are close enough to take it, it glows (a pulsing tint:
-- the engine has no outline yet). Dropped items (a full slot) lie the same
-- way, for anyone.
local pickups = {} -- team (or "loose") -> list
local function restOn(at, m, scale)
  local top = Vec(at.x, at.y + 4, at.z)
  local hit = physics.raycast(top, Vec(0, -1, 0), 8)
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
  local p = { key = key, team = team, at = at, spin = 0, left = left, id = id }
  if m then
    p.inst = models.spawn(m, { pos = at, scale = scale })
  else
    p.body = physics.box { pos = Vec(at.x, floor + 0.13, at.z), size = Vec(0.5, 0.25, 0.5), color = Vec(0.95, 0.8, 0.2), static = true }
  end
  p.spot = addSpot { pos = at + Vec(0, 0.2, 0), label = "Take " .. it.label, reach = 1.8,
    shape = function() local c, h, y = itemBox(p); return c, h, y, it.label, "Take" end, use = function(person)
    if p.gone then return end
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
  DOUBLE_CLICK_S = 0.5, -- s between the two clicks (or taps) on a card that buy it
  SPOT_M = 0.7, -- m: a hit this near an earlier one is the same spot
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
-- For the rival: the first item lying on a pad (its spot) or nil.
shared.cb.pickupOn = function(team) return pickups[team] and pickups[team][1] end
shared.cb.takePickup = function(team)
  local p = pickups[team] and pickups[team][1]
  if not p then return nil end
  takeAway(p)
  return p.key
end

-- An order: the top crates of your stack turn yellow; break them (slap,
-- hammer, shoot) and the item is inside, on the pad (D28). One order at a
-- time per pad.
-- what breaking the yellow crates gives: an item on the pad, or (items.json "summon") a drop from the sky (ally.lua)
local function deliver(team, key, at)
  local it = items[key]
  if it.summon and shared.cb.summon then return shared.cb.summon(team, it.summon, at) end
  -- a vehicle is not held: it comes down by parachute (vehicles.lua)
  if it.class == "VEHICLE" and shared.cb.dropVehicle then return shared.cb.dropVehicle(team, key, at) end
  placePickup(team, key, at)
end
-- What a buy says in the menu (it stays open) and as a sound: the item and what comes next (Kees 2026-12-08: "some kind
-- of a small notification ... you just got an ally, or you just got a gun"); a buy that can't be says why.
local function bought(person, it, ok, why)
  local text
  if ok then
    local kind = it.card_kind or (it.slot == "tool" and "tool" or "weapon")
    text = string.format("You got %s %s (%s)! Break the %d yellow crate%s on your pad and pick it up.",
      kind == "helper" and "an" or "the", it.label, kind, it.cost, it.cost == 1 and "" or "s")
  else
    text = why
  end
  ui.text(menu, "got" .. person.n, text)
  ui.class(menu, "got" .. person.n, "ok", ok and true or false)
  ui.class(menu, "got" .. person.n, "bad", not ok)
  if audio and audio.event then audio.event(ok and "ui.activate" or "ui.error", {}) end
  drawMenu(person)
end
local function order(person, i)
  local key = ORDER[i]
  local it = key and items[key]
  if not it then return end
  if it.summon and shared.cb.canSummon and not shared.cb.canSummon(person.team, it.summon) then
    return bought(person, it, false, it.label .. ": your team already has one.")
  end
  local have = shared.cb.padValue and shared.cb.padValue(person.team) or 0
  if have < it.cost then
    return bought(person, it, false, string.format("%s costs %d crate%s: you have %d.", it.label, it.cost, it.cost == 1 and "" or "s", have))
  end
  -- online, a joiner's order is the host's to build (its crates are the host's)
  if shared.cb.hostDecides and shared.cb.sendOrder then
    shared.cb.sendOrder(person.team, key)
    return bought(person, it, true)
  end
  if not shared.cb.startBuild(person.team, it.cost, function(at)
    deliver(person.team, key, at)
    if fx then fx.play("confetti", at + Vec(0, 0.6, 0)) end
  end) then
    return bought(person, it, false, "Break the yellow crates of your last order first.")
  end
  print(string.format("%s ordered %s: break %d crate%s", person.id, it.label, it.cost, it.cost == 1 and "" or "s"))
  bought(person, it, true)
end
shared.cb.order = function(team, key)
  local it = items[key]
  if it.summon and shared.cb.canSummon and not shared.cb.canSummon(team, it.summon) then return false end
  return shared.cb.startBuild(team, it.cost, function(at) deliver(team, key, at) end)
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
for n = 1, 2 do
  ui.onClick(menu, "close" .. n, function()
    shared.cb.each(function(person) if person.n == n and open[person.id] then setOpen(person, false) end end)
  end)
  drawCards(n, 0, 1) -- the cards exist before their handlers are set
  for i = 1, #ORDER do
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
    -- E closes it; on a pad Y (the same use button) buys and B closes; on a phone Interact buys, Close shuts (Kees 2026-12-08)
    if person.pressed("cb_menu_close") and settled then return setOpen(person, false) end
    -- (by the button, not the device style: a pad's Y buys even while the last style seen was the keyboard's)
    if person.pressed("cb_menu_buy") and settled then return order(person, picked[person.id] or 1) end
    if person.pressed("interact") and settled then
      if style == "touch" then return order(person, picked[person.id] or 1) end -- (the phone's Interact, over Jump)
      return setOpen(person, false)
    end
    for i = 1, math.min(10, #ORDER) do
      if person.pressed("cb_order" .. i) then order(person, i) end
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
    local now = math.max(1, math.min(#ORDER, was + step))
    if now ~= was then
      picked[person.id] = now
      drawMenu(person)
      if audio and audio.event then audio.event("ui.focus", {}) end
    end
    if open[person.id] and person.pressed("cb_menu_order") then order(person, now) end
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
local function showHand(person)
  local h, b = held[person.id], bag[person.id]
  local it = h and items[h.key]
  if h and b and b.stowed and person.stow and person.stowed and twoHanded(person, it) then
    -- a two-handed tool goes on the back (TASKS 1.21), the hands free; taken out, it comes back round
    person.stow(true)
    return
  end
  if not h or (b and b.stowed) then
    person.hold(nil)
    return
  end
  if person.stow and person.stowed and person.stowed() then person.stow(false) end -- off the back, then held as usual
  -- our own plain stand-in (models/, CC0) when the pack's model is not installed
  local m = model(it.model) or (it.standin and model(it.standin))
  local opts = { low = it.hold_low or false, kg = it.kg or 1.5 }
  if twoHanded(person, it) then
    -- both hands on the handle, the shared hold (Kreative Destruction's: the editor's grips
    -- first, grip/support the fallback); the old one-hand hold is not used for it
    opts = { grip = it.grip or 0.3, support = it.support or 0.06, grab = true, twoHands = true, kg = it.kg or 5.5 }
  end
  local ok, why = person.hold(m, opts)
  if m and not ok then print(string.format("items: %s can't hold %s (%s)", person.id, it.label, tostring(why))) end
  person.holdAdjust(it.hold_turn and turnMatrix(it.hold_turn) or nil)
end

shared.cb.equip = function(person, key, left)
  local it = items[key]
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
    b.active, b.stowed = slot, false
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
input.define("cb_swap", "Swap weapon / tool", "R", "dpad_right")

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
input.define("cb_stow", "Put your item away / take it out", "G", "lb")

-- dir (optional): which way the pieces burst out (a hammer's swing; the
-- engine's rubble bundle takes it, older engines ignore it). Without it (C4,
-- grenade) they blow out from the blast.
local function boom(pos, it, who, dir)
  -- (unpacked: until the base has the rubble bundle, the API index knows 4 arguments)
  local args = { pos, it.blast_radius, it.blast_impulse, it.blast_push, dir }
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
shared.cb.boomFx = function(pos, it)
  local explosive = not it.fx and it.blast_impulse >= 1e6 -- a charge, a grenade or a rocket (the hammer passes fx)
  if explosive then
    -- an explosion (Kees 2026-11-24): the demolition effect (fireball, chunks, dust; batch 35, else
    -- the plain explosion), a flash that lights the scene, the bang and the rubble falling after it
    if fx and not fx.play("demolition", pos, { scale = 1.3 }) then fx.play("explosion", pos) end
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
  shared.cb.sfx("ground_slam", at.pos, 0.6, "Stone")
  shared.cb.impact("cb_hammer", at.pos, normal, 0.7, who)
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
    breakable.crack { hits = math.max(1, need - 1), burst = it.burst_push or 7,
      width = it.crack_width or 0.3, widen = it.crack_widen or 0.35, spot = K.SPOT_M,
      spall = it.crack_spall or 0 }
    local r = engineHit(at, swing or normal * -1, it.blast_impulse or 500000, 0.4)
    if r then
      h.hits = r.hits or (h.hits + 1)
      local burst = (r.flew or 0) > 0
      if fx then
        fx.play("stone_chips", at, { normal = normal, scale = 0.6 + 0.15 * h.hits })
        fx.play("dust", at, { normal = normal, scale = burst and 2.2 or (0.5 + 0.1 * h.hits) })
      end
      shared.cb.sfx(burst and "wall_burst" or "wall_hit", at, burst and 1.0 or 0.35 + 0.1 * h.hits, "Stone")
      shared.cb.impact(burst and "cb_hammer_burst" or "cb_hammer", at, normal, burst and 1 or math.min(1, 0.45 + 0.1 * h.hits), who)
      print(string.format("sledgehammer: hit %d, crack %.0f%% through, %d pieces thrown", h.hits, (r.depth or 0) * 100, r.flew or 0))
      if burst then
        for i, e in ipairs(hammered) do if e == h then table.remove(hammered, i) break end end
        hook.Run("CbWallBurst", at, who)
        hook.Run("CbBlast", at, it.reach_m or 2, it.burst_push or 7, it.person, who, who) -- crates and bodies round it, not the wielder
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
  h.hits = h.hits + 1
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
    blast_push = it.burst_push or 7, radius_m = it.reach_m, person = it.person, fx = "dust", melee = true }, who, swing or normal * -1)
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
local function sledgeLands(person, it, at, wall, dir)
  if wall then
    hammerWall(wall.pos, wall.normal, it, person.id, dir)
  elseif at and hammeredNear(at.pos) then
    -- a cracked stone of a spot being hammered (it stands proud of the wall
    -- now): still that spot's next hit (PC MVP24: it was a fresh hit, so no burst)
    hammerWall(at.pos, at.normal or dir * -1, it, person.id, dir)
  elseif at then
    hammerGround(at, it, person.id, dir)
  end
end
local landing = {} -- person id -> {it, at, wall, dir, waited}: a shared two-handed swing on its way
-- style: nil = the main swing (horizontal, from the top hand's side), "overhead"
-- = the alt fire (Kees 2026-11-25: back arched, over the head, down onto the spot)
local function sledgeSwing(person, it, style)
  local from = person.pos() + Vec(0, 1.2, 0)
  local at, wall, dir = strikeTarget(person, it.reach_m)
  local flat = Vec(dir.x, 0, dir.z)
  flat = flat:length() > 0.01 and flat:normalized() or person.facing()
  local target = at and at.pos or nil
  local face = at and at.normal and at.normal * -1 or nil
  if person.swing { seconds = it.swing_s or 0.9, hitAt = it.hit_at or 0.5, target = target, face = face, style = style } then
    -- the hit lands when the swing itself reaches hitAt (it may step up first): the Think hook below
    landing[person.id] = { it = it, at = at, wall = wall, dir = dir, waited = 0 }
    hook.Run("CbMelee", from, flat, it.reach_m, it.person, it.blast_push, person.id)
  end
end
use.sledgehammer = function(person, it) sledgeSwing(person, it) end
-- Alt fire (right mouse / left trigger, the engine's "aim"): the overhead swing.
shared.cb.altFire = function(pid)
  local person, h = shared.cb.people[pid], held[pid]
  if not person or not h or khy.time() < h.next then return false end
  local it = items[h.key]
  if h.key ~= "sledgehammer" or not twoHanded(person, it) then return false end
  h.next = khy.time() + (it.overhead_s or it.swing_s or 0.9)
  sledgeSwing(person, it, "overhead")
  if shared.cb.attack then shared.cb.attack(pid) end
  return true
end
hook.Add("Think", "cb.items.landing", function(dt)
  for pid, l in pairs(landing) do
    l.waited = l.waited + dt
    local person = shared.cb.people[pid]
    local s = person and person.swinging() or nil
    if (type(s) == "number" and s >= (l.it.hit_at or 0.5)) or s == nil or l.waited > 6 then
      landing[pid] = nil
      if person then sledgeLands(person, l.it, l.at, l.wall, l.dir) end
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
local function gun(person, it)
  local from, aim = person.eye()
  local start = from + aim * 1.0
  local muzzle = person.pos() + person.facing() * 0.6 + Vec(0, 1.3, 0)
  if fx then fx.play("muzzle_flash", muzzle, { normal = aim, scale = it.flash or 1 }) end
  gunSound(it.sound, muzzle, it.pitch, it.volume)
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
use.pistol = gun
use.smg = gun
use.shotgun = gun
-- The impact grenade (Kees 2026-11-23, D41): it goes off where it first
-- hits, half as strong as a C4 on walls and half as strong on people.
use.grenade = function(person, it)
  local _, dir = person.eye()
  local at = person.pos() + Vec(0, 1.5, 0) + person.facing() * 0.6
  person.strike({ "OverhandThrow", "Punch_Cross" }, { rate = 1.4, face = Vec(dir.x, 0, dir.z) })
  if audio and audio.event then pcall(audio.event, "weapon.swing", { pos = at, volume = 0.6 }) end -- the throw's whoosh
  shared.cb.throwC4(at, (dir + Vec(0, 0.25, 0)):normalized() * it.throw_speed, it, person.id, true)
end
-- C4 as in the destruction demo (task 132, Kees 2026-11-23, D39): aimed at
-- a wall within reach it is stuck on by hand; further away it is thrown and
-- sticks where it first lands (a wall, the floor, a crate). Q (pad RB) sets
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

-- The meteor hammer (Kees voice notes 2026-11-24, TASKS 1.35): a heavy head
-- on a chain. Hold fire to aim: a ring of dots on the ground shows where the
-- head will land. Thrown with the chain at full length (chain_m, within
-- sweet_m) it hits full strength and the ring turns yellow; shorter, half.
-- Let go of fire to throw: the head flies there and back on its chain.
local meteor = {} -- person id -> {aiming, ring = {decal ids}, at, ringAt, flight}
local function ringClear(m)
  if decal then for _, id in ipairs(m.ring) do decal.remove(id) end end
  m.ring = {}
end
-- Where the head lands for this aim: the crosshair's point on the ground,
-- no nearer than 2 m and no further than the chain reaches. full = at the
-- chain's full length (the sweet spot).
local function meteorSpot(person, it)
  local me = person.pos()
  local target = aimPoint(person, (it.chain_m or 7) + 6)
  local flat = Vec(target.x - me.x, 0, target.z - me.z)
  local d = flat:length()
  local dir = d > 0.01 and flat / d or person.facing()
  d = math.max(2, math.min(it.chain_m or 7, d))
  local spot = Vec(me.x, me.y, me.z) + dir * d
  local down = physics.raycast(spot + Vec(0, 3, 0), Vec(0, -1, 0), 8)
  if down then spot = down.pos end
  return spot, d >= (it.chain_m or 7) - (it.sweet_m or 0.9), dir
end
local function drawRing(m, spot, full, it)
  ringClear(m)
  if not decal then return end
  local r, n = it.sweet_m or 0.9, 10
  for i = 1, n do
    local a = i / n * math.pi * 2
    local id = decal.place("splat", spot + Vec(math.cos(a) * r, 0.05, math.sin(a) * r),
      { size = 0.4, color = full and Vec(1, 0.85, 0.1) or Vec(1, 1, 1), opacity = 1 })
    if id then m.ring[#m.ring + 1] = id end
  end
end
use.meteor_hammer = function(person, it)
  local m = meteor[person.id] or { ring = {} }
  meteor[person.id] = m
  if m.flight then return false end -- the head is still out
  m.aiming = true
  return false -- the throw is on letting go (below)
end
-- For filmed proofs: aim as if fire were held for `seconds`, then let go.
shared.cb.meteorAs = function(pid, seconds)
  local m = meteor[pid] or { ring = {} }
  meteor[pid] = m
  if m.flight then return false end
  m.aiming, m.releaseAt = true, khy.time() + (seconds or 1)
  return true
end
local function meteorThrow(person, it, m)
  m.aiming = false
  ringClear(m)
  local spot, full, dir = meteorSpot(person, it)
  local hand = person.pos() + Vec(0, 1.4, 0) + person.facing() * 0.4
  local k = full and 1 or 0.5
  print(string.format("meteor hammer: %s throws %.1f m%s", person.id, (spot - person.pos()):length(), full and ", full length: full strength" or ", short: half strength"))
  if person.strike then person.strike({ "Throw", "Punch_Cross" }, { rate = 1.1, face = dir }) end
  m.flight = { from = hand, to = spot, t = 0, out = it.throw_s or 0.4, k = k, dir = dir, spin = 0 }
  m.flight.head = headAt(nil, it, hand)
end
local function meteorLand(person, it, f)
  local k = f.k
  boom(f.to + Vec(0, 0.25, 0), { blast_impulse = (it.blast_impulse or 6e5) * k, blast_radius = it.blast_radius or 0.8,
    blast_push = (it.blast_push or 6) * k, radius_m = it.radius_m or 1.4, person = (it.person or 20) * k, body_push = (it.body_push or 8) * k,
    fx = "dust" }, person.id, f.dir)
  if fx then fx.play("impact_dirt", f.to, { scale = 1 + k }) end
end
hook.Add("Tick", "cb.items.meteor", function(dt)
  for pid, m in pairs(meteor) do
    local person = shared.cb.people[pid]
    local h = held[pid]
    local it = items.meteor_hammer
    if not person or not h or h.key ~= "meteor_hammer" then
      if m.aiming then m.aiming = false; ringClear(m) end
    elseif m.aiming then
      local let = m.releaseAt and khy.time() >= m.releaseAt or (not m.releaseAt and not person.held("fire"))
      if let then
        m.releaseAt = nil
        meteorThrow(person, it, m)
      elseif khy.time() >= (m.ringAt or 0) then
        m.ringAt = khy.time() + 0.1
        local spot, full = meteorSpot(person, it)
        drawRing(m, spot, full, it)
      end
    end
    local f = m.flight
    if f then
      f.t = f.t + dt
      local hand = person and (person.pos() + Vec(0, 1.4, 0) + person.facing() * 0.4) or f.from
      local u -- 0 at the hand, 1 at the spot: out, a beat on the ground, back
      if f.t < f.out then u = f.t / f.out
      elseif f.t < f.out + 0.25 then u = 1
      else u = math.max(0, 1 - (f.t - f.out - 0.25) / f.out) end
      if not f.landed and f.t >= f.out then f.landed = true; if person then meteorLand(person, it, f) end end
      local p = hand + (f.to - hand) * u + Vec(0, math.sin(u * math.pi) * 1.2 * (f.t < f.out and 1 or 0.3), 0)
      if u <= 0 and f.t > f.out then
        headGone(f.head)
        chainGone(f.chain)
        m.flight = nil
      else
        f.spin = (f.spin + 720 * dt) % 360
        f.head = headAt(f.head, it, p, f.spin)
        -- the chain: from just past the hand to the head
        local dir = p - hand
        f.chain = chainAt(f.chain, hand + dir * (0.25 / math.max(0.25, dir:length())), p)
      end
    end
  end
end)

-- The morning star (Kees voice notes 2026-11-24, TASKS 1.35): a spiked head
-- on a short chain. Hold fire and it whirls round over your head like a
-- helicopter, the circle tipped toward the front; the longer it whirls (up to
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
  st.since, st.angle = khy.time(), 0
  return false -- it hits on letting go (below)
end
-- For filmed proofs: whirl for `seconds`, then let go.
shared.cb.starAs = function(pid, seconds)
  local st = star[pid] or {}
  star[pid] = st
  if st.swing then return false end
  st.since, st.angle, st.releaseAt = khy.time(), 0, khy.time() + (seconds or 1)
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
      local hand = person.pos() + Vec(0, 1.95, 0) + person.facing() * 0.15 -- above the head, clear of the body
      if st.since then
        -- whirling: a circle over the head, tipped 30 degrees toward the front
        local held_s = khy.time() - st.since
        st.angle = st.angle + dt * (6 + 8 * math.min(1, held_s / (it.spin_s or 1.2)))
        local f = person.facing()
        local side = Vec(-f.z, 0, f.x)
        local r = (it.reach_m or 2.6) * 0.55
        local fwd = math.cos(st.angle) * r
        local p = hand + Vec(0, 0.35, 0) + side * (math.sin(st.angle) * r) + f * (fwd * 0.87) + Vec(0, -fwd * 0.5, 0)
        starDraw(st, hand, p)
        local let = st.releaseAt and khy.time() >= st.releaseAt or (not st.releaseAt and not person.held("fire"))
        if let then
          local target, dir = aimPoint(person, (it.reach_m or 2.6) + 4)
          local flat = Vec(dir.x, 0, dir.z)
          flat = flat:length() > 0.01 and flat:normalized() or f
          local to = person.pos() + Vec(0, 1.2, 0) + flat * (it.reach_m or 2.6)
          if target and (target - hand):length() < (it.reach_m or 2.6) + 1.2 then to = hand + (target - hand):normalized() * (it.reach_m or 2.6) end
          st.swing = { from = p, to = to, t = 0, dir = flat, k = math.max(0.4, math.min(1, held_s / (it.spin_s or 1.2))) }
          st.since, st.releaseAt = nil, nil
          if person.strike then person.strike({ "Melee_Hook", "Punch_Cross" }, { rate = 1.2, face = flat }) end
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
  if not shared.cb.launchDrone then return false end
  return shared.cb.launchDrone(person.team, person.pos() + Vec(0, 2.2, 0) + person.facing() * 0.5, person.id)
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
      if person.strike then person.strike({ "Interact", "Punch_Jab" }, { rate = 1.3, face = n.normal * -1 }) end
      return true
    end
  end
  -- further: thrown so it lands where the crosshair is (or a flat lob ahead)
  local from = chest + person.facing() * 0.5
  local v
  if target then
    v = lob(from, target, it.throw_speed or 11)
  else
    v = (Vec(dir.x, 0, dir.z):normalized() + Vec(0, 0.35, 0)):normalized() * (it.throw_speed or 11)
  end
  print(string.format("C4: %s throws one from %.1f %.1f %.1f at %s", person.id, from.x, from.y, from.z,
    target and string.format("%.1f %.1f %.1f", target.x, target.y, target.z) or "nothing (lob)"))
  shared.cb.throwC4(from, v, it, person.id)
  if person.strike then person.strike({ "Throw", "Punch_Cross" }, { rate = 1.2, face = dir }) end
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
        shared.cb.plant(pos, normal, f.it, f.who)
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
shared.cb.plant = function(pos, normal, it, who)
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
    if h and h.key == "c4" and not (b and b.stowed) and not shared.cb.carriedBy(person.id) then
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

-- Sets off every C4 `who` has stuck on (a person id or "rival"), and says how many: as in the
-- destruction demo (armCharges, Tools.cpp), a rising arming beep, then they
-- beep and blink fast for arm_s (0.7 s) and go: you know it's coming.
local ARM_BEEP, BEEP = audio and audio.beep and audio.beep(1500, 0.3), audio and audio.beep and audio.beep(2600, 0.05)
shared.cb.detonate = function(who)
  local n, now = 0, khy.time()
  for _, c in ipairs(charges) do
    if c.who == who and not c.armed then
      n = n + 1
      c.armed = now + (c.it.arm_s or 0.7)
      if ARM_BEEP then audio.play(ARM_BEEP, { pos = c.pos, volume = 0.7, range = 20 }) end
    end
  end
  print(string.format("C4: %s sets off %d (they go in %.1f s)", who, n, items.c4.arm_s or 0.7))
  -- the thumb on the detonator (the demo's Place on arming)
  local person = shared.cb.people and shared.cb.people[who]
  if n > 0 and person and person.strike then person.strike({ "Interact", "Punch_Jab" }, { rate = 1.3 }) end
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
input.define("cb_detonate", "Set off your C4", "Q", "rb")
-- Uses the item in a person's hand once (left mouse / right trigger; tests call it too).
shared.cb.useHeld = function(pid)
  local person, h = shared.cb.people[pid], held[pid]
  if not person or not h or khy.time() < h.next then return false end
  local it = items[h.key]
  h.next = khy.time() + (it.swing_s or it.every_s or 0.5)
  local spent = use[h.key](person, it)
  -- any weapon used ends your spawn protection (rules.lua; the cloud hammer
  -- film still showed "protection 2 s" after four hits on a wall)
  if spent ~= false and it.slot == "weapon" and shared.cb.attack then shared.cb.attack(person.id) end
  if h.left and spent ~= false then
    h.left = h.left - 1
    if h.left <= 0 then unequip(person) end
  end
  return spent ~= false
end

hook.Add("Think", "cb.items.use", function()
  if shared.cb.over then return end
  shared.cb.each(function(person)
    if open[person.id] or (shared.cb.isDown and shared.cb.isDown(person.id)) then -- the menu, or knocked out (knockout.lua)
      if person.aim then person.aim(false) end
      return
    end
    local h, b = held[person.id], bag[person.id]
    local stowed = b and b.stowed
    if h and person.pressed("cb_stow") and not shared.cb.carriedBy(person.id)
        and not (shared.cb.plankHeld and shared.cb.plankHeld(person.id)) then shared.cb.stow(person.id, not stowed) end
    if b and not stowed and person.pressed("cb_swap") and not open[person.id] then swap(person) end
    -- a slap beats a gun: just slapped, you can't fire (slap.lua)
    -- an automatic gun (items.json auto: the SMG) keeps firing while the button is held
    local auto = h and items[h.key] and items[h.key].auto
    local pull = person.pressed("fire") or (auto and person.held("fire"))
    if not stowed and pull and not (shared.cb.gunBlocked and shared.cb.gunBlocked(person.id)) then shared.cb.useHeld(person.id) end
    if not stowed and person.pressed("aim") then shared.cb.altFire(person.id) end
    -- Aiming over the shoulder (SPEC 3 #12) with what you shoot or throw: held right mouse / left trigger.
    -- The sledgehammer and the chain weapons use that button for their alt fire, so they don't zoom.
    if person.aim then person.aim(not stowed and h ~= nil and AIMED[h.key] == true and person.held("aim")) end
    if person.pressed("cb_detonate") then shared.cb.detonate(person.id) end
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
