-- tools_bar.lua: the tool bar (loads after tools.lua: scripts load in name order) at the bottom of the screen (Kees 16:42, docs/DECISIONS.md D-47).
--
-- Slots 1 to 9, one per number key: 1 is the claw hammer, 2 the sledgehammer, and every tool you
-- buy goes in the next free slot (shared.state.hotbar, saved with the rest in M10). The slot in
-- your hands is lit; a slot whose tool is on your back (carrying, D-44) shows it dimmed. Q / Z
-- (d-pad right / left) step through the slots that hold a tool. A selection wheel for the pad
-- (the engine has the wheel's maths, kke::RadialMenu in kke/Orders.h, but no drawn widget yet)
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

local slots = {}
for i = 1, SLOTS do
  slots[#slots + 1] = ('<div class="slot" id="s%d"><div class="key">%d</div><div class="name" id="n%d"></div></div>'):format(i, i, i)
end
local doc = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; pointer-events: none; }
  div { display: block; }
  #bar { position: absolute; bottom: 18dp; left: 0; width: 100%; text-align: center; }
  .slot { display: inline-block; width: 58dp; height: 58dp; margin: 0 2dp; border-radius: 8dp;
          background-color: #10141eb0; border-width: 2dp; border-color: #ffffff30; position: relative; }
  .slot.empty { background-color: #10141e60; }
  .slot.on { background-color: #2a2412e0; border-color: #ffcc44; }
  .slot.away { opacity: 0.5; }
  .key { position: absolute; left: 5dp; top: 2dp; font-size: 12dp; color: #c9cbd2; }
  .slot.on .key { color: #ffcc44; }
  .name { position: absolute; left: 3dp; right: 3dp; bottom: 5dp; font-size: 11dp; text-align: center; line-height: 1.1; }
</style></head>
<body><div id="bar">]] .. table.concat(slots) .. [[</div></body>
</rml>]])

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
    set("n" .. i, t and t.name or "", function() ui.text(doc, "n" .. i, t and t.name or "") end)
    set("e" .. i, t == nil, function() ui.class(doc, "s" .. i, "empty", t == nil) end)
    local on = t ~= nil and current ~= nil and t.id == current.id
    set("o" .. i, on, function() ui.class(doc, "s" .. i, "on", on) end)
    set("a" .. i, on and away, function() ui.class(doc, "s" .. i, "away", on and away) end)
  end
end

-- The number keys (tool.1..9, defined in tools.lua) pick the slot's tool, so a bought tool is on the key it shows.
shared.hotbar = { slotOf = function(id) for i = 1, SLOTS do if S.hotbar[i] == id then return i end end end }

hook.Add("Think", "hotbar", function()
  local busy = shared.levelPanelOpen and shared.levelPanelOpen() -- 1-3 spend points while the level panel is open (hud.lua)
  for i = 1, SLOTS do
    if not busy and input.pressed("tool." .. i) and S.hotbar[i] then T.equip(S.hotbar[i]) end
  end
  draw()
end)
