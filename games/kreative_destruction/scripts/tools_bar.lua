-- tools_bar.lua: the tool bar (loads after tools.lua: scripts load in name order) at the bottom of the screen (Kees 16:42, docs/DECISIONS.md D-47).
--
-- Slots 1 to 9, one per number key: 1 is the claw hammer, 2 the sledgehammer, and every tool you
-- buy goes in the next free slot (shared.state.hotbar, saved with the rest in M10). The slot in
-- your hands is lit; a slot whose tool is on your back (carrying, D-44) shows it dimmed. Q / Z
-- (d-pad right / left) step through the slots that hold a tool. A selection wheel for the pad
-- (the engine has the wheel, khy::ToolWheel, drawn with pictures by khy::DemoControlsModule)
-- comes later.

local B, S = shared.balance, shared.state
local T = shared.tools
local SLOTS = 9

-- Which tool sits in which slot: the tools you own, in the shop's order, unless you moved them.
S.hotbar = S.hotbar or {}
local function fill()
  local placed = {}
  for i = 1, SLOTS do if S.hotbar[i] then placed[S.hotbar[i]] = true end end
  for _, t in ipairs(B.tools) do
    if S.tools[t.id] and not placed[t.id] then
      for i = 1, SLOTS do
        if not S.hotbar[i] then S.hotbar[i] = t.id; placed[t.id] = true; break end
      end
    end
  end
end

-- Placement (editor Inspector, game row; saved in tuning.json, read when the script loads): on a phone held upright the
-- bar stacks down the left edge (Kees 7 Dec 14:41); a tap on a slot uses its tool.
local COL = tune.flag("toolbar.leftColumn", true, "Tool bar: left column on a phone held upright",
  "On: the slots stack down the left edge of an upright phone screen. Off: a row above the stick. Applies after a script reload.")
local SIZE = tune.number("toolbar.slotSize", 44, 28, 72, "Tool bar: slot size (dp)", "Width and height of a slot in the left column.")
local TOP = tune.number("toolbar.top", 30, 0, 80, "Tool bar: top edge (% of screen)", "How far down the left column starts.")
local LEFT = tune.number("toolbar.left", 6, 0, 60, "Tool bar: distance from left edge (dp)", "Gap between the screen edge and the column.")

