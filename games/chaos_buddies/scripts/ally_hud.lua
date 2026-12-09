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

local cards = {}
for i = 1, MAX do
  cards[#cards + 1] = string.format([[<div class="card" id="card%d"><div class="bub" id="bub%d"></div><div class="face" id="face%d"><div class="pic" id="pic%d"></div><div class="num">%d</div></div><div class="bar"><div class="fill" id="fill%d"></div></div><div class="ord" id="ord%d"></div></div>]], i, i, i, i, i, i, i)
end
local doc = ui.open(string.format([[
<rml><head><style>
  body { width: 100%%; height: 100%%; font-family: Noto Sans; pointer-events: none; }
  #allies { position: absolute; left: %ddp; bottom: %ddp; width: 260dp; height: 150dp; }
  .card { display: none; position: absolute; bottom: 0; width: 64dp; height: 108dp; border-radius: 8dp; background-color: #0e1220b0; }
  #card1 { left: 0; } #card2 { left: 72dp; } #card3 { left: 144dp; }
  .card.hit { background-color: #c8282ad0; }
  .face { position: absolute; left: 4dp; top: 4dp; width: 44dp; height: 80dp; border-radius: 6dp; background-color: #888888; overflow: hidden; }
  .pic { position: absolute; left: %ddp; top: %ddp; width: %ddp; height: %ddp; }
  .pic img { width: %ddp; height: %ddp; }
  .num { position: absolute; left: 1dp; top: 63dp; width: 16dp; height: 16dp; border-radius: 8dp; background-color: #1c1424;
         color: #ffcc44; font-size: 12dp; font-weight: bold; text-align: center; }
  .bar { position: absolute; right: 5dp; top: 4dp; width: 9dp; height: 80dp; border-radius: 3dp; background-color: #00000099; }
  .fill { position: absolute; left: 0; bottom: 0; width: 9dp; height: 80dp; border-radius: 3dp; background-color: #3ad15a; }
  .ord { position: absolute; left: 2dp; bottom: 4dp; width: 60dp; font-size: 11dp; color: #d8dce8; text-align: center; }
  .bub { display: none; position: absolute; left: -6dp; bottom: 114dp; width: 120dp; padding: 3dp 6dp; border-radius: 8dp;
         background-color: #f4f4f0; color: #1c1424; font-size: 12dp; }
  #prompt { display: none; position: absolute; left: 0; bottom: 118dp; width: 300dp; padding: 5dp 8dp; border-radius: 8dp;
            background-color: #0e1220d8; color: #f2f4f8; font-size: 14dp; }
  #ptitle { color: #ffcc44; font-weight: bold; }
  @media (orientation: portrait) {
    body.touch #allies { left: 8dp; bottom: %d%%; }
  }
</style></head>
<body id="allybody"><div id="allies" data-hud="allies" data-hud-label="Buddy cards">%s<div id="prompt"><span id="ptitle"></span><br/><span id="pkeys"></span></div></div></body></rml>]],
  LEFT, BOTTOM, math.floor((44 - PIC_W) / 2), PIC_TOP, PIC_W, PIC_W, PIC_W, PIC_W, TOUCH_BOTTOM, table.concat(cards)))

local function setStyle(s) ui.class(doc, "allybody", "touch", (s or "keyboard") == "touch") end
setStyle(input.style and input.style() or "keyboard")
hook.Add("InputStyle", "cb.ally_hud.style", setStyle)
local function prompts(text) return input.promptText and input.promptText(text) or text end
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

local shown = nil
hook.Add("Think", "cb.ally_hud", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  local on = me and me.playing() and not cb.over and not cb.inSetup and not (cb.inShop and cb.inShop("p1"))
  if on ~= shown then shown = on; set("allies", "display", on and "block" or "none") end
  if not on then return end
  local now, list = khy.time(), mine(me.team)
  local pic = picture()
  for i = 1, MAX do
    local a, id = list[i], "card" .. i
    set(id, "display", a and "block" or "none")
    if a then
      local since = now - (a.hitAt or -99)
      local hit = since < SHAKE_S
      class(id, "hit", hit and math.floor(since * 16) % 2 == 0)
      set(id, "margin-left", hit and string.format("%ddp", math.floor(math.sin(since * 60) * 5 * (1 - since / SHAKE_S))) or "0dp")
      set("face" .. i, "background-color", cb.teamHex and cb.teamHex(a.team) or "#888888")
      text("pic" .. i, pic and string.format('<img src="%s"/>', pic) or "")
      local f = math.max(0, math.min(1, (a.hp or 0) / math.max(1, a.maxHp or 1)))
      set("fill" .. i, "height", string.format("%ddp", math.floor(80 * f + 0.5)))
      set("fill" .. i, "background-color", f > 0.5 and "#3ad15a" or f > 0.25 and "#e2c23a" or "#e2483a")
      text("ord" .. i, rmlText(cb.orderWord and a.order and cb.orderWord[a.order] or a.state or ""))
      local em = emotes[a.id]
      local words, at = a.said, a.saidAt or -99
      if em and em.at >= at then words, at = em.text, em.at end
      local bub = words and now - at < BUBBLE_S
      set("bub" .. i, "display", bub and "block" or "none")
      if bub then text("bub" .. i, rmlText(words)) end
    end
  end
  local pick = cb.orderPick and cb.orderPick("p1")
  set("prompt", "display", pick and "block" or "none")
  if pick then
    text("ptitle", rmlText(string.format("Buddy %d: %s", pick.n, pick.title or "")))
    text("pkeys", prompts("{cb_cmd_left} get crates   {cb_cmd_up} attack   {cb_cmd_right} defend   {cb_cmd_down} follow"))
  end
end)
