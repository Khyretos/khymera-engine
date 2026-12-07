-- shop.lua: the base's computer, where you buy tools (docs/SPEC.md M7).
--
-- Walk up to the computer in the base and press E (interact): the shop opens with the mouse free.
-- Kees 2026-12-06: "a list with thumbnails; click one for a description/usage page; confirm buys it, and the tool goes
-- to the tool wall". The list: a card per tool, its picture (models.icon), name and price (Owned, or how much more you
-- need); the tools still to come greyed, "coming later". Click a card: its page, the picture large, what it does, the
-- price and Buy. Buy asks once more (Confirm / Back); Confirm buys it and it hangs on the base's wall (site_base.lua).
-- E or Close shuts it, and so does walking away.
--
-- What you can edit, and where:
--   the computer's place      the level's `shop_computer` entity (levels/site.level.json, the editor's
--                             Level panel): its props `range` (metres you stand within to use it)
--                             and `desk` "x y z" (the desk's size)
--   the tools, prices, lines  scripts/00_balance.lua: B.tools (price, about), B.shopLater
-- Buying runs hook "ToolBought" (tool id); the tool bar puts it in the next free slot by itself.

local B, S = shared.balance, shared.state
local SITE = shared.site or {}

-- The computer: from the level, or beside the office if the level has none.
local spot, range, desk = nil, B.shopRange or 1.8, Vec(0.9, 0.9, 0.6)
for _, e in ipairs((shared.level and shared.level.entities) or {}) do
  if e.class == "shop_computer" then
    spot = e.pos
    range = tonumber(e.props and e.props.range) or range
    desk = (shared.vecOf and shared.vecOf(e.props and e.props.desk, desk)) or desk
  end
end
spot = spot or ((SITE.base or Vec(-10, 0, -2)) + Vec(1.9, 0, 0))

-- A desk with a lit screen on it, so you can see where the computer is.
-- The Office pack's computer on it when that pack is here (else the lit box is the screen).
local M = audio and audio.materials() or {}
local A = shared.assets
local pcModel = A and A.path and A.path("SM_Prop_Computer_Setup_01")
pcModel = pcModel and models.load(pcModel) or nil
local parts = {}
local function build(at)
  parts = {
    physics.box { pos = at + Vec(0, desk.y / 2, 0), size = desk, color = Vec(0.45, 0.42, 0.38), material = M.Wood or 0, static = true },
  }
  if pcModel then
    local lo = models.bounds(pcModel)
    parts.model = models.spawn(pcModel, { pos = at + Vec(0, desk.y - (lo and lo.y or 0), -desk.z * 0.1), yaw = 0, group = "site" })
  else
    parts[2] = physics.box { pos = at + Vec(0, desk.y + 0.2, -desk.z * 0.2), size = Vec(0.55, 0.36, 0.05), color = Vec(0.35, 0.75, 1.0), static = true }
  end
end
local function unbuild()
  for _, b in ipairs(parts) do physics.remove(b) end
  if parts.model then models.remove(parts.model) end
  parts = {}
end
build(spot)

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  div { display: block; }
  #panel { position: absolute; left: 20%; top: 10%; width: 60%; padding: 14dp 18dp; border-radius: 10dp;
           background-color: #141a26f0; border-width: 2dp; border-color: #ffd84a80; }
  h1 { display: block; font-size: 22dp; font-weight: bold; color: #ffd84a; margin-bottom: 4dp; }
  .money { font-size: 15dp; margin-bottom: 10dp; }
  #cards { display: block; }
  .card { display: inline-block; position: relative; width: 23%; height: 128dp; margin: 0 1% 8dp 0; border-radius: 8dp;
          background-color: #ffffff12; cursor: pointer; vertical-align: top; }
  .card:hover { background-color: #ffffff2a; }
  .card img { position: absolute; left: 50%; top: 6dp; width: 72dp; height: 72dp; margin-left: -36dp; }
  .card .pic { position: absolute; left: 50%; top: 6dp; width: 72dp; height: 72dp; margin-left: -36dp; border-radius: 6dp; background-color: #ffffff10; }
  .card .name { position: absolute; left: 6dp; right: 6dp; top: 82dp; text-align: center; font-size: 14dp; font-weight: bold; }
  .card .price { position: absolute; left: 6dp; right: 6dp; top: 102dp; text-align: center; font-size: 13dp; }
  .card.dim { cursor: default; }
  .card.dim .name, .card.dim .price { color: #8a8a8a; }
  .owned { color: #9fe0a8; }
  .short { color: #ff9b8a; }
  .later { color: #9a9a9a; }
  #page { display: none; position: relative; min-height: 230dp; }
  #page img { position: absolute; left: 0; top: 0; width: 160dp; height: 160dp; }
  #page .pic { position: absolute; left: 0; top: 0; width: 160dp; height: 160dp; border-radius: 8dp; background-color: #ffffff10; }
  #page .info { margin-left: 176dp; }
  #page .title { font-size: 20dp; font-weight: bold; color: #ffd84a; }
  #page .cost { font-size: 16dp; margin: 2dp 0 8dp 0; }
  #page .about { font-size: 15dp; color: #e4e0d8; }
  #page .facts { font-size: 13dp; color: #a8a49c; margin-top: 8dp; }
  .btns { position: absolute; left: 176dp; bottom: 0; }
  .btn { display: inline-block; height: 28dp; line-height: 28dp; padding: 0 14dp; margin-right: 8dp; border-radius: 5dp;
         font-size: 14dp; text-align: center; cursor: pointer; background-color: #ffffff22; }
  .btn:hover { background-color: #ffffff44; }
  .btn.buy { background-color: #3f9b4f; color: #ffffff; font-weight: bold; }
  .btn.buy:hover { background-color: #52c266; }
  .btn.confirm { background-color: #e07a1f; color: #ffffff; font-weight: bold; }
  .btn.confirm:hover { background-color: #f29a45; }
  #hint { font-size: 13dp; color: #a8a49c; margin-top: 6dp; }
  #close { position: absolute; right: 14dp; top: 12dp; width: 80dp; height: 26dp; line-height: 26dp; text-align: center;
           border-radius: 5dp; background-color: #ffffff22; cursor: pointer; }
  #close:hover { background-color: #ffffff44; }
  #tip { position: absolute; font-size: 15dp; padding: 3dp 8dp; border-radius: 4dp; background-color: #14141aaa; }
  #tip .key { color: #ffd84a; font-weight: bold; }
</style></head>
<body>
  <div id="tip"></div>
  <div id="panel">
    <h1>The base's computer: tools</h1>
    <div id="close">Close</div>
    <div class="money" id="money"></div>
    <div id="cards"></div>
    <div id="page"></div>
    <div id="hint">Click a tool to see what it does.</div>
  </div>
</body></rml>]])

local open = false
local function setOpen(on)
  open = on
  shared.setPanel(on)
  ui.show(doc, true)
  ui.property(doc, "panel", "display", on and "block" or "none")
  if player.captureMouse then player.captureMouse(not on) end
  if on then hook.Run("ShopOpened") end
end

-- Each tool's picture (models.icon, as the tool bar's): nil while the engine draws it, then the PNG.
local pics, picTried = {}, {}
local function picOf(t)
  if not (t and t.model and models and models.icon) then return nil end
  if pics[t.id] then return pics[t.id] end
  if (picTried[t.id] or 0) > khy.time() then return nil end
  local path = t.model:match("^models/") and t.model or (shared.assets and shared.assets.path(t.model))
  local file = path and models.icon(path)
  if file then pics[t.id] = file else picTried[t.id] = khy.time() + 0.3 end
  return file
end
local function esc(text) return (tostring(text):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;")) end
local function picRml(t) local f = picOf(t); return f and ('<img src="' .. esc(f) .. '"/>') or '<div class="pic"></div>' end
local function priceText(t)
  if S.owned[t.id] then return '<span class="owned">Owned</span>' end
  if (t.price or 0) <= 0 then return "free" end
  if S.money >= t.price then return ("$%d"):format(math.floor(t.price + 0.5)) end
  return ('<span class="short">$%d (need $%d more)</span>'):format(t.price, math.ceil(t.price - S.money))
end

local view = { page = nil, confirm = false } -- nil: the list; else the tool id whose page is open
local function cardsRml()
  local out = {}
  for _, t in ipairs(B.tools) do
    out[#out + 1] = ('<div class="card" id="card_%s">%s<div class="name">%s</div><div class="price">%s</div></div>')
      :format(t.id, picRml(t), esc(t.name), priceText(t))
  end
  for i, l in ipairs(B.shopLater or {}) do
    out[#out + 1] = ('<div class="card dim" id="later_%d"><div class="pic"></div><div class="name">%s</div><div class="price later">Coming later</div></div>')
      :format(i, esc(l.name))
  end
  return table.concat(out)
end
local function pageRml(t)
  local facts = {}
  facts[#facts + 1] = t.twoHands and "Two hands" or "One hand"
  if t.pullsNails == "claw" then facts[#facts + 1] = "pulls nails" end
  if t.pries then facts[#facts + 1] = "pries planks" end
  if t.steel then facts[#facts + 1] = "cuts steel" end
  local btns
  if S.owned[t.id] then
    btns = '<div class="btn" id="back">Back</div><span class="owned">You own it: it hangs on the base\'s wall.</span>'
  elseif S.money < (t.price or 0) then
    btns = '<div class="btn" id="back">Back</div>'
  elseif view.confirm then
    btns = ('<div class="btn confirm" id="confirm">Confirm: buy for $%d</div><div class="btn" id="back">Back</div>'):format(t.price or 0)
  else
    btns = ('<div class="btn buy" id="buy">Buy for $%d</div><div class="btn" id="back">Back</div>'):format(t.price or 0)
  end
  return ('%s<div class="info"><div class="title">%s</div><div class="cost">%s</div><div class="about">%s</div><div class="facts">%s</div></div><div class="btns">%s</div>')
    :format(picRml(t), esc(t.name), priceText(t), esc(t.about or ""), table.concat(facts, ", "), btns)
end

local function buy(id)
  for _, t in ipairs(B.tools) do
    if t.id == id and not S.owned[id] and S.money >= (t.price or 0) then
      S.money = S.money - (t.price or 0)
      S.owned[id] = true
      print(("shop.lua: bought the %s for $%d ($%d left)"):format(t.name, t.price or 0, S.money))
      hook.Run("ToolBought", id)
      return true
    end
  end
  return false
end

local refresh, pending
local byId = {}
for _, t in ipairs(B.tools) do byId[t.id] = t end
local function show(id) view.page, view.confirm = id, false; refresh() end
local function wire()
  if view.page then
    ui.onClick(doc, "back", function() show(nil) end)
    local t = byId[view.page]
    if t and not S.owned[t.id] and S.money >= (t.price or 0) then
      if view.confirm then
        ui.onClick(doc, "confirm", function() if buy(t.id) then view.confirm = false; refresh() end end)
      else
        ui.onClick(doc, "buy", function() view.confirm = true; refresh() end)
      end
    end
  else
    for _, t in ipairs(B.tools) do ui.onClick(doc, "card_" .. t.id, function() show(t.id) end) end
  end
end
local missing = false -- a picture still being drawn: the list is drawn again a moment later
refresh = function()
  ui.text(doc, "money", ("You have $%.2f"):format(S.money))
  local t = view.page and byId[view.page]
  ui.property(doc, "cards", "display", t and "none" or "block")
  ui.property(doc, "page", "display", t and "block" or "none")
  ui.property(doc, "hint", "display", t and "none" or "block")
  if t then ui.rml(doc, "page", pageRml(t)) else ui.rml(doc, "cards", cardsRml()) end
  missing = false
  for _, tl in ipairs(t and { t } or B.tools) do if tl.model and not pics[tl.id] then missing = true end end
  wire()
end
ui.onClick(doc, "close", function() setOpen(false) end)
setOpen(false)

local function near()
  local p = player.position and player.position()
  if not p or not spot then return false end
  return (Vec(p.x, 0, p.z) - Vec(spot.x, 0, spot.z)):length() <= range
end

local tipWas, clock = nil, 0
pending = {}
hook.Add("Think", "shop", function(dt)
  if #pending > 0 then local todo = pending; pending = {}; for _, f in ipairs(todo) do f() end end
  clock = clock + (dt or 0.016)
  local close = near()
  -- one E for everything (02_interact.lua): the computer offers itself; E opens it only when it is the one looked at
  if close and spot and shared.interact then shared.interact.offer("shop", spot + Vec(0, 1.0, 0), range, "Use the computer") end
  local useE = shared.interact and shared.interact.pressed("shop") or (not shared.interact and input.pressed("interact"))
  if open then
    if input.pressed("interact") or not close then setOpen(false) end
  elseif close and useE and not (shared.carrying and shared.carrying()) then
    setOpen(true)
    view.page, view.confirm = nil, false
    refresh()
  end
  if open and missing and clock >= 0.09 then refresh() end
  if clock >= 0.1 then
    clock = 0
    local tip = ""
    if close and not open and (not shared.interact or shared.interact.mine("shop")) then
      local x, y = camera.toScreen(spot + Vec(0, desk.y + 0.55, 0))
      if x then
        tip = ('<prompt action="interact" label=""/> Use the computer (tools for sale)')
        ui.property(doc, "tip", "left", ("%.1f%%"):format(x * 100 - 10))
        ui.property(doc, "tip", "top", ("%.1f%%"):format(y * 100))
      end
    end
    if tip ~= tipWas then
      tipWas = tip
      ui.rml(doc, "tip", tip)
      ui.property(doc, "tip", "display", tip ~= "" and "block" or "none")
    end
  end
end)

-- The shop's state for other scripts and tests.
shared.shop = { spot = function() return spot end, range = range, buy = buy, open = function() return open end,
  -- yard_kit.lua: the computer into your inventory (nil) or down at a place.
  moveTo = function(at)
    unbuild()
    spot = at
    if at then build(at) elseif open then setOpen(false) end
  end,
  -- (another script's call is done in this script's next Think: a ui document answers only the script that opened it)
  setOpen = function(on) pending[#pending + 1] = function() setOpen(on); if on then view.page, view.confirm = nil, false; refresh() end end end,
  -- tests: open a tool's page, press its Buy, then Confirm (as the clicks do)
  page = function(id) pending[#pending + 1] = function() show(id) end end,
  press = function(what)
    pending[#pending + 1] = function()
      local t = view.page and byId[view.page]
      if what == "buy" and t then view.confirm = true; refresh()
      elseif what == "confirm" and t and view.confirm then buy(t.id); view.confirm = false; refresh()
      elseif what == "back" then show(nil) end
    end
  end,
  view = function() return view.page, view.confirm end }
print(("shop.lua: the computer is at (%.1f, %.1f); E within %.1f m opens the shop"):format(spot.x, spot.z, range))
