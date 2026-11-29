-- item_hints.lua: a bar at the bottom says which keys use the item in your hand (2026-12:
-- "there are no keys to use the C4, why is it so unintuitive"). Player 1, keyboard and mouse
-- (the pad's buttons in brackets).

local HOW = {
  sledgehammer  = "Left mouse: swing   Right mouse: overhead smash",
  pistol        = "Hold right mouse: aim   Left mouse: shoot",
  smg           = "Hold right mouse: aim   Hold left mouse: shoot",
  shotgun       = "Hold right mouse: aim   Left mouse: shoot",
  bazooka       = "Hold right mouse: aim   Left mouse: fire a rocket",
  grenade       = "Hold right mouse: aim   Left mouse: throw",
  c4            = "Left mouse: stick it on a wall (close) or throw it (far)   Q: set off all your C4",
  meteor_hammer = "Hold left mouse: aim the ring   Let go: throw",
  morning_star  = "Hold left mouse: whirl   Let go: strike",
  drone         = "Left mouse: launch the crate drone",
}
local ALWAYS = "R: swap weapon/tool   G: put away"

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; }
  #bar { display: none; position: absolute; bottom: 118dp; left: 50%; margin-left: -380dp; width: 760dp;
         text-align: center; padding: 8dp 12dp; border-radius: 10dp; background-color: #0e1220c8;
         color: #f2f4f8; font-size: 17dp; }
  #name { color: #ffcc44; font-weight: bold; }
  #more { color: #aeb6c8; font-size: 14dp; }
</style></head>
<body><div id="bar"><span id="name"></span> <span id="keys"></span><br/><span id="more"></span></div></body></rml>]])

local shown, lastText = false, nil
hook.Add("Think", "cb.item_hints", function()
  local cb = shared.cb
  local h = cb and cb.held and cb.held("p1")
  local want = h and not h.stowed and not cb.over and not cb.inSetup and HOW[h.key] ~= nil
  if want then
    local label = (cb.data and cb.data.items and cb.data.items[h.key] and cb.data.items[h.key].label) or h.key
    local count = h.left and string.format(" x%d", h.left) or ""
    local text = label .. count .. "|" .. HOW[h.key]
    if text ~= lastText then
      lastText = text
      ui.text(doc, "name", label .. count .. ":")
      ui.text(doc, "keys", HOW[h.key])
      ui.text(doc, "more", ALWAYS)
    end
  end
  if want ~= shown then
    shown = want and true or false
    ui.property(doc, "bar", "display", shown and "block" or "none")
  end
end)
