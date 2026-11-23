-- kids_goal_menu.lua: a goal menu a child can drive with a gamepad alone. Pick what the game
-- is about (race, collect, break things...), change a number with left and right, press A on
-- "Make it": the game's process diagram is made and saved, and the rules run it. D-pad and A and
-- B; the keyboard's arrows, Enter and Escape do the same. (docs/PROCESS.md "The kids' menu")

input.define("menu_up", "Menu up", "Up", "dpad_up")
input.define("menu_down", "Menu down", "Down", "dpad_down")
input.define("menu_left", "Menu left", "Left", "dpad_left")
input.define("menu_right", "Menu right", "Right", "dpad_right")
input.define("menu_accept", "Menu accept", "Return", "a")
input.define("menu_back", "Menu back", "Escape", "b")

-- The names a kid can pick from: here the game's own zones and things.
kidsmenu.names("zone", { "castle", "tower", "bridge" })
kidsmenu.names("item", { "coin", "gem" })
kidsmenu.names("set", { "crates", "walls" })
kidsmenu.names("group", { "robots" })
kidsmenu.open()

local menu = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; font-size: 26dp; color: #f2f4f8; }
  div { display: block; }
  #panel { position: absolute; left: 10%; top: 10%; width: 80%; padding: 20dp 28dp; background-color: #10141ee6; border-radius: 14dp; }
  #hint { font-size: 18dp; color: #9aa3b8; margin-top: 14dp; }
  #message { color: #8be08b; margin-top: 8dp; }
  .row { padding: 8dp 12dp; border-radius: 8dp; }
  .focus { background-color: #5b4bd6; }
  .value { float: right; color: #ffd36b; }
</style></head>
<body><div id="panel"><div id="title"></div><div id="rows"></div><div id="message"></div><div id="hint"></div></div></body>
</rml>]])

local function draw()
  local v = kidsmenu.view()
  ui.text(menu, "title", v.title)
  local rows = {}
  for _, r in ipairs(v.rows) do
    local value = r.value ~= "" and ('<span class="value">%s%s%s</span>'):format(r.changes and "&lt; " or "", r.value, r.changes and " &gt;" or "") or "" -- markup: a bare < would start a tag
    rows[#rows + 1] = ('<div class="row%s">%s %s</div>'):format(r.focus and " focus" or "", r.text, value)
  end
  ui.rml(menu, "rows", table.concat(rows))
  ui.text(menu, "message", v.message)
  ui.text(menu, "hint", v.hint)
end
draw()

hook.Add("Think", "kids.menu", function()
  for _, name in ipairs({ "up", "down", "left", "right", "accept", "back" }) do
    if input.pressed("menu_" .. name) and kidsmenu.input(name) then draw() end
  end
  if kidsmenu.done() then
    kidsmenu.save("process.gpmn.json")       -- next to game.json
    ui.show(menu, false)
    local p = process.load("process.gpmn.json")
    if p then process.start(p) end
    hook.Remove("Think", "kids.menu")
  end
end)
