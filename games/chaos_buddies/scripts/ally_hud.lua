-- ally_hud.lua: a small card per buddy on your team beside the crate counter (Kees 9 Dec 18:06), player 1.
-- Each card: the buddy's picture on its team colour with its number (the D-pad slot: left 1, up 2, right 3),
-- a vertical green health bar, the order it is on. A hit flashes the card red and shakes it; what the buddy
-- says pops up as a bubble over its card. After the first D-pad press the order prompt shows over the cards
-- (ally.lua: shared.cb.orderPick).
-- Emotes / taunts later: shared.cb.allyEmote(allyId, text) or hook.Call("CbAllyEmote", allyId, text) puts a
-- bubble on that card (the emote wheel will call it).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match

local LEFT = tune.number("allyHud.left2", 28, 0, 1200, "Buddy cards: distance from left edge (dp)", "Where the buddy cards start: in line with the crate counter (Kees 9 Dec: above the crate icon, left to right).")
local BOTTOM = tune.number("allyHud.bottom2", 150, 0, 900, "Buddy cards: distance from bottom (dp)", "Height of the buddy cards' bottom edge: just over health and crates.")
-- The portrait: a cowboy shot (head to the thighs) cut from the buddy's picture (Kees 9 Dec: "the torso, like a cowboy
-- shot ... viewed vertically, stacked up horizontally"). The picture is the whole body; these zoom and move it.
local PIC_W = tune.number("allyHud.picWidth", 150, 60, 400, "Buddy portrait zoom (dp)", "How wide the buddy's whole-body picture is drawn behind the card's window: bigger shows less of the legs.")
local PIC_TOP = tune.number("allyHud.picTop", -6, -200, 50, "Buddy portrait up/down (dp)", "Moves the picture in the card's window: lower numbers show more of the body, less above the head.")
local TOUCH_BOTTOM = tune.number("allyHud.touchBottom", 36, 0, 90, "Buddy cards on a phone: bottom edge (% of screen)", "Phone portrait: how far up the buddy cards sit (above health and crates).")
local SHAKE_S = tune.number("allyHud.shakeS", 0.45, 0, 2, "Buddy card hit shake (s)", "How long a buddy's card shakes and flashes red after a hit.")
local BUBBLE_S = tune.number("allyHud.bubbleS", 3.0, 0, 10, "Buddy bubble time (s)", "How long what a buddy says stays over its card.")
local MAX = 3
local DPAD_S = tune.number("allyHud.dpadSize", 84, 40, 200, "Buddy orders D-pad size (dp)", "The D-pad drawn over the picked buddy's card, its four orders round it (Kees 9 Dec 21:55).")

