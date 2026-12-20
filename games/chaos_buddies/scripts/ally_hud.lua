-- ally_hud.lua: a small card per buddy on your team beside the crate counter (Kees 9 Dec 18:06), player 1.
-- Each card: the buddy's picture on its team colour with its number (the D-pad slot: left 1, up 2, right 3),
-- a vertical green health bar, the order it is on. A hit flashes the card red and shakes it; what the buddy
-- says pops up as a bubble over its card. Orders go through the D-pad rings (rings.lua).
-- Emotes / taunts later: shared.cb.allyEmote(allyId, text) or hook.Call("CbAllyEmote", allyId, text) puts a
-- bubble on that card (the emote wheel will call it).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match

-- G698 log: this file's documents ask for Black Ops One, and Versus loaded it only on its first update (after the scripts built
-- their documents: 'not loaded', Noto Sans). Load the face here first; UiModule::loadFont skips a face it has.
if ui and ui.font then pcall(ui.font, "fonts/BlackOpsOne-Regular.ttf") end
local LEFT = tune.number("allyHud.left2", 28, 0, 1200, "Buddy cards: distance from left edge (dp)", "Where the buddy cards start: in line with the crate counter (Kees 9 Dec: above the crate icon, left to right).")
local BOTTOM = tune.number("allyHud.bottom2", 150, 0, 900, "Buddy cards: distance from bottom (dp)", "Height of the buddy cards' bottom edge: just over health and crates.")
-- The portrait: a cowboy shot (head to the thighs) cut from the buddy's picture (Kees 9 Dec: "the torso, like a cowboy
-- shot ... viewed vertically, stacked up horizontally"). The picture is the whole body; these zoom and move it.
-- The picture itself is framed head to thighs (models.portrait's frame, PIC_FROM), so those fill its 128 px (Kees 10 Dec
-- 16:49: "the portrait image looks low quality": the whole body was drawn, a third of it shown, blown up 3x).
local PIC_FROM = tune.number("allyHud.picFrom", 0.42, 0, 0.9, "Buddy portrait: lowest part framed (0 feet, 1 head)", "The buddy's picture frames its body from this part of its height up: higher is a closer, sharper shot of fewer legs. Takes effect in the next match (pictures are drawn once).")
local PIC_W = tune.number("allyHud.picWidth3", 100, 40, 400, "Buddy portrait zoom (dp)", "How wide the buddy's picture is drawn behind the card's window: bigger is closer.")
local PIC_TOP = tune.number("allyHud.picTop3", -6, -200, 50, "Buddy portrait up/down (dp)", "Moves the picture in the card's window: lower numbers show more of the body, less above the head.")
local TOUCH_BOTTOM = tune.number("allyHud.touchBottom", 36, 0, 90, "Buddy cards on a phone: bottom edge (% of screen)", "Phone portrait: how far up the buddy cards sit (above health and crates).")
-- the phone column (hud.lua phoneHud, Kees 14 Dec 15:55: map, item bar, buddies, crates, health, stick): the cards just
-- over health and crates, in dp from the bottom (0: TOUCH_BOTTOM's % as before)
local TOUCH_BOTTOM_DP = tune.number("allyHud.touchBottomDp", 320, -- (284 -> 320: over health, now 225 dp up; LIST dfa439c21)
  0, 1200, "Buddy cards on a phone: bottom edge (dp)",
  "Phone portrait: dp from the bottom to the buddy cards (over health and crates, hud.lua Phone HUD). 0: the % above.")
-- on its side (hud.lua Phone HUD SIDE_*): the cards under the map and the item bar, smaller, over the stick
local SIDE_TOP_DP = tune.number("allyHud.sideTopDp", 162, 0, 900, "Buddy cards on a phone on its side: top edge (dp)",
  "Phone on its side: dp from the top to the buddy cards (under the map and the item bar). 0: where they were.")
local SIDE_SCALE = tune.number("allyHud.sideScale", 0.6, 0.3, 1, "Buddy cards on a phone on its side: size",
  "Phone on its side: the cards' size (the screen is about 390 dp tall: map, item bar, cards and the stick share it).")
local SHAKE_S = tune.number("allyHud.shakeS", 0.45, 0, 2, "Buddy card hit shake (s)", "How long a buddy's card shakes and flashes red after a hit.")
local BUBBLE_S = tune.number("allyHud.bubbleS", 3.0, 0, 10, "Buddy bubble time (s)", "How long what a buddy says stays over its card.")
-- up to 12 buddies (Kees 14 Dec 21:45: "2x4 or 3x4, 12, that would be the max"; KHY_OPTION_TEAM_SIZE up to 13)
local MAX = 12
-- the phone held upright: the cards in rows of PHONE_PER_ROW, PHONE_ROW_DP apart, at PHONE_SCALE; buddies first, then the
-- drone, then your vehicle. Kees 15 Dec 07:16 (the 14 Dec "towards the top ... below the toolbar" was read as the top
-- left): they sit on the crates ("0/64") and stack UP from there toward the item bar; the first row is the lowest.
-- hud.lua's Phone HUD gives the crates' top (shared.cb.phoneMap().cardsBottom).
local PHONE_PER_ROW = tune.number("allyHud.phonePerRow", 2, 1, 4, "Buddy cards on a phone upright: cards a row",
  "Phone upright: how many buddy cards sit side by side under the item bar (Kees 14 Dec: rows of 2).")
local PHONE_ROW_DP = tune.number("allyHud.phoneRowDp", 136, 100, 200, "Buddy cards on a phone upright: row height (dp)",
  "Phone upright: dp from one row of buddy cards to the next (a card is 126 dp tall, its badge 10 dp over it).")
local PHONE_SCALE = tune.number("allyHud.phoneScale", 0.9, 0.5, 1.2, "Buddy cards on a phone upright: size",
  "Phone upright: the cards' size (12 buddies, the drone and a vehicle fill 7 rows of 2 between the item bar and health).")

local cards = {}
-- the drone's card (Kees 9 Dec 21:53: "have the drone appear like as an ally ... the drone in a cowboy view"): after the
-- buddies, while your team's drone flies
-- then your vehicle's, only while you sit in it (Kees 10 Dec 16:49: "put the vehicle health bar just like the buddies and
-- the drone ... and the amount of crates inside of it"; "vehicles can be stolen, so you only see the vehicle if you're inside")
local CARDS = MAX + 2
local arrived, arrivedN, numShown = {}, 0, {} -- (card numbers in order of arrival: ally id / "drone" -> when it came)
local ARRIVAL = khy.option("arrival_numbers") ~= "0"
local DRONE_CARD, CAR_CARD = MAX + 1, MAX + 2
for i = 1, CARDS do
  cards[#cards + 1] = string.format([[<div class="card" id="card%d"><div class="bub" id="bub%d"></div><div class="face" id="face%d"><div class="pic" id="pic%d"></div><div class="mk" id="mk%d"></div><div class="num" id="num%d">%d</div></div><div class="kb" id="kb%d"></div><div class="bar"><div class="fill" id="fill%d"></div></div><div class="eq" id="eq%d"></div><div class="ord" id="ord%d"></div></div>]], i, i, i, i, i, i, i, i, i, i, i)
end
-- A card's place is its slot's class "s<k>" (0 first): one row on a PC or a phone on its side, rows of PHONE_PER_ROW
-- up from the bottom on a phone held upright (the drone's and the vehicle's slot follow the buddies', so no fixed ids)
local function slotRules(phone)
  local out = {}
  for k = 0, CARDS - 1 do
    if phone then
      out[#out + 1] = string.format("body.touch.phcol .card.s%d { left: %ddp; top: auto; bottom: %ddp; }", k,
        72 * (k % PHONE_PER_ROW), PHONE_ROW_DP * (k // PHONE_PER_ROW))
    else
      out[#out + 1] = string.format(".card.s%d { left: %ddp; }", k, 72 * k)
    end
  end
  return table.concat(out, " ")
end
local doc = ui.open(string.format([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Noto Sans; pointer-events: none; }
  #allies { position: absolute; left: %ddp; bottom: %ddp; width: 362dp; height: 150dp; }
  /* the room above the cards on a phone held upright (its height: the item bar's bottom, set once hud.lua has it) */
  /* a phone held upright: the cards' base, its bottom just over the crates (set once hud.lua has it); elsewhere it is
     static, so that bottom means nothing */
  #phbase { position: static; }
  #grid { position: relative; width: 100%%; height: 150dp; }
  /* the game's look, no box (Kees 9 Dec 21:59: "the ally portrait looks good, but ... more akin to what our UI is, more
     dynamic"): the portrait in a slanted white frame on the team colour, the number big and outlined on its corner, the
     health a slanted bar beside it, the order in outlined letters under it; hit, the frame flashes red and shakes */
  .card { display: none; position: absolute; bottom: 0; width: 64dp; height: 126dp; }
  %s
  .face { position: absolute; left: 4dp; top: 4dp; width: 44dp; height: 80dp; border-radius: 6dp; background-color: #888888; overflow: hidden;
          border: 3dp #ffffff; transform: skewX(-6deg); }
  .card.hit .face { border-color: #ff3a30; }
  .pic { position: absolute; left: %ddp; top: %ddp; width: %ddp; height: %ddp; }
  .pic img { width: %ddp; height: %ddp; }
  .mk { position: absolute; left: 20dp; top: 2dp; width: 22dp; height: 22dp; }
  .mk img { width: 22dp; height: 22dp; }
  .num { position: absolute; left: -2dp; top: 52dp; width: 22dp; height: 28dp; color: #ffffff; font-size: 24dp; font-weight: bold;
         text-align: center; font-effect: outline(3dp #1c1424); }
  /* the buddy's kind (Kees 10 Dec: full team colours, each kind told apart by a badge): a line icon on the frame's corner */
  /* centred over the portrait (Kees 10 Dec 16:49: "align it with the center of the portrait image"): the frame's centre is
     4 + (44 + 2 x 3) / 2 = 29dp from the card's left, the badge 22 + 2 x 2 = 26dp wide */
  /* G559 (Kees 10 Dec 22:02): the circle shows what the buddy is doing, an icon and no words; over the frame and the
     bar (z-index), clear of the bar itself */
  .kb { position: absolute; left: 16dp; top: -10dp; width: 22dp; height: 22dp; line-height: 22dp; border-radius: 11dp; z-index: 2;
        background-color: #1c1424; border: 2dp #ffffff; color: #ffffff; font-family: tabler-icons; font-size: 14dp; text-align: center; }
  .ord .ti { font-family: tabler-icons; font-size: 15dp; text-transform: none; }
  .bar { position: absolute; right: 4dp; top: 6dp; width: 9dp; height: 80dp; border-radius: 3dp; background-color: #1c1424;
         border: 2dp #ffffff; transform: skewY(-6deg); }
  .fill { position: absolute; left: 0; bottom: 0; width: 100%%; height: 80dp; border-radius: 1dp; background-color: #3ad15a; }
  /* the order in up to two lines in the card's own width (PC check 10 Dec: "FOLLOW YOU" was cut off at 80dp in 13dp) */
  .ord { position: absolute; left: -3dp; bottom: 0; width: 70dp; font-family: Black Ops One; font-size: 11dp; line-height: 12dp;
         color: #ffffff; text-align: center; font-effect: outline(2dp #1c1424); text-transform: uppercase; }
  /* what it holds (Kees 10 Dec 14:39: "equipment squares under the health bar"): its own weapon (fists, katana, laser,
     super fists), its weapon slots and its tool slot, a line icon in each; an empty slot is a dim square */
  .eq { position: absolute; left: 2dp; top: 88dp; width: 64dp; height: 15dp; }
  .sq { display: inline-block; position: relative; width: 13dp; height: 13dp; line-height: 13dp; margin-right: 2dp; border: 1dp #ffffff;
        border-radius: 2dp; background-color: #1c1424d0; color: #ffffff; font-family: tabler-icons; font-size: 10dp; text-align: center; }
  .sq.own { border-color: #ffcc44; color: #ffcc44; }
  .sq.empty { border-color: #ffffff60; }
  .cap { font-family: Noto Sans; font-size: 9dp; font-weight: bold; color: #ffffff; font-effect: outline(1dp #1c1424); }
  .sq .n { position: absolute; right: -3dp; bottom: -4dp; font-family: Noto Sans; font-size: 8dp; font-weight: bold; font-effect: outline(1dp #1c1424); }
  /* what a buddy says: a speech bubble with its tail on the portrait */
  .bub { display: none; position: absolute; left: -6dp; bottom: 148dp; width: 120dp; padding: 3dp 6dp; border-radius: 10dp;
         background-color: #f4f4f0; color: #1c1424; font-size: 12dp; font-weight: bold; border: 2dp #1c1424; }
  @media (orientation: portrait) {
    body.touch #allies { left: 8dp; bottom: %s; }
    body.touch.phcol #allies { top: auto; bottom: 0dp; height: 0dp; }
    body.touch.phcol #phbase { position: absolute; left: 0dp; bottom: %s; width: 1dp; height: 0dp; }
    /* (G798 at HUD 1.0: a buddy's speech bubble lay over the red house) upright, beside its card, not over it */
    body.touch.phcol .bub { bottom: auto; top: 0dp; left: 140dp; }
    body.touch.phcol #grid { height: 0dp; transform: scale(%.2f); transform-origin: 0dp 0dp; }
    %s
  }
  %s
</style></head>
<body id="allybody"><div id="allies" data-hud="allies" data-hud-label="Buddy cards"><div id="phbase"><div id="grid">%s</div></div></div></body></rml>]],
  LEFT, BOTTOM, slotRules(false), math.floor((44 - PIC_W) / 2), PIC_TOP, PIC_W, PIC_W, PIC_W, PIC_W,
  (TOUCH_BOTTOM_DP > 0 and khy.option("phone_hud") ~= "0") and (math.floor(TOUCH_BOTTOM_DP) .. "dp") or (math.floor(TOUCH_BOTTOM) .. "%"),
  math.floor(TOUCH_BOTTOM_DP) .. "dp", PHONE_SCALE, slotRules(true),
  (SIDE_TOP_DP > 0 and khy.option("phone_hud") ~= "0") and string.format(
    "@media (orientation: landscape) { body.touch #allies { left: 8dp; top: %ddp; bottom: auto; transform: scale(%.2f); transform-origin: 0dp 0dp; } }",
    math.floor(SIDE_TOP_DP), SIDE_SCALE) or "",
  table.concat(cards)))
-- the drone's picture: the whole drone in the middle of its window, a little high (Kees 10 Dec: "not centered ... move the
-- drone a little bit up so you can see the front"); the buddies' pictures are zoomed on the body, the drone's is not
local DRONE_W = tune.number("allyHud.dronePicWidth", 70, 30, 200, "Drone portrait size (dp)", "How big the drone's picture is in its card's window.")
local DRONE_TOP = tune.number("allyHud.dronePicTop", 4, -60, 60, "Drone portrait up/down (dp)", "Lower numbers raise the drone in its card's window.")
do
  local d = "pic" .. DRONE_CARD
  ui.property(doc, d, "left", string.format("%ddp", math.floor((44 - DRONE_W) / 2)))
  ui.property(doc, d, "top", string.format("%ddp", DRONE_TOP))
  ui.property(doc, d, "width", string.format("%ddp", DRONE_W))
  ui.property(doc, d, "height", string.format("%ddp", DRONE_W))
end

-- Over each of your buddies' heads: a small circle in the team colour with its number, the same as its card's (Kees 10 Dec:
-- "instead of ... blue ally ... and a lot of text above the character, just give them like a number ... a little
-- circle"). ally.lua's text signs are off (tune ally.textSigns).
local MARK = tune.table("ally_marks", { ON = 1, SIZE = 26, ABOVE_M = 2.2 }, "Buddy marks")
local marks = {}
for i = 1, MAX do marks[#marks + 1] = string.format('<div class="mk" id="mk%d"><span id="mkn%d">%d</span><div class="mb" id="mb%d"></div></div>', i, i, i, i) end
local mdoc = ui.open(string.format([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Black Ops One; pointer-events: none; }
  .mk { display: none; position: absolute; width: %ddp; height: %ddp; margin-left: -%ddp; margin-top: -%ddp;
        border-radius: %ddp; border: 2dp #ffffff; text-align: center; color: #ffffff; font-size: %ddp; line-height: %ddp;
        font-effect: outline(2dp #1c1424); }
  .mb { position: absolute; right: -%ddp; top: -%ddp; width: %ddp; height: %ddp; line-height: %ddp; border-radius: %ddp;
        background-color: #1c1424; border: 1dp #ffffff; font-family: tabler-icons; font-size: %ddp; text-align: center; font-effect: none; }
</style></head><body>%s</body></rml>]], MARK.SIZE, MARK.SIZE, MARK.SIZE // 2, MARK.SIZE // 2, MARK.SIZE // 2,
  math.floor(MARK.SIZE * 0.62), MARK.SIZE,
  MARK.SIZE // 3, MARK.SIZE // 3, MARK.SIZE * 2 // 3, MARK.SIZE * 2 // 3, MARK.SIZE * 2 // 3, MARK.SIZE // 3, MARK.SIZE // 2,
  table.concat(marks)))
local mlast = {}
local function mset(id, name, value) local k = id .. "." .. name; if mlast[k] ~= value then mlast[k] = value; ui.property(mdoc, id, name, value) end end

local function setStyle(s) ui.class(doc, "allybody", "touch", (s or "keyboard") == "touch") end
-- the phone column (hud.lua Phone HUD): "phcol" on the body (never "ph": hud.lua's .ph is the health plus's bar)
ui.class(doc, "allybody", "phcol", khy.option("phone_hud") ~= "0")
setStyle(input.style and input.style() or "keyboard")
hook.Add("InputStyle", "cb.ally_hud.style", setStyle)

-- a buddy kind's badge (items.json buddy.badge) as a tabler glyph: regular user, ninja karate, soldier military rank,
-- cyborg robot, super bolt
local BADGE = { regular = "&#xEB4D;", ninja = "&#xED32;", soldier = "&#xEFCF;", cyborg = "&#xF00B;", super = "&#xEA38;" }
-- what a buddy is doing (G559), by its state (ally.lua setState), else its order: a crate run, carrying, attacking,
-- defending, following, holding a spot, taking an item, bringing it, hauling a cart or car, getting a weapon (G578), idle
local DOING = { fetch = "&#xEAFF;", carry = "&#xEA45;", attack = "&#xF132;", guard = "&#xF132;", defend = "&#xEB24;",
  follow = "&#xEC87;", stay = "&#xEC2E;", take = "&#xF091;", bring = "&#xEB68;", haul = "&#xEBC4;", arm = "&#xEF91;", idle = "&#xF228;" }
local function doing(a)
  if a.item then return DOING.bring end
  if a.carrying then return DOING.carry end
  return DOING[a.state] or DOING[a.order] or DOING.idle
end
if ui and ui.font then pcall(ui.font, "assets/fonts/tabler-icons.ttf") end
-- the equipment squares' line icons: its own weapon, a gun, a melee weapon, a tool
local GLOVE = { model = "POLYGON_Prototype/SM_Prop_BoxingGlove_01" } -- (the slap's picture, as hud.lua's)
local OWN = { fists = "&#xF091;", katana = "&#xF030;", laser = "&#xEB35;", super = "&#xEA38;" }
local GUN, MELEE, TOOL = "&#xEB35;", "&#xEF91;", "&#xEB40;"
local ITEMS = shared.cb.file and shared.cb.file("items") or {}
local function squares(a)
  local g = a.gear or {}
  local out = {}
  local glove = a.inherent == "fists" and shared.cb.picOf and shared.cb.picOf(GLOVE)
  if glove then
    -- bare fists: the boxing glove, as on your own item bar (Kees 14 Dec 16:02: "still, the old fist logo is appearing")
    out[#out + 1] = string.format('<span class="sq own"><img src="%s" style="width: 13dp; height: 13dp;"/></span>', (glove:gsub('"', "&quot;")))
  elseif a.inherent and OWN[a.inherent] then out[#out + 1] = '<span class="sq own">' .. OWN[a.inherent] .. '</span>' end
  local w = g.weapons or {}
  for k = 1, math.max(a.weaponSlots or 0, #w) do
    local it = w[k] and ITEMS[w[k]]
    out[#out + 1] = it and ('<span class="sq">' .. (it.range_m and GUN or MELEE) .. '</span>') or '<span class="sq empty"></span>'
  end
  if g.tool then
    out[#out + 1] = string.format('<span class="sq">%s<span class="n">%d</span></span>', TOOL, g.toolLeft or 1)
  else
    out[#out + 1] = '<span class="sq empty"></span>'
  end
  return table.concat(out)
end
-- the portrait's window: the team colour, or a light grey when that is too dark (PC check 10 Dec: a black team's buddy,
-- now in the team's own black, vanished on its black card)
local DARK_LUMA = tune.number("allyHud.darkLuma", 0.3, 0, 1, "Buddy card: dark team colour", "A team colour darker than this (0..1) gets a light grey window behind its buddies' portraits.")
local function faceHex(team)
  local hex = shared.cb.teamHex and shared.cb.teamHex(team) or "#888888"
  local r, g, b = tostring(hex):match("^#(%x%x)(%x%x)(%x%x)")
  if r and (0.299 * tonumber(r, 16) + 0.587 * tonumber(g, 16) + 0.114 * tonumber(b, 16)) / 255 < DARK_LUMA then return "#c9cbd2" end
  return hex
end
local function rmlText(t) return (tostring(t):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;")) end

local last = {}
local function set(id, name, value) local k = id .. "." .. name; if last[k] ~= value then last[k] = value; ui.property(doc, id, name, value) end end
local function text(id, value) local k = id .. ".t"; if last[k] ~= value then last[k] = value; ui.rml(doc, id, value) end end
local function class(id, name, on) local k = id .. "." .. name .. "?"; if last[k] ~= on then last[k] = on; ui.class(doc, id, name, on) end end
-- card i in slot k (class s<k>, slotRules)
local slotOf = {}
local function slot(i, k)
  if slotOf[i] == k then return end
  if slotOf[i] then ui.class(doc, "card" .. i, "s" .. slotOf[i], false) end
  slotOf[i] = k
  ui.class(doc, "card" .. i, "s" .. k, true)
end

local emotes = {} -- ally id -> { text, at }
shared.cb.allyEmote = function(id, words) emotes[id] = { text = words, at = khy.time() } end
hook.Add("CbAllyEmote", "cb.ally_hud", function(id, words) shared.cb.allyEmote(id, words) end)

local ALLY_PIC
local function picture()
  if ALLY_PIC == nil then
    local it = shared.cb.data and shared.cb.data.items and shared.cb.data.items.ally
    ALLY_PIC = (it and shared.cb.picOf and shared.cb.picOf(it)) or false
    if ALLY_PIC == false and (khy.time() < 20) then ALLY_PIC = nil end -- (the picture cache may still be drawing it)
  end
  return ALLY_PIC or nil
end

-- the same order as the D-pad slots (ally.lua buddiesOf): the dropped-in buddies by number, the bought one last
local function mine(team)
  local list = {}
  for _, a in ipairs(shared.cb.allies and shared.cb.allies() or {}) do if a.team == team then list[#list + 1] = a end end
  table.sort(list, function(x, y)
    if (x.n ~= nil) ~= (y.n ~= nil) then return x.n ~= nil end
    return (x.n or 0) < (y.n or 0)
  end)
  return list
end

-- Each buddy's own picture, in the pose it stands in (Kees 9 Dec 21:53: "still in T pose ... looking at his back"):
-- models.portrait draws the copy as it stands, facing the camera, once a second after it appears standing (idle).
local portraits = {} -- ally id -> { file, firstSeen, asked }
-- One portrait per team and buddy kind, from a standing copy painted like those buddies (ally.lua shared.cb.allySitter):
-- the real buddies are always on the move (PC check 10 Dec: drawn mid-run, low in the card). The shop's buddy cards
-- use the same pictures (Kees 10 Dec: not the general person icon).
local function portraitFor(team, kind)
  if not (models.portrait and shared.cb.allySitter) then return nil end
  kind = kind or "ally"
  local key = "team_" .. tostring(team) .. "_" .. kind
  local p = portraits[key]
  if not p then p = {}; portraits[key] = p end
  if p.file then return p.file end
  local inst, since = shared.cb.allySitter(team, kind)
  if not inst then return nil end
  if khy.time() - since < 1.0 then return nil end -- (its idle playing first)
  -- the team's colours in the picture's key (G586, Kees 10 Dec 22:46: a white/purple team's buddy showed black): models.portrait
  -- draws a key once per run, so a later match with new colours for the same team id got the old picture
  local _, trim = shared.cb.teamColour(team)
  local paintKey = shared.cb.teamHex(team) .. (trim and string.format("%02x%02x%02x", math.floor(trim.x * 255 + 0.5),
    math.floor(trim.y * 255 + 0.5), math.floor(trim.z * 255 + 0.5)) or "")
  local file, why = models.portrait(inst, "cb_ally_" .. key .. "_" .. paintKey:gsub("#", "") .. "_" .. math.floor(PIC_FROM * 100), { from = PIC_FROM, to = 1 })
  if file then
    p.file = file
    print("ally_hud: portrait of the " .. tostring(team) .. " " .. kind .. " buddies " .. file)
    if shared.cb.allySitterDone then shared.cb.allySitterDone(team, kind) end
  elseif why ~= "working" and p.told ~= why then p.told = why; print("ally_hud: no portrait of the " .. tostring(team) .. " " .. kind .. " buddies: " .. tostring(why)) end
  return file
end
shared.cb.buddyPortrait = portraitFor
local function portraitOf(a) return portraitFor(a.team, a.kind) end
local MARK_ON = khy.option("buddy_marks") ~= "0"
-- the shop's cards: every kind's picture for the players' teams made early, a few at a time (a buy menu opened later
-- finds them drawn)
local warmAt = 0
hook.Add("Think", "cb.allyhud.warm", function()
  if khy.time() < warmAt or not shared.cb.buddyKinds then return end
  warmAt = khy.time() + 0.5
  local people = shared.cb.people or {}
  for _, pid in ipairs({ "p1", "p2" }) do
    local pp = people[pid]
    if pp and pp.team then
      for kind in pairs(shared.cb.buddyKinds()) do portraitFor(pp.team, kind) end
    end
  end
end)
local DRONE_PIC
local function dronePicture()
  if DRONE_PIC == nil then
    local it = shared.cb.data and shared.cb.data.items and shared.cb.data.items.drone
    DRONE_PIC = (it and shared.cb.picOf and shared.cb.picOf(it)) or false
    if DRONE_PIC == false and khy.time() < 20 then DRONE_PIC = nil end
  end
  return DRONE_PIC or nil
end

-- a vehicle's picture: its model's icon (seen from the front, a little right and above), whole in its card's window
-- (Kees 14 Dec 16:02: "the vehicle doesn't look very good ... minimize them so that you can at least see them in the
-- portrait, at least like the front"): the 64 dp picture in the 44 dp window cut the pickup's nose and tail off, high
-- in the window; now the whole vehicle fits its width, in the middle of the window's height
local CAR_W = tune.number("allyHud.carPicWidth2", 52, 30, 200, "Vehicle card picture size (dp)", "How big your vehicle's picture is in its card's window (the window is 44 dp wide: up to about 60 the whole vehicle shows).")
local CAR_TOP = tune.number("allyHud.carPicTop", 14, -60, 60, "Vehicle card picture up/down (dp)", "Lower numbers raise the vehicle in its card's window.")
local CAR_LEFT = tune.number("allyHud.carPicLeft", 0, -40, 40, "Vehicle card picture left/right (dp)", "Moves the vehicle sideways in its card's window: more shows its front (left) or its tail.")
do
  local c = "pic" .. CAR_CARD
  ui.property(doc, c, "left", string.format("%ddp", math.floor((44 - CAR_W) / 2 + CAR_LEFT)))
  ui.property(doc, c, "top", string.format("%ddp", math.floor(CAR_TOP)))
  ui.property(doc, c, "width", string.format("%ddp", CAR_W))
  ui.property(doc, c, "height", string.format("%ddp", CAR_W))
end
local carPics = {}
local function carPicture(key)
  if carPics[key] == nil then
    local it = ITEMS[key]
    carPics[key] = (it and shared.cb.picOf and shared.cb.picOf(it)) or false
    if carPics[key] == false then carPics[key] = nil end -- (the picture cache may still be drawing it: ask again)
    -- said once: the vehicle card's picture, or that there is none yet (a pack missing on this PC shows the team colour)
    local said = "said:" .. key
    if carPics[key] and not carPics[said] then carPics[said] = true; print("ally_hud: vehicle card picture of the " .. key .. " " .. carPics[key]) end
    if not carPics[key] and not carPics[said .. "?"] and khy.time() > 20 then
      carPics[said .. "?"] = true
      print("ally_hud: no vehicle card picture of the " .. key .. " yet (model " .. tostring(it and it.model) .. ")")
    end
  end
  return carPics[key]
end

local function healthFill(i, f)
  set("fill" .. i, "height", string.format("%ddp", math.floor(80 * f + 0.5)))
  set("fill" .. i, "background-color", f > 0.5 and "#3ad15a" or f > 0.25 and "#e2c23a" or "#e2483a")
end

local shown = nil
local cardsTopSaid = nil
local bubShown, bubText = {}, {}
hook.Add("Think", "cb.ally_hud", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  local on = me and me.playing() and not cb.over and not cb.inSetup and not (cb.inShop and cb.inShop("p1"))
  if on ~= shown then shown = on; set("allies", "display", on and "block" or "none") end
  if not on then return end
  -- a phone held upright: the cards' bottom just over the crates (hud.lua loads after this script; Kees 15 Dec 07:16).
  -- The log says where, and how far the rows may climb before the item bar (cardsTop).
  local pm = cb.phoneMap and cb.phoneMap()
  local want = pm and pm.cardsBottom and string.format("%.1fdp", pm.cardsBottom) or "none"
  if want ~= cardsTopSaid then
    cardsTopSaid = want
    print("ally_hud: phone upright, the buddy cards' bottom " .. want .. " up, stacking up"
      .. (pm and string.format(" (the item bar's bottom %.0f dp from the top)", pm.cardsTop or -1) or " (hud.lua gave no phone map)"))
  end
  if want ~= "none" then set("phbase", "bottom", want) end
  local now, list = khy.time(), mine(me.team)
  -- the card numbers in order of arrival (Kees 15 Dec 21:35: "the drone appears with the number 13 ... in order of
  -- arrival ... if number one gets destroyed, the number two will become number one"): buddies and the drone by when
  -- each first showed; gone ones drop out and the rest close up. KHY_OPTION_ARRIVAL_NUMBERS=0: the card's slot (before)
  local dNow = cb.drones and cb.drones[me.team]
  local here = {}
  for _, a in ipairs(list) do here[#here + 1] = a.id end
  if dNow and dNow.state ~= "fall" then here[#here + 1] = "drone" end
  if cb.myVehicle and cb.myVehicle("p1") then here[#here + 1] = "vehicle" end
  local still = {}
  for _, id in ipairs(here) do still[id] = true; if not arrived[id] then arrivedN = arrivedN + 1; arrived[id] = arrivedN end end
  for id in pairs(arrived) do if not still[id] then arrived[id] = nil end end
  table.sort(here, function(x, y) return arrived[x] < arrived[y] end)
  local numberOf = {}
  for k, id in ipairs(here) do numberOf[id] = k end
  local function number(i, id)
    local n = (ARRIVAL and numberOf[id]) or i
    if numShown[i] ~= n then numShown[i] = n; text("num" .. i, tostring(n)) end
  end
  local pic = picture()
  local newest, newestAt, newestWords = nil, -1e9, nil -- one speech bubble at a time: the latest speaker's
  for i = 1, MAX do
    local a, id = list[i], "card" .. i
    set(id, "display", a and "block" or "none")
    if a then
      slot(i, i - 1)
      number(i, a.id)
      local since = now - (a.hitAt or -99)
      local hit = since < SHAKE_S
      class(id, "hit", hit and math.floor(since * 16) % 2 == 0)
      set(id, "margin-left", hit and string.format("%ddp", math.floor(math.sin(since * 60) * 5 * (1 - since / SHAKE_S))) or "0dp")
      set("face" .. i, "background-color", faceHex(a.team))
      -- alive: the portrait breathes a little, each card out of step with the next
      -- (the whole card, Kees 10 Dec 16:49: "the portrait is pulsing but the items are not ... make it consistent")
      set(id, "transform", string.format("scale(%.3f)", 1 + 0.025 * math.sin(now * 2.2 + i * 1.3)))
      -- its own posed portrait only (Kees 10 Dec: the card still showed the T-pose from the back: that was the static
      -- picture of the model file, shown while the portrait wasn't there); until it is drawn, the team colour alone
      local face = portraitOf(a)
      -- its kind's mark (headband, goggles, cap, cape) as a picture on the portrait's corner (Kees 15 Dec 22:21: "I do not
      -- see the distinct visual feature of the buddies in their portrait"; the portrait itself is the body alone)
      local markModel = MARK_ON and shared.cb.buddyMark and shared.cb.buddyMark(a.kind)
      local mark = markModel and shared.cb.picOf and shared.cb.picOf({ model = markModel }) or nil
      text("pic" .. i, face and string.format('<img src="%s"/>', face) or "")
      text("mk" .. i, mark and string.format('<img src="%s"/>', (mark:gsub('"', "&quot;"))) or "")
      healthFill(i, math.max(0, math.min(1, (a.hp or 0) / math.max(1, a.maxHp or 1))))
      text("kb" .. i, doing(a))
      text("eq" .. i, squares(a))
      -- its kind under the card, where its order's words were (G559: the circle says what it does, no words)
      text("ord" .. i, '<span class="ti">' .. (BADGE[a.badge or "regular"] or BADGE.regular) .. "</span>")
      local em = emotes[a.id]
      local words, at = a.said, a.saidAt or -99
      if em and em.at >= at then words, at = em.text, em.at end
      if words and now - at < BUBBLE_S and at > newestAt then newest, newestAt, newestWords = i, at, words end
    end
  end
  -- (PC check 10 Dec: each card's bubble is wider than the card, so two talking at once overlapped)
  for i = 1, MAX do
    local bub = i == newest
    if bubShown[i] ~= bub then bubShown[i] = bub; set("bub" .. i, "display", bub and "block" or "none") end
    if bub and bubText[i] ~= newestWords then bubText[i] = newestWords; text("bub" .. i, rmlText(newestWords)) end
  end
  -- the marks over their heads
  for i = 1, MAX do
    local a, x, y = list[i], nil, nil
    -- (on screen only, and none while the big map is open: PC check 0019, marks half off the edge sat over the minimap)
    local bigMap = cb.mapOpen and cb.mapOpen("p1")
    if a and MARK.ON ~= 0 and a.pos and camera and camera.toScreen and not bigMap then x, y = camera.toScreen(a.pos + Vec(0, MARK.ABOVE_M, 0)) end
    local seen = x ~= nil and x > 0.02 and x < 0.98 and y > 0.04 and y < 0.96
    mset("mk" .. i, "display", seen and "block" or "none")
    if seen then
      mset("mk" .. i, "left", string.format("%.2f%%", x * 100))
      mset("mk" .. i, "top", string.format("%.2f%%", y * 100))
      mset("mk" .. i, "background-color", cb.teamHex and cb.teamHex(a.team) or "#888888")
      local b = BADGE[a.badge or "regular"] or BADGE.regular
      if mlast["mb" .. i] ~= b then mlast["mb" .. i] = b; ui.rml(mdoc, "mb" .. i, b) end
    end
  end
  -- the drone's card, right after the buddies' (its bar: the hits it can still take)
  local d = cb.drones and cb.drones[me.team]
  local di = DRONE_CARD
  local flying = d ~= nil and d.state ~= "fall"
  set("card" .. di, "display", flying and "block" or "none")
  if flying then
    slot(di, math.min(#list, MAX))
    number(di, "drone")
    set("card" .. di, "transform", string.format("scale(%.3f)", 1 + 0.025 * math.sin(now * 2.2 + di * 1.3)))
    set("face" .. di, "background-color", faceHex(d.team))
    local dp = dronePicture()
    text("pic" .. di, dp and string.format('<img src="%s" style="width: %ddp; height: %ddp;"/>', dp, DRONE_W, DRONE_W) or "")
    local most = cb.droneHits and cb.droneHits() or 3
    healthFill(di, math.max(0, math.min(1, 1 - (d.hits or 0) / most)))
    local dw = d.order and d.order ~= "crates" and cb.droneWord and cb.droneWord[d.order]
    text("ord" .. di, rmlText(d.crate and "carrying" or dw or (d.state == "seek" and "searching") or "drone"))
    text("eq" .. di, "")
    set("bub" .. di, "display", "none")
    text("kb" .. di, "&#xED79;") -- (the drone)
  end
  -- your vehicle's card, while you sit in it: its picture on your team colour, its health, the crates in its bed
  local v = cb.myVehicle and cb.myVehicle("p1")
  local vi = CAR_CARD
  local it = v and ITEMS[v.key]
  set("card" .. vi, "display", it and "block" or "none")
  if it then
    local slots = math.min(#list, MAX) + (flying and 1 or 0)
    slot(vi, slots)
    number(vi, "vehicle")
    set("card" .. vi, "transform", string.format("scale(%.3f)", 1 + 0.025 * math.sin(now * 2.2 + vi * 1.3)))
    local since = now - (v.hurtAt or -99)
    local hit = since < SHAKE_S
    class("card" .. vi, "hit", hit and math.floor(since * 16) % 2 == 0)
    set("face" .. vi, "background-color", faceHex(v.team))
    local vp = carPicture(v.key)
    text("pic" .. vi, vp and string.format('<img src="%s" style="width: %ddp; height: %ddp;"/>', vp, CAR_W, CAR_W) or "")
    healthFill(vi, math.max(0, math.min(1, (v.hp or 0) / math.max(1, it.health or 1))))
    text("kb" .. vi, "&#xEBBB;") -- (a car)
    local bc = it.bed_crates
    text("eq" .. vi, bc and string.format('<span class="sq">&#xEAFF;<span class="n">%d</span></span><span class="cap">/%d</span>', #(v.bed or {}), bc.capacity or 4) or "")
    text("ord" .. vi, rmlText(it.label or v.key))
    set("bub" .. vi, "display", "none")
  end
end)

-- Phone 45d549a92 (G864 pause picture): this stayed up under the pause menu while the HUD hid (Think stops under
-- the menu, so only the Menu hook can hide it): hidden while the game's menu is open, as hud.lua and rings.lua do.
hook.Add("Menu", "cb.ally_hud", function(open)
  ui.show(doc, not open)
  ui.show(mdoc, not open)
end)
