-- look_picker.lua: your work clothes' colours (Kees 15 Dec: "a mini menu where you see the character in third person,
-- where you select the first colour and secondary colour, just like Chaos Buddies, and then afterwards we will expand it
-- to be an actual character customization screen"). Opened at the wardrobe (home.lua); the camera turns round to face
-- you, a small panel on the right has two rows of swatches: Main colour and Second colour.
--   pad: up/down picks the row, left/right the colour, A done (B done too); keyboard: arrows, Enter, Esc; mouse: click.
-- The colours go on the body's materials M_Main and M_Joints (the mannequin's own names, as Chaos Buddies colours its
-- bodies); a body without them is tinted whole by the main colour. Saved: S.look = { main = i, second = j }.
-- shared.lookPicker = { open(done), isOpen(), apply(), choose(row, i) (tests) }. KHY_OPTION_LOOK_PICKER=off: the
-- wardrobe dresses you without it (before). What you can edit: B.look.colours below (name, colour 0..1).
local B, S = shared.balance, shared.state
B.lookPicker = B.lookPicker or {
  colours = {
    { name = "Safety orange", c = Vec(0.95, 0.45, 0.08) }, { name = "Hi-vis yellow", c = Vec(0.92, 0.88, 0.12) },
    { name = "Work blue", c = Vec(0.14, 0.3, 0.7) }, { name = "Red", c = Vec(0.8, 0.14, 0.12) },
    { name = "Green", c = Vec(0.2, 0.62, 0.28) }, { name = "Purple", c = Vec(0.5, 0.28, 0.78) },
    { name = "White", c = Vec(0.9, 0.9, 0.88) }, { name = "Grey", c = Vec(0.45, 0.45, 0.47) },
    { name = "Charcoal", c = Vec(0.2, 0.2, 0.22) }, { name = "Brown", c = Vec(0.4, 0.27, 0.16) },
  },
  main = 1, second = 9, -- the first pick: orange overalls, dark trousers
  camera = { back = 2.6, up = 1.45, look = 1.05, side = 0.5 }, -- m: where the camera stands in front of you
}
local L = B.lookPicker

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  div { display: block; }
  #panel { display: none; position: absolute; right: 5%; top: 22%; width: 330dp; padding: 12dp 14dp; border-radius: 8dp; background-color: #141a26e8; }
  .title { font-size: 20dp; font-weight: bold; color: #ffd84a; margin-bottom: 6dp; }
  .row { margin-top: 8dp; padding: 6dp; border-radius: 6dp; }
  .row.on { background-color: #ffffff18; }
  .label { font-size: 15dp; margin-bottom: 4dp; }
  .sw { display: inline-block; width: 26dp; height: 26dp; margin: 2dp; border-radius: 4dp; border: 2dp #00000000; cursor: pointer; }
  .sw.on { border: 2dp #ffffff; }
  .keys { font-size: 13dp; color: #c8c4bc; margin-top: 10dp; }
</style></head><body><div id="panel"></div></body></rml>]])

local open, row, done = false, 1, nil
local pick = { main = L.main, second = L.second }
local function hex(c)
  local function b(v) return math.floor(math.max(0, math.min(1, v)) * 255 + 0.5) end
  return ("#%02x%02x%02x"):format(b(c.x), b(c.y), b(c.z))
end

local function apply()
  local body = player.body and player.body()
  if not body or not models.color then return false end
  local look = (open or not S.look) and pick or S.look
  local m, t = L.colours[look.main or L.main], L.colours[look.second or L.second]
  if not (m and t) then return false end
  if pcall(models.color, body, "M_Main", m.c) then pcall(models.color, body, "M_Joints", t.c)
  else pcall(models.color, body, nil, m.c) end
  return true
end

local function draw()
  local function swatches(key, r)
    local out = {}
    for i, c in ipairs(L.colours) do
      out[#out + 1] = ('<div class="sw%s" id="%s%d" style="background-color: %s;"></div>'):format(pick[key] == i and " on" or "", key, i, hex(c.c))
    end
    return ('<div class="row%s"><div class="label">%s: %s</div>%s</div>'):format(row == r and " on" or "",
      r == 1 and "Main colour" or "Second colour", L.colours[pick[key]].name, table.concat(out))
  end
  ui.rml(doc, "panel", '<div class="title">Your work clothes</div>' .. swatches("main", 1) .. swatches("second", 2) ..
    '<div class="keys"><prompt action="ui.up" label=""/><prompt action="ui.down" label="Row"/> &nbsp; ' ..
    '<prompt action="ui.left" label=""/><prompt action="ui.right" label="Colour"/> &nbsp; <prompt action="ui.accept" label="Done"/></div>')
  for i in ipairs(L.colours) do
    ui.onClick(doc, "main" .. i, function() row = 1; pick.main = i; apply(); draw() end)
    ui.onClick(doc, "second" .. i, function() row = 2; pick.second = i; apply(); draw() end)
  end
end

local function close()
  open = false
  ui.property(doc, "panel", "display", "none")
  shared.setPanel(false)
  if player.captureMouse then player.captureMouse(true) end
  if camera and camera.release then camera.release() end
  S.look = { main = pick.main, second = pick.second }
  print(("look_picker.lua: your colours: %s and %s"):format(L.colours[pick.main].name, L.colours[pick.second].name))
  hook.Run("LookPicked", S.look)
  local d = done
  done = nil
  if d then d() end
end

local function openIt(onDone)
  if khy.option("look_picker") == "off" then if onDone then onDone() end return false end
  if open then return true end
  open, row, done = true, 1, onDone
  pick.main = (S.look and S.look.main) or L.main
  pick.second = (S.look and S.look.second) or L.second
  shared.setPanel(true)
  if player.captureMouse then player.captureMouse(false) end
  -- third person: the camera in front of you, a little to the side, so the panel on the right leaves you in view
  local p, f = player.position(), player.facing and player.facing() or Vec(0, 0, 1)
  local right = Vec(-f.z, 0, f.x)
  local C = L.camera
  if camera and camera.hold then
    camera.hold(p + f * C.back + right * C.side + Vec(0, C.up, 0), p + Vec(0, C.look, 0) + right * C.side, { blend = 0.4 })
  end
  ui.property(doc, "panel", "display", "block")
  apply()
  draw()
  print("look_picker.lua: open")
  return true
end

hook.Add("Think", "look_picker", function()
  if not open then return end
  local n = #L.colours
  local key = row == 1 and "main" or "second"
  local changed = false
  if input.pressed("ui.up") or input.pressed("ui.down") then row = 3 - row; changed = true end
  key = row == 1 and "main" or "second"
  if input.pressed("ui.left") then pick[key] = (pick[key] - 2) % n + 1; changed = true end
  if input.pressed("ui.right") then pick[key] = pick[key] % n + 1; changed = true end
  if changed then apply(); draw() end
  if input.pressed("ui.accept") or input.pressed("ui.back") then close() end
end)

-- your colours on your body whenever it is (re)made (a new body id)
local was = nil
hook.Add("Think", "look_picker.keep", function()
  local body = player.body and player.body()
  if body and body ~= was and S.look then was = body; apply() end
end)

shared.lookPicker = {
  open = openIt, isOpen = function() return open end, apply = apply,
  choose = function(r, i) row = r; pick[r == 1 and "main" or "second"] = i; apply(); if open then draw() end end,
  close = function() if open then close() end end,
}