local cards = {}
-- the drone's card (Kees 9 Dec 21:53: "have the drone appear like as an ally ... the drone in a cowboy view"): after the
-- buddies, while your team's drone flies
local CARDS = MAX + 1
for i = 1, CARDS do
  cards[#cards + 1] = string.format([[<div class="card" id="card%d"><div class="bub" id="bub%d"></div><div class="face" id="face%d"><div class="pic" id="pic%d"></div><div class="num">%d</div></div><div class="kb" id="kb%d"></div><div class="bar"><div class="fill" id="fill%d"></div></div><div class="eq" id="eq%d"></div><div class="dh" id="dh%d"></div><div class="ord" id="ord%d"></div></div>]], i, i, i, i, i, i, i, i, i, i)
end
local doc = ui.open(string.format([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Noto Sans; pointer-events: none; }
  #allies { position: absolute; left: %ddp; bottom: %ddp; width: 290dp; height: 150dp; }
  /* the game's look, no box (Kees 9 Dec 21:59: "the ally portrait looks good, but ... more akin to what our UI is, more
     dynamic"): the portrait in a slanted white frame on the team colour, the number big and outlined on its corner, the
     health a slanted bar beside it, the order in outlined letters under it; hit, the frame flashes red and shakes */
  .card { display: none; position: absolute; bottom: 0; width: 64dp; height: 126dp; }
  #card1 { left: 0; } #card2 { left: 72dp; } #card3 { left: 144dp; } #card4 { left: 216dp; }
  .face { position: absolute; left: 4dp; top: 4dp; width: 44dp; height: 80dp; border-radius: 6dp; background-color: #888888; overflow: hidden;
          border: 3dp #ffffff; transform: skewX(-6deg); }
  .card.hit .face { border-color: #ff3a30; }
  .pic { position: absolute; left: %ddp; top: %ddp; width: %ddp; height: %ddp; }
  .pic img { width: %ddp; height: %ddp; }
  .num { position: absolute; left: -2dp; top: 52dp; width: 22dp; height: 28dp; color: #ffffff; font-size: 24dp; font-weight: bold;
         text-align: center; font-effect: outline(3dp #1c1424); }
  /* the buddy's kind (Kees 10 Dec: full team colours, each kind told apart by a badge): a line icon on the frame's corner */
  .kb { position: absolute; left: 30dp; top: -4dp; width: 22dp; height: 22dp; line-height: 22dp; border-radius: 11dp;
        background-color: #1c1424; border: 2dp #ffffff; color: #ffffff; font-family: tabler-icons; font-size: 14dp; text-align: center; }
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
  .sq .n { position: absolute; right: -3dp; bottom: -4dp; font-family: Noto Sans; font-size: 8dp; font-weight: bold; font-effect: outline(1dp #1c1424); }
  /* its D-pad way over the portrait (Kees 10 Dec 14:39: "a D-pad indicator above the portrait") */
  .dh { position: absolute; left: 0dp; top: -18dp; height: 18dp; font-size: 11dp; color: #ffffff; }
  /* what a buddy says: a speech bubble with its tail on the portrait */
  .bub { display: none; position: absolute; left: -6dp; bottom: 148dp; width: 120dp; padding: 3dp 6dp; border-radius: 10dp;
         background-color: #f4f4f0; color: #1c1424; font-size: 12dp; font-weight: bold; border: 2dp #1c1424; }
  /* the orders: a big D-pad over the picked buddy's card, an order on each side (Kees 9 Dec 21:55: "the d-pad above the
     portrait of the ally ... with the four words around it"), no text box */
  #dpad { display: none; position: absolute; bottom: 146dp; width: 240dp; height: %ddp; }
  .arm { position: absolute; background-color: #1c1f2a; border-width: 3dp; border-color: #f4f4f0; border-radius: 6dp; }
  #armv { left: %ddp; top: %ddp; width: %ddp; height: %ddp; }
  #armh { left: %ddp; top: %ddp; width: %ddp; height: %ddp; }
  #hub { position: absolute; left: %ddp; top: %ddp; width: %ddp; height: %ddp; background-color: #1c1f2a; }
  .cmd { position: absolute; font-family: Black Ops One; font-size: 17dp; color: #ffffff; font-effect: outline(3dp #1c1424);
         white-space: nowrap; }
  .cmd.on { color: #ffcc44; }
  #cup { left: 0; width: 240dp; text-align: center; top: 0dp; }
  #cdown { left: 0; width: 240dp; text-align: center; }
  #cleft { right: %ddp; text-align: right; }
  #cright { left: %ddp; }
  /* the order wheel (Kees 10 Dec 14:39: "hold the d-pad ... like a wheel with 8 options"): eight orders round the held
     buddy's card, the one the stick points at big and yellow, its current order underlined, "soon" ones grey */
  #wheel { display: none; position: absolute; bottom: 146dp; width: 300dp; height: 190dp; }
  #whub { position: absolute; left: 128dp; top: 73dp; width: 44dp; height: 44dp; border-radius: 22dp; background-color: #1c1f2ae0;
          border: 3dp #f4f4f0; }
  #wdot { position: absolute; left: 16dp; top: 16dp; width: 12dp; height: 12dp; border-radius: 6dp; background-color: #ffcc44; }
  .wc { position: absolute; width: 120dp; margin-left: -60dp; margin-top: -10dp; text-align: center; font-family: Black Ops One;
        font-size: 15dp; color: #ffffff; font-effect: outline(3dp #1c1424); white-space: nowrap; }
  .wc.cur { text-decoration: underline; }
  .wc.sel { color: #ffcc44; font-size: 19dp; }
  .wc.soon { color: #9a9aa4; }
  #wc1 { left: 150dp; top: 14dp; } #wc2 { left: 236dp; top: 42dp; } #wc3 { left: 244dp; top: 95dp; } #wc4 { left: 236dp; top: 148dp; }
  #wc5 { left: 150dp; top: 176dp; } #wc6 { left: 64dp; top: 148dp; } #wc7 { left: 56dp; top: 95dp; } #wc8 { left: 64dp; top: 42dp; }
  @media (orientation: portrait) {
    body.touch #allies { left: 8dp; bottom: %d%%; }
  }
</style></head>
<body id="allybody"><div id="allies" data-hud="allies" data-hud-label="Buddy cards">%s<div id="dpad"><div class="arm" id="armh"></div><div class="arm" id="armv"></div><div id="hub"></div><div class="cmd" id="cup"></div><div class="cmd" id="cleft"></div><div class="cmd" id="cright"></div><div class="cmd" id="cdown"></div></div><div id="wheel"><div id="whub"><div id="wdot"></div></div><div class="wc" id="wc1"></div><div class="wc" id="wc2"></div><div class="wc" id="wc3"></div><div class="wc" id="wc4"></div><div class="wc" id="wc5"></div><div class="wc" id="wc6"></div><div class="wc" id="wc7"></div><div class="wc" id="wc8"></div></div></div></body></rml>]],
  LEFT, BOTTOM, math.floor((44 - PIC_W) / 2), PIC_TOP, PIC_W, PIC_W, PIC_W, PIC_W,
  -- the D-pad: a cross DPAD_S across, its middle 120dp in from the box's left and below the up word (22dp)
  DPAD_S + 48,
  120 - math.floor(DPAD_S / 6), 22, 2 * math.floor(DPAD_S / 6), DPAD_S,
  120 - math.floor(DPAD_S / 2), 22 + math.floor(DPAD_S / 2) - math.floor(DPAD_S / 6), DPAD_S, 2 * math.floor(DPAD_S / 6),
  120 - math.floor(DPAD_S / 6) + 3, 22 + math.floor(DPAD_S / 2) - math.floor(DPAD_S / 6) + 3, 2 * math.floor(DPAD_S / 6) - 6, 2 * math.floor(DPAD_S / 6) - 6,
  240 - (120 - math.floor(DPAD_S / 2)) + 6, 120 + math.floor(DPAD_S / 2) + 6,
  TOUCH_BOTTOM, table.concat(cards)))
ui.property(doc, "cdown", "top", string.format("%ddp", 22 + DPAD_S + 2))
-- the drone's picture: the whole drone in the middle of its window, a little high (Kees 10 Dec: "not centered ... move the
-- drone a little bit up so you can see the front"); the buddies' pictures are zoomed on the body, the drone's is not
local DRONE_W = tune.number("allyHud.dronePicWidth", 70, 30, 200, "Drone portrait size (dp)", "How big the drone's picture is in its card's window.")
local DRONE_TOP = tune.number("allyHud.dronePicTop", 4, -60, 60, "Drone portrait up/down (dp)", "Lower numbers raise the drone in its card's window.")
do
  local d = "pic" .. (MAX + 1)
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
setStyle(input.style and input.style() or "keyboard")
hook.Add("InputStyle", "cb.ally_hud.style", setStyle)

-- a buddy kind's badge (items.json buddy.badge) as a tabler glyph: regular user, ninja karate, soldier military rank,
-- cyborg robot, super bolt
local BADGE = { regular = "&#xEB4D;", ninja = "&#xED32;", soldier = "&#xEFCF;", cyborg = "&#xF00B;", super = "&#xEA38;" }
if ui and ui.font then pcall(ui.font, "assets/fonts/tabler-icons.ttf") end
-- the equipment squares' line icons: its own weapon, a gun, a melee weapon, a tool
local OWN = { fists = "&#xF091;", katana = "&#xF030;", laser = "&#xEB35;", super = "&#xEA38;" }
local GUN, MELEE, TOOL = "&#xEB35;", "&#xEF91;", "&#xEB40;"
local ITEMS = shared.cb.file and shared.cb.file("items") or {}
local function squares(a)
  local g = a.gear or {}
  local out = {}
  if a.inherent and OWN[a.inherent] then out[#out + 1] = '<span class="sq own">' .. OWN[a.inherent] .. '</span>' end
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
-- the D-pad way over each card (buddies 1-3: left, up, right; the drone: down), as the device in hand shows it
local CMD = { "cb_cmd_left", "cb_cmd_up", "cb_cmd_right", "cb_cmd_down" }
local hintStyle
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
  local file, why = models.portrait(inst, "cb_ally_" .. key)
  if file then
    p.file = file
    print("ally_hud: portrait of the " .. tostring(team) .. " " .. kind .. " buddies " .. file)
    if shared.cb.allySitterDone then shared.cb.allySitterDone(team, kind) end
  elseif why ~= "working" and p.told ~= why then p.told = why; print("ally_hud: no portrait of the " .. tostring(team) .. " " .. kind .. " buddies: " .. tostring(why)) end
  return file
end
shared.cb.buddyPortrait = portraitFor
local function portraitOf(a) return portraitFor(a.team, a.kind) end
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

local function healthFill(i, f)
  set("fill" .. i, "height", string.format("%ddp", math.floor(80 * f + 0.5)))
  set("fill" .. i, "background-color", f > 0.5 and "#3ad15a" or f > 0.25 and "#e2c23a" or "#e2483a")
end

local shown = nil
local bubShown, bubText = {}, {}
hook.Add("Think", "cb.ally_hud", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  local on = me and me.playing() and not cb.over and not cb.inSetup and not (cb.inShop and cb.inShop("p1"))
  if on ~= shown then shown = on; set("allies", "display", on and "block" or "none") end
  if not on then return end
  local now, list = khy.time(), mine(me.team)
  -- the D-pad hints follow the device (none on a touch screen: no D-pad there)
  local style = input.style and input.style() or "keyboard"
  if style ~= hintStyle then
    hintStyle = style
    for k = 1, CARDS do
      local okP, glyph = false, ""
      if style ~= "touch" and input.promptText then okP, glyph = pcall(input.promptText, "{" .. CMD[math.min(k, 4)] .. "}") end
      text("dh" .. k, okP and glyph or "")
    end
  end
  local pic = picture()
  local newest, newestAt, newestWords = nil, -1e9, nil -- one speech bubble at a time: the latest speaker's
  for i = 1, MAX do
    local a, id = list[i], "card" .. i
    set(id, "display", a and "block" or "none")
    if a then
      local since = now - (a.hitAt or -99)
      local hit = since < SHAKE_S
      class(id, "hit", hit and math.floor(since * 16) % 2 == 0)
      set(id, "margin-left", hit and string.format("%ddp", math.floor(math.sin(since * 60) * 5 * (1 - since / SHAKE_S))) or "0dp")
      set("face" .. i, "background-color", faceHex(a.team))
      -- alive: the portrait breathes a little, each card out of step with the next
      set("face" .. i, "transform", string.format("skewX(-6deg) scale(%.3f)", 1 + 0.025 * math.sin(now * 2.2 + i * 1.3)))
      -- its own posed portrait only (Kees 10 Dec: the card still showed the T-pose from the back: that was the static
      -- picture of the model file, shown while the portrait wasn't there); until it is drawn, the team colour alone
      local face = portraitOf(a)
      text("pic" .. i, face and string.format('<img src="%s"/>', face) or "")
      healthFill(i, math.max(0, math.min(1, (a.hp or 0) / math.max(1, a.maxHp or 1))))
      text("kb" .. i, BADGE[a.badge or "regular"] or BADGE.regular)
      text("eq" .. i, squares(a))
      local word = a.item and "bringing it" or (cb.orderWord and a.order and cb.orderWord[a.order]) or a.state or ""
      text("ord" .. i, rmlText(word))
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
    if a and MARK.ON ~= 0 and a.pos and camera and camera.toScreen then x, y = camera.toScreen(a.pos + Vec(0, MARK.ABOVE_M, 0)) end
    local seen = x ~= nil and x > -0.05 and x < 1.05 and y > -0.05 and y < 1.05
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
  local di = CARDS
  local flying = d ~= nil and d.state ~= "fall"
  set("card" .. di, "display", flying and "block" or "none")
  if flying then
    set("card" .. di, "left", string.format("%ddp", 72 * math.min(#list, MAX)))
    set("face" .. di, "background-color", faceHex(d.team))
    local dp = dronePicture()
    text("pic" .. di, dp and string.format('<img src="%s" style="width: %ddp; height: %ddp;"/>', dp, DRONE_W, DRONE_W) or "")
    local most = cb.droneHits and cb.droneHits() or 3
    healthFill(di, math.max(0, math.min(1, 1 - (d.hits or 0) / most)))
    local dw = d.order and d.order ~= "crates" and cb.droneWord and cb.droneWord[d.order]
    text("ord" .. di, rmlText(d.crate and "carrying" or dw or (d.state == "seek" and "searching") or "drone"))
    text("eq" .. di, "")
    set("bub" .. di, "display", "none")
    text("kb" .. di, "&#xF091;")
  end
  -- the orders' D-pad over the picked buddy's card
  local pick = cb.orderPick and cb.orderPick("p1")
  local slot
  if pick then
    for i = 1, MAX do if list[i] and pick.ally and list[i].id == pick.ally.id then slot = i end end
    if pick.drone then slot = math.min(#list, MAX) + 1 end -- (the drone's card comes right after the buddies')
    slot = slot or math.max(1, math.min(MAX, pick.n or 1))
  end
  set("dpad", "display", slot and "block" or "none")
  if slot then
    -- its middle over the card's middle (a card is 64dp wide, one every 72dp); not off the screen's left edge
    set("dpad", "left", string.format("%ddp", math.max(4 - LEFT, (slot - 1) * 72 + 32 - 120)))
    local o = pick.order
    local function word(id, key, what, order)
      text(id, rmlText(what))
      class(id, "on", o == order)
    end
    if pick.drone then
      word("cup", "cb_cmd_up", "GET CRATES", "crates")
      word("cleft", "cb_cmd_left", "THAT CRATE", "this")
      word("cright", "cb_cmd_right", "STAY HOME", "home")
      word("cdown", "cb_cmd_down", "COME TO ME", "follow")
    else
      word("cup", "cb_cmd_up", "GET CRATES", "fetch")
      word("cleft", "cb_cmd_left", "ATTACK", "attack")
      word("cright", "cb_cmd_right", "DEFEND", "defend")
      word("cdown", "cb_cmd_down", "FOLLOW", "follow")
    end
  end
  -- the order wheel over the held buddy's (or drone's) card
  local wh = cb.orderWheel and cb.orderWheel("p1")
  set("wheel", "display", wh and "block" or "none")
  if wh then
    local ws = wh.n or 1
    for i = 1, MAX do if list[i] and wh.ally and list[i].id == wh.ally.id then ws = i end end
    if wh.drone then ws = math.min(#list, MAX) + 1 end
    set("wheel", "left", string.format("%ddp", math.max(4 - LEFT, (ws - 1) * 72 + 32 - 150)))
    for k = 1, 8 do
      local w = wh.ways[k]
      text("wc" .. k, w and rmlText(w.word) or "")
      class("wc" .. k, "sel", w and wh.sel == k or false)
      class("wc" .. k, "cur", w and w.on or false)
      class("wc" .. k, "soon", w and w.soon or false)
    end
    -- the stick's dot: toward the picked way
    local r = math.rad(((wh.sel or 1) - 1) * 45)
    local off = wh.sel and 14 or 0
    set("wdot", "left", string.format("%ddp", 16 + math.floor(math.sin(r) * off + 0.5)))
    set("wdot", "top", string.format("%ddp", 16 - math.floor(math.cos(r) * off + 0.5)))
  end
end)
