-- shop.lua: the base's computer, where you buy tools (docs/SPEC.md M7).
--
-- Walk up to the computer by the portable office and press E (interact): the shop opens with the
-- mouse free. Each tool you can buy has its price and a Buy button; a tool you own says Owned; one
-- you can't afford yet says how much more you need; the tools still to come are greyed, "coming
-- later". Point at a row and it opens to a line on what the tool does. E or Close shuts it, and so
-- does walking away.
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
  #panel { position: absolute; left: 25%; top: 12%; width: 50%; padding: 14dp 18dp; border-radius: 10dp;
           background-color: #141a26f0; border-width: 2dp; border-color: #ffd84a80; }
  h1 { display: block; font-size: 22dp; font-weight: bold; color: #ffd84a; margin-bottom: 4dp; }
  .money { font-size: 15dp; margin-bottom: 10dp; }
  .row { position: relative; min-height: 34dp; padding: 6dp 8dp; margin-bottom: 4dp; border-radius: 6dp; background-color: #ffffff12; }
  .row:hover { background-color: #ffffff26; }
  .row .desc { display: none; padding: 32dp 10dp 2dp 10dp; font-size: 14dp; color: #d8d4cc; }
  .row:hover .desc { display: block; }
  .row .name { position: absolute; left: 10dp; top: 8dp; font-size: 16dp; font-weight: bold; }
  .row .price { position: absolute; left: 52%; top: 8dp; font-size: 16dp; }
  .row .act { position: absolute; right: 8dp; top: 5dp; width: 120dp; height: 24dp; line-height: 24dp; text-align: center;
              font-size: 14dp; border-radius: 5dp; }
  .buy { background-color: #3f9b4f; color: #ffffff; font-weight: bold; cursor: pointer; }
  .buy:hover { background-color: #52c266; }
  .owned { color: #9fe0a8; }
  .short { color: #ff9b8a; }
  .later { color: #9a9a9a; }
  .row.dim .name, .row.dim .price { color: #8a8a8a; }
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
    <div id="rows"></div>
    <div id="hint">Point at a tool to see what it does.</div>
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

-- The rows: what you can buy, then what comes later. Built each time it opens or you buy.
local function rowsRml()
  local out = {}
  for _, t in ipairs(B.tools) do
    local act
    if S.tools[t.id] then
      act = '<div class="act owned">Owned</div>'
    elseif S.money >= (t.price or 0) then
      act = ('<div class="act buy" id="buy_%s">Buy</div>'):format(t.id)
    else
      act = ('<div class="act short">Need $%d more</div>'):format(math.ceil((t.price or 0) - S.money))
    end
    out[#out + 1] = ('<div class="row" id="row_%s"><div class="name">%s</div><div class="price">%s</div>%s<div class="desc">%s</div></div>')
      :format(t.id, t.name, (t.price or 0) > 0 and ("$" .. t.price) or "free", act, t.about or "")
  end
  for i, l in ipairs(B.shopLater or {}) do
    out[#out + 1] = ('<div class="row dim" id="later_%d"><div class="name">%s</div><div class="price">-</div><div class="act later">Coming later</div><div class="desc">%s</div></div>')
      :format(i, l.name, l.about or "")
  end
  return table.concat(out)
end

local function buy(id)
  for _, t in ipairs(B.tools) do
    if t.id == id and not S.tools[id] and S.money >= (t.price or 0) then
      S.money = S.money - (t.price or 0)
      S.tools[id] = true
      print(("shop.lua: bought the %s for $%d ($%d left)"):format(t.name, t.price or 0, S.money))
      hook.Run("ToolBought", id)
      return true
    end
  end
  return false
end

local refresh
local function wire()
  -- Only the rows rowsRml gave a Buy button (not owned, affordable): an owned tool (the free claw) has none.
  for _, t in ipairs(B.tools) do
    if not S.tools[t.id] and S.money >= (t.price or 0) then
      ui.onClick(doc, "buy_" .. t.id, function() if buy(t.id) then refresh() end end)
    end
  end
end
refresh = function()
  ui.text(doc, "money", ("You have $%.2f"):format(S.money))
  ui.rml(doc, "rows", rowsRml())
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
hook.Add("Think", "shop", function(dt)
  clock = clock + (dt or 0.016)
  local close = near()
  if open then
    if input.pressed("interact") or not close then setOpen(false) end
  elseif close and input.pressed("interact") and not (shared.carrying and shared.carrying()) then
    setOpen(true)
    refresh()
  end
  if clock >= 0.1 then
    clock = 0
    local tip = ""
    if close and not open then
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
  setOpen = function(on) setOpen(on); if on then refresh() end end }
print(("shop.lua: the computer is at (%.1f, %.1f); E within %.1f m opens the shop"):format(spot.x, spot.z, range))
