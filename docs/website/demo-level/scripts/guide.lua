-- guide.lua: the card in the corner of the web demo: which moves there are.
input.define("guide", "Show or hide the guide", "H", "dpad_down")

local card = ui.open([[
<rml>
<head>
  <style>
    body { font-family: Noto Sans; font-size: 16dp; color: #f2f4f8; }
    div { display: block; }
    #card { position: absolute; left: 20dp; top: 20dp; width: 430dp; padding: 12dp 18dp;
            background-color: #1c1329e6; border-radius: 12dp; }
    h1 { display: block; font-size: 22dp; font-weight: bold; margin-bottom: 4dp; }
    .row { margin: 4dp 0; }
    .dim { color: #b3a5d0; font-size: 14dp; margin-top: 8dp; }
  </style>
</head>
<body>
  <div id="card">
    <h1>Khymera playground</h1>
    <div class="row"><prompt action="move" label="Walk and jog"/>   <prompt action="sprint" label="Sprint"/></div>
    <div class="row"><prompt action="jump" label="Jump: tap, hold, or hold while running"/></div>
    <div class="row"><prompt action="jump" label="Vault the fence, climb the blocks and walls"/></div>
    <div class="row"><prompt action="crouch" label="Crouch, or let go of a ledge"/></div>
    <div class="row"><prompt action="interact" label="Pick up or put down the lantern"/></div>
    <div class="row"><prompt action="push" label="Push the dummy: it falls and gets up"/></div>
    <div class="row">Also try the stairs, the low tunnel, the narrow gap and the beam.</div>
    <div class="dim"><prompt action="guide" label="Hide this"/></div>
  </div>
</body>
</rml>
]])
local shown, menu = true, ui.menuOpen()
local function refresh() ui.show(card, shown and not menu) end
refresh()
hook.Add("Menu", "guide.menu", function(open)
  menu = open
  refresh()
end)
hook.Add("Think", "guide.toggle", function()
  if input.pressed("guide") then
    shown = not shown
    refresh()
  end
end)
