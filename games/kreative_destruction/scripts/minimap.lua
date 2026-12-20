-- minimap.lua: a round map on the right (Kees 16 Dec 00:22: "a minimap with a marker for the junkyard, like CB's base
-- marker"). You in the middle, the map turned so where the camera looks is up; the yard's marker (and your pickup's)
-- where they are, or on the rim pointing their way with how far, when they are further than the map reaches.
-- What you can edit: B.minimap (00_balance.lua or here): size (dp), range (m middle to rim), where it sits.
-- KHY_OPTION_KD_MINIMAP=0: no map (before).
if khy.option("kd_minimap") == "0" then return end
local B = shared.balance
B.minimap = B.minimap or {
  size = 190, range = 120, right = 22, top = 46, signBand = 0.25, touchTop = 41, touchSize = 25,
}
-- top: % of the screen's height; signBand: share of its width; touchTop, touchSize: sideways on a phone (vh)
local M = B.minimap
local SIZE = math.floor((M.size or 190) / 2) * 2
local R = SIZE // 2
-- Proof fix (G420 phone, dbd4c24c8: sideways the map lay on Aim, Crouch and Interact): sideways with the touch controls
-- (engine class khy-touch) it sits on the left, 10dp in, between the money note and the stick, M.touchSize vh
-- round (the marks are placed in % of the map, so it may be any size).
-- KHY_OPTION_MINIMAP_TOUCH=old: on the right as before.
local TOUCH = khy.option("minimap_touch") ~= "old"
local TS, TT = M.touchSize or 25, M.touchTop or 41
local touchRule = (".khy-landscape.khy-touch.clear #map { right: auto; left: 10dp; top: %gvh; "
  .. "width: %gvh; height: %gvh; border-radius: %gvh; }"):format(TT, TS, TS, TS / 2)
-- Proof fix (G954 phone, c4c650beb: "Junkyard 290 m" wrapped and ran past the rim): a label is one line, 70% of the
-- map wide, and kept inside the circle (in mark() below).
-- KHY_OPTION_MINIMAP_LABEL_INSIDE=off: 80dp wide, may wrap and run past the rim (before).
local INSIDE = khy.option("minimap_label_inside") ~= "off"
local labRule = INSIDE and ".lab { width: 70%; margin-left: -35%; white-space: nowrap; }" or ""

local doc = ui.open(([[
<rml><head><style>
  body { width: 100%%; height: 100%%; pointer-events: none; font-family: Noto Sans; }
  div { display: block; }
  #map { position: absolute; right: %ddp; top: %d%%; width: %ddp; height: %ddp; border-radius: %ddp;
         background-color: #1c2a1ccc; border-width: 3dp; border-color: #f4f2eecc; }
  #me { position: absolute; left: 50%%; top: 50%%; width: 12dp; height: 12dp; margin-left: -6dp; margin-top: -6dp;
        border-radius: 6dp; background-color: #ffffff; border-width: 2dp; border-color: #14141a; }
  #up { position: absolute; left: 50%%; top: 4dp; width: 20dp; margin-left: -10dp; text-align: center; font-size: 12dp;
        color: #f4f2ee; }
  .mk { position: absolute; width: 18dp; height: 18dp; margin-left: -9dp; margin-top: -9dp; border-radius: 4dp;
        border-width: 2dp; border-color: #14141a; }
  .yard { background-color: #e07a1f; }
  .truck { background-color: #3c7fd6; border-radius: 9dp; }
  .lab { position: absolute; width: 80dp; margin-left: -40dp; text-align: center; font-size: 12dp; color: #f4f2ee;
         font-effect: outline(1dp #14141a); }
  %s
  %s
</style></head><body id="mapbody"><div id="map"></div></body></rml>]]):format(
  M.right or 22, M.top or 46, SIZE, SIZE, R, touchRule, labRule))
ui.class(doc, "mapbody", "clear", TOUCH)
-- G395 phone10: no map in the room you wake up in (it stands far from the town; in portrait the wardrobe's callout sat
-- inside the map's circle). home.lua's steps are S.home until "done". KHY_OPTION_KD_MINIMAP_HOME=on: shown there too.
local function atHome()
  if khy.option("kd_minimap_home") == "on" then return false end
  local h = shared.state and shared.state.home
  return h ~= nil and h ~= "done"
end
local hudOn = not shared.hudShown or shared.hudShown()
-- G395 r3 (phone11 landscape yard: "Open the welcome box" ran under the map, "...bo" cut): while the map shows, world
-- signs keep out of its column, a band of M.signBand of the screen's width at the right edge (engine sign.clearSides);
-- hidden, the band is B.signSides' again. KHY_OPTION_MINIMAP_SIGN_BAND=off: signs may run under the map (before).
local BAND = khy.option("minimap_sign_band") ~= "off" and sign and sign.clearSides and (M.signBand or 0.25) or nil
-- sideways on a phone (the map on the left, TOUCH): window.size() in pixels, wider than tall
local function sidewaysTouch()
  if not (TOUCH and window and window.size and input and input.style and input.style() == "touch") then return false end
  local w, h = window.size()
  return (w or 0) > (h or 0)
end
local wasSideways, leftSet
local function showMap()
  local on = hudOn and not atHome()
  ui.show(doc, on)
  wasSideways = sidewaysTouch()
  if BAND then
    local baseL, baseR = B.signSides and B.signSides[1] or 0, B.signSides and B.signSides[2] or 0
    if on and wasSideways then -- the map on the left: its column there (TS vh wide, 10dp in) instead
      local w, h = window.size()
      sign.clearSides(math.max(baseL, TS / 100 * h / math.max(w, 1) + 0.02), baseR)
      leftSet = true
    else -- the left band is only given back when this file took it (nil keeps what others set)
      sign.clearSides(leftSet and baseL or nil, on and math.max(baseR, BAND) or baseR)
      leftSet = false
    end
  end
end
showMap()
hook.Add("HudShown", "kd.minimap", function(on) hudOn = on showMap() end)
hook.Add("HomeStep", "kd.minimap", showMap)

-- where the yard is (its arrive spot, yard.lua), else B.yard.offset
local function yardAt()
  local Y = shared.yard
  if Y and Y.arriveAt then
    local ok, at = pcall(Y.arriveAt)
    if ok and at then return at end
  end
  return B.yard and B.yard.offset or nil
end
local function truckAt()
  local id = shared.pickup and shared.pickup.id and shared.pickup.id()
  local st = id and vehicle and vehicle.state(id)
  return st and st.pos or nil
end

local clock = 0
hook.Add("Think", "kd.minimap", function(dt)
  clock = clock + (dt or 0.016)
  if clock < 0.1 then return end
  clock = 0
  -- turned the phone (or the controls changed): the sign bands follow
  if sidewaysTouch() ~= wasSideways then showMap() end
  local me = player.position and player.position()
  if not me then return end
  local f = camera.forward()
  local fwd = Vec(f.x, 0, f.z)
  fwd = fwd:length() > 1e-3 and fwd:normalized() or Vec(0, 0, 1)
  local right = Vec(-fwd.z, 0, fwd.x)
  local k = R / (M.range or 120) -- dp a metre
  local out = { '<div id="me"></div><div id="up">^</div>' }
  local function pct(v) return v / SIZE * 100 end -- marks in % of the map (it is smaller sideways on a phone)
  local function mark(at, cls, label)
    if not at then return end
    local d = Vec(at.x - me.x, 0, at.z - me.z)
    local x, y = d:dot(right) * k, -d:dot(fwd) * k
    local len = math.sqrt(x * x + y * y)
    local rim = R - 12
    local far = len > rim
    if far then x, y = x * rim / len, y * rim / len end
    out[#out + 1] = ('<div class="mk %s" style="left: %.1f%%; top: %.1f%%;"></div>'):format(cls, pct(R + x), pct(R + y))
    local text = far and ("%s %d m"):format(label, math.floor(d:length() + 0.5)) or label
    local lx, ly = x, y + 10
    if INSIDE then
      -- the line below the mark, but no lower or higher than where the circle is still as wide as the line, then slid
      -- toward the middle until its ends are inside too (map units: R middle to rim; the line is 0.7 R either side,
      -- about 16 of them high, ly its top)
      local most = math.sqrt(math.max(0, R * R - (0.7 * R + 4) ^ 2))
      local mid = math.max(-most, math.min(most, ly + 8))
      ly = mid - 8
      local room = math.max(0, math.sqrt(math.max(0, R * R - mid * mid)) - 0.7 * R - 4)
      lx = math.max(-room, math.min(room, lx))
    end
    out[#out + 1] = ('<div class="lab" style="left: %.1f%%; top: %.1f%%;">%s</div>'):format(
      pct(R + lx), pct(R + ly), text)
  end
  if not (shared.pickup and shared.pickup.riding and shared.pickup.riding()) then mark(truckAt(), "truck", "Pickup") end
  mark(yardAt(), "yard", "Junkyard")
  ui.rml(doc, "map", table.concat(out))
end)
