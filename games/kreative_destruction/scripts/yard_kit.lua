-- yard_kit.lua: the computer and the skip are yours to move (Kees 2026-11-26: "you should be able to place
-- the computer and the container, just have them as items in your inventory, like in 0 and 9").
--   9  the computer: standing within 4 m of it, picks it up; in your inventory, puts it down 2.5 m ahead.
--   0  the skip: the same.
-- While one is in your inventory it does nothing (no shop, no pay); the small box over the tool bar's right
-- end says where each is. The shop (shop.lua) and the skip (skip.lua) read the new place themselves.
local SITE = shared.site

input.define("kit.computer", "Computer: pick up / put down", "9", "dpad_up")
input.define("kit.skip", "Skip: pick up / put down", "0", "dpad_down")

local PICK = 4.0  -- m: how close you stand to pick one up
local AHEAD = 2.5 -- m: where it goes down, ahead of you along the view
local held = { computer = false, skip = false }

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  #kit { position: absolute; right: 2%; bottom: 3%; width: 220dp; padding: 6dp 10dp; border-radius: 8dp;
         background-color: #10141ec0; font-size: 14dp; }
  .row { display: block; height: 22dp; }
  .key { display: inline-block; width: 18dp; font-weight: bold; color: #ffd84a; }
  .held { color: #7fd8ff; }
  /* upright (a tall window, khy-portrait): the bar is centred and nine slots fill the width, and the speech card sits
     just over it, nearly as wide (G840: over slots 8-9 on dfa439c21; 88dp up, over the card's corner on 97edafbf0): the
     box goes to the left edge, a third of the way up, over the skill-point line, narrower */
  .khy-portrait #kit { right: auto; left: 2%; bottom: 34%; width: 150dp; }
  body.touch #kit { display: none; } /* a phone has no 9 and 0 keys; the box sat over the touch buttons */
</style></head>
<body id="body"><div id="kit"></div></body></rml>]])
-- On a phone (input.style() "touch") the body gets the class "touch": the portrait rules above step out of the stick
-- and the buttons (engine TouchControls, the bottom third of a portrait screen; Kees 2026-12-07 phone).
local function touchLayout(style) ui.class(doc, "body", "touch", style == "touch") end
hook.Add("InputStyle", "kit.touch", touchLayout)
if input.style then touchLayout(input.style()) end

ui.show(doc, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "kit", function(on) ui.show(doc, on) end)

-- Kees 2026-11-28: the button's picture follows the device in use (engine <prompt>, khy::ButtonPrompts).
local function row(action, name, isHeld)
  return ('<div class="row"><prompt action="%s" label=""/> %s%s</div>'):format(action, name,
    isHeld and ' <span class="held">(in your inventory: press to put down)</span>' or "")
end
-- Drawn from this script's own Think (another script calling shared.kit may not touch this document).
local dirty = true
local function refresh() dirty = true end

-- The ground under a point ahead of you (the floor of the site, or what stands there).
local function spotAhead()
  local p = player.position()
  local f = camera.forward()
  local flat = Vec(f.x, 0, f.z)
  if flat:length() < 0.01 then flat = Vec(0, 0, -1) end
  local at = p + flat:normalized() * AHEAD
  local down = physics.raycast(at + Vec(0, 3, 0), Vec(0, -1, 0), 10)
  return Vec(at.x, down and down.pos.y or p.y, at.z)
end

local function near(at) return at and (Vec(at.x, 0, at.z) - Vec(player.position().x, 0, player.position().z)):length() <= PICK end

local yours = false -- you picked the computer up or put it down yourself: yard.lua leaves it where you have it (G303)
local function toggleComputer()
  local shop = shared.shop
  if not shop or not shop.moveTo then return end
  if held.computer then
    local at = spotAhead()
    shop.moveTo(at)
    held.computer = false
    print(("yard_kit.lua: the computer is down at (%.1f, %.1f)"):format(at.x, at.z))
  elseif near(shop.spot()) then
    shop.moveTo(nil)
    held.computer = true
    yours = true
    print("yard_kit.lua: the computer is in your inventory")
  end
  refresh()
end

local function toggleSkip()
  local prop = shared.skipProp
  if not prop or not shared.place then return end
  if held.skip then
    local at = spotAhead()
    local inst, _, body = shared.place(prop.model, at, prop.yaw, prop.opts)
    prop.inst, prop.body = inst, body
    SITE.skip = at
    held.skip = false
    print(("yard_kit.lua: the skip is down at (%.1f, %.1f)"):format(at.x, at.z))
  elseif SITE.skip and near(SITE.skip) then
    if prop.inst then models.remove(prop.inst) end
    if shared.removeBodies then shared.removeBodies(prop.body) end
    prop.inst, prop.body = nil, nil
    SITE.skip = nil
    held.skip = true
    print("yard_kit.lua: the skip is in your inventory")
  end
  refresh()
end

-- Only in the yard (Kees 15 Dec 23:16: "the computer and the skip are constantly on the bottom right ... they should only
-- be there when you're actually in the yard"), or while one of them is in your inventory. KHY_OPTION_KIT_EVERYWHERE=1: before.
local KIT_EVERYWHERE = khy.option("kit_everywhere") == "1"
local kitShown = nil
hook.Add("Think", "yard_kit", function()
  if dirty then
    dirty = false
    ui.rml(doc, "kit", row("kit.computer", "Computer", held.computer) .. row("kit.skip", "Skip", held.skip))
  end
  local want = KIT_EVERYWHERE or (shared.yard and shared.yard.here) or held.computer or held.skip or false
  if input.style and input.style() == "touch" then want = false end -- (a phone: never, as body.touch #kit says)
  if want ~= kitShown then
    kitShown = want
    ui.property(doc, "kit", "display", want and "block" or "none")
  end
  if shared.panelOpen then return end
  -- hands full: the D-pad picks the grip (carry.lua, K6 Kees 2026-12-03)
  if (shared.carrying and shared.carrying()) or (shared.pushingCart and shared.pushingCart()) then return end
  if input.pressed("kit.computer") then toggleComputer() end
  if input.pressed("kit.skip") then toggleSkip() end
end)

-- town.lua: the computer and the skip go with you to the next level (a new place, wherever they were).
local function moveTo(computerAt, skipAt)
  if shared.shop and shared.shop.moveTo then shared.shop.moveTo(computerAt) end
  held.computer = false
  local prop = shared.skipProp
  if prop and shared.place then
    if prop.inst then models.remove(prop.inst) end
    if shared.removeBodies then shared.removeBodies(prop.body) end
    local inst, _, body = shared.place(prop.model, skipAt, prop.yaw, prop.opts)
    prop.inst, prop.body = inst, body
    SITE.skip = skipAt
    held.skip = false
  end
  refresh()
end

shared.kit = { computer = toggleComputer, skip = toggleSkip, held = held, moveTo = moveTo, -- tests, town.lua
               placed = function() return yours end } -- yard.lua (G303)
