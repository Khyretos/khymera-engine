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
  parts = { { key = "main", name = "Shirt" }, { key = "second", name = "Trousers and joints" } },
  main = 1, second = 9, -- the first pick: orange shirt, dark trousers
  studio = Vec(-260, 40, -300), -- where the white studio stands (away from the town and the home room)
  camera = { back = 3.0, up = 1.1, look = 0.95, fov = 40 }, -- m in front of you, the lens
  turnStep = 30, -- degrees a rotate press turns you
  light = 6, -- the lamps' intensity
}
local L = B.lookPicker

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #1c1c22; }
  div { display: block; }
  #panel { display: none; position: absolute; right: 4%; top: 14%; width: 360dp; padding: 14dp 16dp; border-radius: 8dp; background-color: #ffffffee; border: 1dp #d4d4dc; }
  .title { font-size: 22dp; font-weight: bold; color: #e07a1f; margin-bottom: 4dp; }
  .row { margin-top: 8dp; padding: 6dp 8dp; border-radius: 6dp; border: 2dp #00000000; }
  .row.on { border: 2dp #e07a1f; background-color: #e07a1f18; }
  .label { font-size: 15dp; margin-bottom: 4dp; }
  .sw { display: inline-block; width: 26dp; height: 26dp; margin: 2dp; border-radius: 4dp; border: 2dp #00000022; cursor: pointer; }
  .sw.on { border: 3dp #1c1c22; }
  .btns { margin-top: 12dp; }
  .b { display: inline-block; padding: 6dp 12dp; margin: 3dp 4dp 3dp 0; border-radius: 5dp; background-color: #1c1c22; color: #ffffff; font-size: 15dp; cursor: pointer; }
  .b.ok { background-color: #e07a1f; }
  .keys { font-size: 13dp; color: #55555f; margin-top: 10dp; }
</style></head><body><div id="panel"></div></body></rml>]])

local open, row, done, back = false, 1, nil, nil
local pick = { main = L.main, second = L.second }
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

local function draw()
  local rows = {}
  for r, part in ipairs(L.parts) do
    local sw = {}
    for i, c in ipairs(L.colours) do
      sw[#sw + 1] = ('<div class="sw%s" id="%s%d" style="background-color: %s;"></div>'):format(pick[part.key] == i and " on" or "", part.key, i, hex(c.c))
    end
    rows[#rows + 1] = ('<div class="row%s" id="row%d"><div class="label">%s: %s</div>%s</div>'):format(row == r and " on" or "", r,
      part.name, L.colours[pick[part.key]].name, table.concat(sw))
  end
  ui.rml(doc, "panel", '<div class="title">Your work clothes</div>' .. table.concat(rows) ..
    '<div class="btns"><div class="b" id="turnL">&lt; Turn</div><div class="b" id="turnR">Turn &gt;</div></div>' ..
    '<div class="btns"><div class="b ok" id="ok">Done</div><div class="b" id="back">Back</div></div>' ..
    '<div class="keys"><prompt action="ui.up" label=""/><prompt action="ui.down" label="Part"/> &nbsp; ' ..
    '<prompt action="ui.left" label=""/><prompt action="ui.right" label="Colour"/><br/>' ..
    '<prompt action="ui.prev" label=""/><prompt action="ui.next" label="Turn"/> &nbsp; ' ..
    '<prompt action="ui.accept" label="Done"/> &nbsp; <prompt action="ui.back" label="Back"/></div>')
  for r, part in ipairs(L.parts) do
    for i in ipairs(L.colours) do
      ui.onClick(doc, part.key .. i, function() row = r; pick[part.key] = i; apply(); draw() end)
    end
  end
  ui.onClick(doc, "turnL", function() yaw = yaw - L.turnStep; face() end)
  ui.onClick(doc, "turnR", function() yaw = yaw + L.turnStep; face() end)
  ui.onClick(doc, "ok", function() shared.lookPicker.close(true) end)
  ui.onClick(doc, "back", function() shared.lookPicker.close(false) end)
end

local function close(keep)
  if not open then return end
  open = false
  ui.property(doc, "panel", "display", "none")
  if not keep and had then pick.main, pick.second = had.main, had.second end
  S.look = { main = pick.main, second = pick.second }
  apply(S.look)
  if camera and camera.release then camera.release(0) end
  if back then player.teleport(back.pos, back.facing) end -- back in the room, where you stood
  if player.still then player.still(false) end
  shared.setPanel(false)
  if player.captureMouse then player.captureMouse(true) end
  print(("look_picker.lua: %s: %s and %s"):format(keep and "done" or "back", L.colours[pick.main].name, L.colours[pick.second].name))
  hook.Run("LookPicked", S.look)
  local d = done
  done, back = nil, nil
  if d then d(keep) end
end

-- open(onDone, backTo): backTo = { pos, facing } where you stand again after (the room by the wardrobe)
local function openIt(onDone, backTo)
  if khy.option("look_picker") == "off" then if onDone then onDone(true) end return false end
  if open then return true end
  build()
  open, row, done, back, yaw = true, 1, onDone, backTo, 0
  pick.main = (S.look and S.look.main) or L.main
  pick.second = (S.look and S.look.second) or L.second
  had = { main = pick.main, second = pick.second }
  shared.setPanel(true)
  if player.captureMouse then player.captureMouse(false) end
  face()
  if player.still then player.still(true) end
  local C = L.camera
  -- the character a little left of the middle, the panel on the right
  if camera and camera.hold then
    camera.hold(L.studio + Vec(0.55, C.up, C.back), L.studio + Vec(0.55, C.look, 0), { blend = 0, fov = C.fov })
  end
  ui.property(doc, "panel", "display", "block")
  apply()
  draw()
  print("look_picker.lua: the character screen is open")
  return true
end

hook.Add("Think", "look_picker", function()
  if not open then return end
  local n, parts = #L.colours, #L.parts
  local changed = false
  if input.pressed("ui.up") then row = (row - 2) % parts + 1; changed = true end
  if input.pressed("ui.down") then row = row % parts + 1; changed = true end
  local key = L.parts[row].key
  if input.pressed("ui.left") then pick[key] = (pick[key] - 2) % n + 1; changed = true end
  if input.pressed("ui.right") then pick[key] = pick[key] % n + 1; changed = true end
  if input.pressed("ui.prev") then yaw = yaw - L.turnStep; face() end
  if input.pressed("ui.next") then yaw = yaw + L.turnStep; face() end
  if changed then apply(); draw() end
  if input.pressed("ui.accept") then close(true) elseif input.pressed("ui.back") then close(false) end
end)

-- your colours on your body whenever it is (re)made (a new body id)
local was = nil
hook.Add("Think", "look_picker.keep", function()
  local body = player.body and player.body()
  if body and body ~= was and S.look then was = body; apply() end
end)

shared.lookPicker = {
  open = openIt, isOpen = function() return open end, apply = apply, close = close,
  choose = function(r, i) row = r; pick[L.parts[r].key] = i; apply(); if open then draw() end end,
}
