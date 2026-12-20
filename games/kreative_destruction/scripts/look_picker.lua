-- look_picker.lua: the character screen (Kees 15 Dec 21:24: "a new interface where you have only the character with
-- some light on him and a white background, where you can rotate it and select the different elements of the body, so
-- you can colour him ... like an actual character customization"). Opened at the wardrobe (home.lua): you are taken to
-- a small white studio far from everything (B.lookPicker.studio), lit by three lamps, the camera held in front of you,
-- a panel on the right:
--   the parts (Shirt = the body's M_Main, Trousers and joints = M_Joints; later more), each with a row of swatches,
--   rotate left / right, Done (keeps the colours) and Back (puts back what you had), both return you to the room.
--   pad: up/down part, left/right colour, LB/RB rotate, A done, B back; keys: the same ui actions; mouse: click.
-- A body without M_Main is coloured whole by the shirt's colour. Saved: S.look = { main = i, second = j }.
-- shared.lookPicker = { open(done, back), isOpen(), apply(), choose(row, i), close(keep) } (tests).
-- KHY_OPTION_LOOK_PICKER=off: the wardrobe dresses you without it. What you can edit: B.lookPicker below.
local B, S = shared.balance, shared.state
B.lookPicker = B.lookPicker or {
  colours = {
    { name = "Safety orange", c = Vec(0.95, 0.45, 0.08) }, { name = "Hi-vis yellow", c = Vec(0.92, 0.88, 0.12) },
    { name = "Work blue", c = Vec(0.14, 0.3, 0.7) }, { name = "Red", c = Vec(0.8, 0.14, 0.12) },
    { name = "Green", c = Vec(0.2, 0.62, 0.28) }, { name = "Purple", c = Vec(0.5, 0.28, 0.78) },
    { name = "White", c = Vec(0.9, 0.9, 0.88) }, { name = "Grey", c = Vec(0.45, 0.45, 0.47) },
    { name = "Charcoal", c = Vec(0.2, 0.2, 0.22) }, { name = "Brown", c = Vec(0.4, 0.27, 0.16) },
  },
  -- the rows, top to bottom (Kees 15 Dec 21:44: body type, then primary and secondary colour; more later)
  parts = { { key = "body", name = "Body type" }, { key = "main", name = "Primary colour" }, { key = "second", name = "Secondary colour" } },
  bodies = { { id = "male", name = "Male" }, { id = "female", name = "Female", file = "animations/Mannequin_F.fbx" } }, -- player.setBody (UAL mannequins, as CB)
  main = 1, second = 9, -- the first pick: orange shirt, dark trousers
  studio = Vec(-260, 40, -300), -- where the white studio stands (away from the town and the home room)
  camera = { back = 3.0, up = 1.1, look = 0.95, fov = 40 }, -- m in front of you, the lens
  turnStep = 30, -- degrees a rotate press turns you
  light = 6, -- the lamps' intensity
}
local L = B.lookPicker

-- Paper style (Kees 15 Dec 21:44: "the paper style ... basic construction worker style, done by hand, a little bit dirty,
-- rough around the edges"): the work order's paper, tape and Caveat pencil hand (foreman.lua), a sticky note for Accept.
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Caveat; color: #3b3a3a; }
  div { display: block; }
  #panel { display: none; position: absolute; right: 5%; top: 9%; width: 430dp; padding: 16dp 22dp 18dp 22dp;
           decorator: image(../ui/paper_order.png cover); transform: rotate(-1deg); box-shadow: #00000070 3dp 5dp 12dp 0dp; }
  .tape { position: absolute; top: -12dp; width: 70dp; height: 24dp; decorator: image(../ui/tape.png fill); }
  #tl { left: -16dp; transform: rotate(-28deg); } #tr { right: -16dp; transform: rotate(26deg); }
  .title { font-size: 36dp; font-weight: bold; border-bottom-width: 2dp; border-color: #3b3a3a; }
  .sub { font-size: 20dp; color: #5a4a30; margin-bottom: 4dp; }
  .row { margin-top: 8dp; padding: 4dp 8dp 6dp 8dp; border-width: 2dp; border-color: #00000000; }
  .row.on { border-color: #b02a1e; background-color: #b02a1e14; }
  .label { font-size: 26dp; font-weight: bold; }
  .label .now { color: #b02a1e; }
  .arrow { color: #b02a1e; font-weight: bold; }
  .sw { display: inline-block; width: 30dp; height: 30dp; margin: 3dp; border-width: 2dp; border-color: #3b3a3a80; cursor: pointer; }
  .sw.on { border-width: 4dp; border-color: #3b3a3a; }
  .opt { display: inline-block; font-size: 24dp; padding: 0dp 12dp; margin: 2dp 6dp 2dp 0dp; border-width: 2dp; border-color: #3b3a3a60; cursor: pointer; }
  .opt.on { border-color: #b02a1e; color: #b02a1e; font-weight: bold; }
  .btns { margin-top: 10dp; }
  .b { display: inline-block; font-size: 24dp; padding: 0dp 12dp; margin: 3dp 8dp 3dp 0dp; border-width: 2dp; border-color: #3b3a3a; cursor: pointer; }
  #ok { display: block; margin-top: 14dp; padding: 10dp 14dp; text-align: center; font-size: 34dp; font-weight: bold;
        decorator: image(../ui/sticky_yellow.png fill); transform: rotate(1.5deg); box-shadow: #00000060 2dp 4dp 8dp 0dp; cursor: pointer; }
  .keys { font-size: 20dp; color: #5a4a30; margin-top: 8dp; }
  /* G395 r3 (phone11 landscape: Interact, Jump and Fire lay over Accept): sideways with the touch controls (engine class
     khy-touch), the panel stands left of the button column and higher. KHY_OPTION_LOOK_PANEL=old: at the right (before). */
  .khy-landscape.khy-touch.clear #panel { right: 46vh; top: 3%; }
</style></head><body id="lookbody"><div id="panel"></div></body></rml>]])
if khy.option("look_panel") ~= "old" then ui.class(doc, "lookbody", "clear", true) end

local open, row, done, back = false, 1, nil, nil
local pick = { body = 1, main = L.main, second = L.second }
local fresh = false -- the frame it opened: the press that opened it is not read again here
local bodyShown = nil -- the body type the player has now (player.setBody)
local bodyFailed = {} -- body id -> why player.setBody said no
local had = nil -- what you had when it opened (Back puts it back)
local yaw = 0
local built = false
local function hex(c)
  local function b(v) return math.floor(math.max(0, math.min(1, v)) * 255 + 0.5) end
  return ("#%02x%02x%02x"):format(b(c.x), b(c.y), b(c.z))
end

local function apply(look)
  local body = player.body and player.body()
  if not body or not models.color then return false end
  look = look or ((open or not S.look) and pick or S.look)
  local b = L.bodies[look.body or 1]
  -- the body type changes at once (Kees 15 Dec 23:16: "I changed to female, but he never changed"): a body that can't be
  -- drawn (its file missing) is tried once, and the panel says why under the row instead of nothing happening
  if b and b.id ~= bodyShown and player.setBody and not bodyFailed[b.id] then
    -- the female body from this game's own copy first (Kees 16 Dec 00:22: still not drawn; the engine looks for
    -- Mannequin_F.fbx in the shared animations folders, not in the game's): models.load of KD's file, then player.setBody(model)
    local ok, why = false, nil
    if b.file and models.load then
      local loaded, m = pcall(models.load, b.file) -- (a missing file raises: the panel then never redrew, BUILD r2 "stays Male")
      if loaded and m then ok, why = player.setBody(m) else why = b.file .. " did not load" end
      print(("look_picker.lua: %s body from %s%s"):format(b.id, b.file, ok and "" or (" not drawn: " .. tostring(why))))
    end
    if not ok then ok, why = player.setBody(b.id) end
    print(("look_picker.lua: %s body%s"):format(b.id, ok and "" or (" not drawn: " .. tostring(why))))
    if ok then bodyShown = b.id else bodyFailed[b.id] = tostring(why) end
    body = player.body and player.body() or body -- (a new body: colour that one)
  end
  local m, t = L.colours[look.main or L.main], L.colours[look.second or L.second]
  if not (m and t) then return false end
  if pcall(models.color, body, "M_Main", m.c) then pcall(models.color, body, "M_Joints", t.c)
  else pcall(models.color, body, nil, m.c) end
  return true
end

-- The studio: a white floor, a white wall behind you and at both sides (the camera stands on the open side), lamps.
local function build()
  if built then return end
  built = true
  local at, white = L.studio, Vec(0.95, 0.95, 0.96)
  physics.box { pos = at + Vec(0, -0.1, 0), size = Vec(8, 0.2, 8), static = true, color = white }
  physics.box { pos = at + Vec(0, 2.5, -3), size = Vec(8, 5, 0.2), static = true, color = white }
  physics.box { pos = at + Vec(-3.5, 2.5, 0), size = Vec(0.2, 5, 8), static = true, color = white }
  physics.box { pos = at + Vec(3.5, 2.5, 0), size = Vec(0.2, 5, 8), static = true, color = white }
  if light and light.point then
    light.point { pos = at + Vec(0, 3.2, 2.2), color = Vec(1, 0.97, 0.92), intensity = L.light, range = 9 }
    light.point { pos = at + Vec(-2.2, 2.0, 1.5), color = Vec(0.92, 0.95, 1), intensity = L.light * 0.6, range = 7 }
    light.point { pos = at + Vec(2.2, 2.0, 1.5), color = Vec(1, 0.95, 0.9), intensity = L.light * 0.6, range = 7 }
  end
end

local function face()
  local r = math.rad(yaw)
  player.teleport(L.studio, Vec(math.sin(r), 0, math.cos(r))) -- yaw 0: facing the camera (+z)
end

local draw -- (set below: asks the Think to draw)
local function drawNow()
  local rows = {}
  for r, part in ipairs(L.parts) do
    local items, now = {}, ""
    if part.key == "body" then
      for i, b in ipairs(L.bodies) do
        items[#items + 1] = ('<div class="opt%s" id="body%d">%s</div>'):format(pick.body == i and " on" or "", i, b.name)
      end
      now = L.bodies[pick.body].name
      local why = bodyFailed[L.bodies[pick.body].id]
      if why then now = now .. ' <span style="font-size: 18dp;">(can\'t draw it: ' .. why:gsub("[<>&]", "") .. ')</span>' end
    else
      for i, c in ipairs(L.colours) do
        items[#items + 1] = ('<div class="sw%s" id="%s%d" style="background-color: %s;"></div>'):format(pick[part.key] == i and " on" or "", part.key, i, hex(c.c))
      end
      now = L.colours[pick[part.key]].name
    end
    rows[#rows + 1] = ('<div class="row%s" id="row%d"><div class="label">%s%s: <span class="now">%s</span></div>%s</div>'):format(
      row == r and " on" or "", r, row == r and '<span class="arrow">&gt; </span>' or "", part.name, now, table.concat(items))
  end
  ui.rml(doc, "panel", '<div class="tape" id="tl"></div><div class="tape" id="tr"></div>' ..
    '<div class="title">New worker: you</div><div class="sub">Pick your body and your work clothes.</div>' .. table.concat(rows) ..
    '<div class="btns"><div class="b" id="turnL">&lt; turn</div><div class="b" id="turnR">turn &gt;</div><div class="b" id="back">undo all</div></div>' ..
    '<div id="ok"><prompt action="ui.accept" label=""/> ACCEPT: off to work</div>' ..
    '<div class="keys"><prompt action="ui.up" label=""/><prompt action="ui.down" label="row"/> &nbsp; ' ..
    '<prompt action="ui.left" label=""/><prompt action="ui.right" label="change"/> &nbsp; ' ..
    '<prompt action="look.rate" label="turn"/> &nbsp; <prompt action="ui.back" label="undo"/></div>')
  for i in ipairs(L.bodies) do
    ui.onClick(doc, "body" .. i, function() row = 1; pick.body = i; pcall(apply); draw() end)
  end
  for r, part in ipairs(L.parts) do
    if part.key ~= "body" then
      for i in ipairs(L.colours) do
        ui.onClick(doc, part.key .. i, function() row = r; pick[part.key] = i; pcall(apply); draw() end)
      end
    end
  end
  ui.onClick(doc, "turnL", function() yaw = yaw - L.turnStep; face() end)
  ui.onClick(doc, "turnR", function() yaw = yaw + L.turnStep; face() end)
  ui.onClick(doc, "ok", function() shared.lookPicker.close(true) end)
  ui.onClick(doc, "back", function() shared.lookPicker.close(false) end)
end

-- The panel is only changed from this script's own Think (BUILD 16 Dec chunk E: "ui.rml: 13 is not a document this
-- script opened" at the draw: open() runs as home.lua, the caller): draw() and the show/hide only ask for it.
local dirty, wantShown, isShown = false, false, false
draw = function() dirty = true end
hook.Add("Think", "look_picker.ui", function()
  if wantShown ~= isShown then
    isShown = wantShown
    ui.show(doc, isShown)
    ui.property(doc, "panel", "display", isShown and "block" or "none")
  end
  if dirty and isShown then dirty = false; drawNow() end
end)

local function close(keep)
  if not open then return end
  open = false
  wantShown = false
  if not keep and had then pick.body, pick.main, pick.second = had.body, had.main, had.second end
  S.look = { body = pick.body, main = pick.main, second = pick.second }
  apply(S.look)
  if camera and camera.release then camera.release(0) end
  if back then player.teleport(back.pos, back.facing) end -- back in the room, where you stood
  if player.still then player.still(false) end
  shared.setPanel(false)
  if player.captureMouse then player.captureMouse(true) end
  print(("look_picker.lua: %s: %s, %s and %s"):format(keep and "accepted" or "undone", L.bodies[pick.body].id, L.colours[pick.main].name, L.colours[pick.second].name))
  hook.Run("LookPicked", S.look)
  local d = done
  done, back = nil, nil
  if d then hook.Run("LookPickerCall", d, keep) end -- (the caller's own script runs its callback: ui documents belong to a script)
end

-- open(onDone, backTo): backTo = { pos, facing } where you stand again after (the room by the wardrobe)
local function openIt(onDone, backTo)
  if khy.option("look_picker") == "off" then if onDone then onDone(true) end return false end
  if open then return true end
  build()
  open, row, done, back, yaw = true, 1, onDone, backTo, 0
  fresh = true
  pick.body = (S.look and S.look.body) or 1
  pick.main = (S.look and S.look.main) or L.main
  pick.second = (S.look and S.look.second) or L.second
  had = { body = pick.body, main = pick.main, second = pick.second }
  shared.setPanel(true)
  if player.captureMouse then player.captureMouse(false) end
  face()
  if player.still then player.still(true) end
  local C = L.camera
  -- the character a little left of the middle, the panel on the right
  if camera and camera.hold then
    camera.hold(L.studio + Vec(0.55, C.up, C.back), L.studio + Vec(0.55, C.look, 0), { blend = 0, fov = C.fov })
  end
  wantShown = true -- (a ui.open document starts hidden: the panel never showed, Kees 15 Dec 21:44)
  if player.setBodyVisible then player.setBodyVisible(true) end -- (the studio shows your body)
  local ok, err = pcall(apply)
  if not ok then print("look_picker.lua: colouring the body failed: " .. tostring(err)) end
  draw()
  print("look_picker.lua: the panel is drawn (body type, primary, secondary, ACCEPT)")
  print("look_picker.lua: the character screen is open")
  return true
end

hook.Add("Think", "look_picker", function(dt)
  if not open then return end
  -- the right stick turns you (Kees 16 Dec 00:22: "use right stick to rotate instead of LB and RB"), L.turnRate deg/s at full tilt
  local sx = input.axis and select(1, input.axis("look.rate", "raw")) or 0
  if math.abs(sx or 0) > 0.15 then yaw = yaw + sx * (L.turnRate or 160) * (dt or 0.016); face() end
  -- (LB / RB still turn a step, unprompted: in case the stick's look action is off while a panel is open)
  if input.pressed("ui.prev") then yaw = yaw - L.turnStep; face() end
  if input.pressed("ui.next") then yaw = yaw + L.turnStep; face() end
  if fresh then fresh = false; return end
  local n, parts = #L.colours, #L.parts
  local changed = false
  if input.pressed("ui.up") then row = (row - 2) % parts + 1; changed = true end
  if input.pressed("ui.down") then row = row % parts + 1; changed = true end
  local key = L.parts[row].key
  local count = key == "body" and #L.bodies or n
  if input.pressed("ui.left") then pick[key] = (pick[key] - 2) % count + 1; changed = true end
  if input.pressed("ui.right") then pick[key] = pick[key] % count + 1; changed = true end
  if changed then pcall(apply); draw() end
  -- Accept: A / Enter, and also Interact (E, pad Y) so the key that opened the wardrobe can close it too
  if input.pressed("ui.accept") or input.pressed("interact") then close(true) elseif input.pressed("ui.back") then close(false) end
end)

-- your colours on your body, put back four times a second and at once on a new body: in the first try the body stayed
-- the game's own green (Kees 15 Dec 21:44 picture) [theory: something sets it again after us]
local was, again = nil, 0
hook.Add("Think", "look_picker.keep", function(dt)
  again = again - (dt or 0.016)
  local body = player.body and player.body()
  if not body or not (S.look or open) then return end
  if body ~= was or again <= 0 or open then was = body; again = 0.25; pcall(apply) end
end)

-- A script's ui documents belong to that script: open() called from home.lua runs here, in this script, through a hook
hook.Add("LookPickerClose", "look_picker", function(keep) close(keep) end)
hook.Add("LookPickerOpen", "look_picker", function(onDone, backTo) openIt(onDone, backTo) end)
shared.lookPicker = {
  open = function(onDone, backTo) hook.Run("LookPickerOpen", onDone, backTo); return true end,
  isOpen = function() return open end, apply = apply, close = function(keep) hook.Run("LookPickerClose", keep) end,
  choose = function(r, i) row = r; pick[L.parts[r].key] = i; pcall(apply); if open then draw() end end,
}