local slots = {}
-- Each slot its own crumpled scrap (Kees 15 Dec 23:16: "the toolbar has the exact same layout as the papers ... I can
-- see the coffee mark ... crumpled paper, a little bit dense and wrinkles, each unique"): made once from the slot's
-- number (the same every run): a turn of a few degrees, one of two paper sheets shifted so no two show the same part,
-- and 3-4 pencil-thin creases, each a dark fold with a light edge beside it. KHY_OPTION_BAR_CRUMPLE=0: the plain notes (before).
local CRUMPLE = khy.option("bar_crumple") ~= "0"
local function crumple(i)
  if not CRUMPLE then return "", "" end
  local seed = i * 7919 + 13
  local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648; return seed / 2147483648 end
  local look = (i % 2 == 0) and ' style="transform: rotate(%.1fdeg); decorator: image(../ui/paper_card.png cover %d%% %d%%);"'
    or ' style="transform: rotate(%.1fdeg); decorator: image(../ui/paper_note.png cover %d%% %d%%);"'
  local style = look:format((rnd() - 0.5) * 7, math.floor(rnd() * 100), math.floor(rnd() * 100))
  local folds = {}
  for _ = 1, 3 + math.floor(rnd() * 2) do
    -- inside the 58 dp scrap at any turn (Kees 16 Dec 00:22: "the scratch marks outside of the papers ... should be
    -- inside"): starts 8..28 dp in, at most 22 dp long, within 40 degrees of level, 14..44 dp down (and the slot clips)
    local x, y, w, a = 8 + rnd() * 20, 14 + rnd() * 30, 12 + rnd() * 10, (rnd() - 0.5) * 80
    folds[#folds + 1] = ('<div class="fold" style="left: %.0fdp; top: %.0fdp; width: %.0fdp; transform: rotate(%.0fdeg);"></div>'):format(x, y, w, a)
    folds[#folds + 1] = ('<div class="fold lit" style="left: %.0fdp; top: %.0fdp; width: %.0fdp; transform: rotate(%.0fdeg);"></div>'):format(x, y + 1, w, a)
  end
  return style, table.concat(folds)
end
for i = 1, SLOTS do
  local style, folds = crumple(i)
  slots[#slots + 1] = ('<div class="slot" id="s%d"%s>%s<div class="pic" id="p%d"></div><div class="key">%d</div><div class="name" id="n%d"></div></div>'):format(i, style, folds, i, i, i)
end
local doc = ui.open((([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; pointer-events: none; }
  div { display: block; }
  #bar { position: absolute; bottom: 18dp; left: 0; width: 100%; text-align: center; }
  /* paper style (Kees 15 Dec 21:44, "even the toolbar ... stylized a little bit"): each slot a scrap of paper note with a
     pencil number, the tool in hand ringed in red pencil */
  .slot { display: inline-block; width: 58dp; height: 58dp; margin: 0 2dp; position: relative;
          decorator: image(../ui/paper_note.png cover); border-width: 2dp; border-color: #3b3a3a40; box-shadow: #00000060 1dp 3dp 6dp 0dp; }
  .slot { overflow: hidden; }
  .fold { position: absolute; height: 1dp; background-color: #3b3a3a26; transform-origin: 0% 50%; }
  .fold.lit { background-color: #ffffff4d; }
  .slot.empty { opacity: 0.55; }
  .slot.on { border-width: 3dp; border-color: #b02a1e; }
  .slot.away { opacity: 0.5; }
  .key { position: absolute; left: 5dp; top: 0dp; font-family: Caveat; font-size: 18dp; font-weight: bold; color: #3b3a3a; }
  .slot.on .key { color: #b02a1e; }
  .name { position: absolute; left: 3dp; right: 3dp; bottom: 3dp; font-family: Caveat; font-size: 15dp; color: #3b3a3a; text-align: center; line-height: 1.0; }
  .pic { position: absolute; left: 3dp; top: 3dp; width: 52dp; height: 52dp; }
  .pic img { width: 52dp; height: 52dp; }
  /* Phone (class "touch" on the body, set from input.style(); the same rule CB's hud.lua uses): the stick sits bottom left and
     the buttons arc from bottom right, so in portrait the bar moves up above them and its slots shrink to fit nine in a row
     (Kees's phone shot, 7 Dec: the bar sat under the stick). */
  @media (orientation: portrait) {
    body.touch #bar { bottom: 26%; }
    body.touch .slot { width: 36dp; height: 36dp; margin: 0 1dp; border-radius: 6dp; }
    body.touch .pic { left: 2dp; top: 2dp; width: 32dp; height: 32dp; }
    body.touch .pic img { width: 32dp; height: 32dp; }
    body.touch .name { display: none; }
    body.touch .key { font-size: 10dp; left: 3dp; top: 1dp; }
    /* Left column (Kees 7 Dec 14:41: use the tall screen, tap a slot to use the item): the slots stack down the left edge.
       Position and size come from tune.* (editor Inspector, game row), filled in where %NAME% stands. */
    body.touch.col #bar { left: %LEFT%dp; bottom: auto; top: %TOP%; width: %W%dp; text-align: left; }
    body.touch.col .slot { display: block; width: %SIZE%dp; height: %SIZE%dp; margin: 0 0 4dp 0; }
    body.touch.col .pic { width: %PIC%dp; height: %PIC%dp; }
    body.touch.col .pic img { width: %PIC%dp; height: %PIC%dp; }
  }
  .slot { pointer-events: auto; }
</style></head>
<body id="toolsbody"><div id="bar">]] .. table.concat(slots) .. [[</div></body>
</rml>]]):gsub("%%(%u+)%%", { LEFT = tostring(LEFT), TOP = TOP .. "%", W = tostring(SIZE + 4), SIZE = tostring(SIZE), PIC = tostring(SIZE - 4) })))
-- On a phone the bar steps above the stick and the buttons (the "touch" rules in the style): the class follows the device in
-- hand, as CB's hud.lua does.
local function touchLayout(style) ui.class(doc, "toolsbody", "touch", style == "touch") end
ui.class(doc, "toolsbody", "col", COL)
hook.Add("InputStyle", "kd.tools_bar.touch", touchLayout)
if input.style then touchLayout(input.style()) end
for i = 1, SLOTS do
  ui.onClick(doc, "s" .. i, function() if S.hotbar[i] then T.equip(S.hotbar[i]) end end)
end
ui.show(doc, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "tools_bar", function(on) ui.show(doc, on) end)

-- Each tool's picture (Kees 2026-11-25 22:36: icons, not text; "a snapshot of the item itself with a transparent
-- background"): the engine draws the model once (models.icon); until then, or without the pack, the name shows.
local pics, picTried = {}, {}
local function picOf(t)
  if not (t and t.model and models and models.icon) then return nil end
  if pics[t.id] then return pics[t.id] end
  if (picTried[t.id] or 0) > khy.time() then return nil end
  local path = shared.assets and shared.assets.path(t.model)
  local file = path and models.icon(path)
  if file then pics[t.id] = file else picTried[t.id] = khy.time() + 0.3 end
  return file
end
local function attr(text) return (tostring(text):gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"):gsub('"', "&quot;")) end

local shown = {}
local function set(key, value, f)
  if shown[key] ~= value then shown[key] = value; f() end
end
local function draw()
  fill()
  local current = T.current and T.current()
  local away = player.stowed and player.stowed() or false
  for i = 1, SLOTS do
    local id = S.hotbar[i]
    local t = id and T.byId[id]
    local file = picOf(t)
    local name = (t and not file) and t.name or "" -- the picture says what it is; the name only until it is there
    set("n" .. i, name, function() ui.text(doc, "n" .. i, name) end)
    local img = file and ('<img src="' .. attr(file) .. '"/>') or ""
    set("p" .. i, img, function() ui.rml(doc, "p" .. i, img) end)
    set("e" .. i, t == nil, function() ui.class(doc, "s" .. i, "empty", t == nil) end)
    local on = t ~= nil and current ~= nil and t.id == current.id
    set("o" .. i, on, function() ui.class(doc, "s" .. i, "on", on) end)
    set("a" .. i, on and away, function() ui.class(doc, "s" .. i, "away", on and away) end)
  end
end

-- The number keys (tool.1..9, defined in tools.lua) pick the slot's tool, so a bought tool is on the key it shows.
shared.hotbar = { slotOf = function(id) for i = 1, SLOTS do if S.hotbar[i] == id then return i end end end }

hook.Add("Think", "hotbar", function()
  -- 1-3 spend points while the level panel is open (hud.lua); carrying, 1-3 are the grips (carry.lua)
  local busy = (shared.levelPanelOpen and shared.levelPanelOpen()) or (shared.carrying and shared.carrying())
    or (shared.pushingCart and shared.pushingCart())
  for i = 1, SLOTS do
    if not busy and input.pressed("tool." .. i) and S.hotbar[i] then T.equip(S.hotbar[i]) end
  end
  draw()
end)
