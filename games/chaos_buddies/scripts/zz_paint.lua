-- zz_paint.lua: KHY_OPTION_PROOF=paint, the vehicle-paint run (G448: one vehicle in its own main, secondary and
-- tertiary colour and a door decal, from Lua). Not part of the game: it only runs with that option. Needs
-- models/pickup_paint_standin.obj (a box stand-in pickup whose materials are named Paint, Paint.bed, Paint2, Paint3
-- and Decal).
--
--   KHY_OPTION_PAINT  a (orange, dark grey, white, a decal), b (blue, white, yellow, no decal) or none (its own)
--   KHY_OPTION_DECAL  the decal picture for set a (a file in the game's folder or the packs, or a full path)
--
--    0.5 s  the pickup on the field in front of the red base, side on to the camera; painted with the set
--    1.5 s  logs what vehicle.paint reads back (the slots and each colour)
--    4.0 s  done ("proof paint: done")
--
--   KHY_OPTION_PROOF=paint_editor with KHY_EDITOR=1: the editor shot instead. The pickup model is put down beside the
--   red gate, picked and painted with editor.paint (Surfaces > Paint, every copy), so the Inspector shows the Paint
--   block; nothing is saved.
local mode = khy.option and khy.option("proof")
if mode ~= "paint" and mode ~= "paint_editor" then return end

local base = shared.cb and shared.cb.bases and shared.cb.bases.red
if not base then
  print("zz_paint.lua: the paint run needs the red base")
  return
end
local set = khy.option("paint") or "a"
local SETS = {
  a = { main = Vec(0.95, 0.42, 0.05), secondary = Vec(0.12, 0.12, 0.14), tertiary = Vec(0.92, 0.92, 0.9),
        decal = khy.option("decal") },
  b = { main = Vec(0.1, 0.3, 0.85), secondary = Vec(0.92, 0.92, 0.9), tertiary = Vec(0.95, 0.8, 0.1), decal = false },
}
local out = base.gate.out
local gate = Vec(base.gate.pos.x, 0, base.gate.pos.z)
local start0 = gate + out * 14
local yawOut = math.deg(math.atan(out.x, out.z))

local function groundUnder(p)
  local hit = physics.raycast(Vec(p.x, 40, p.z), Vec(0, -1, 0), 80)
  return hit and hit.pos and hit.pos.y or 0
end
local function fmt(c)
  if not c then return "its own" end
  return string.format("%.2f %.2f %.2f", c.x or c[1], c.y or c[2], c.z or c[3])
end

local id
local function shot()
  local st = id and vehicle.state(id)
  if not st then return end
  local r = math.rad(st.yaw or 0)
  local left = Vec(-math.cos(r), 0, math.sin(r)) -- the +x side of the model (its left door, the decal reads there)
  local fwd = Vec(math.sin(r), 0, math.cos(r))
  camera.hold(st.pos + left * 6.5 + fwd * 2.5 + Vec(0, 2.2, 0), st.pos + Vec(0, 1.0, 0), { blend = 0 })
end

if mode == "paint_editor" then
  -- the editor shot: a plain copy of the model (not a vehicle), picked and painted as Surfaces > Paint does
  local tries = 0
  hook.Add("Think", "cb.paint.editor", function()
    tries = tries + 1
    if tries < 30 or not editor or not editor.select then return end
    hook.Remove("Think", "cb.paint.editor")
    local model, why = models.load("models/pickup_paint_standin.obj")
    if not model then print("zz_paint.lua: no model: " .. tostring(why)) return end
    local p = start0
    local inst = models.spawn(model, { pos = Vec(p.x, groundUnder(p), p.z), yaw = yawOut + tonumber(khy.option("editor_yaw") or "0") })
    editor.select(inst)
    local paint = SETS[set] or {}
    local ok, err = editor.paint({ main = paint.main, secondary = paint.secondary, tertiary = paint.tertiary,
      decal = paint.decal or nil }, true)
    editor.run("scene.frame")
    print("proof paint: editor " .. (ok and "painted set " .. set or ("refused: " .. tostring(err))))
  end)
  return
end

local steps, nextStep = {}, 1
local function at(t, what, fn) steps[#steps + 1] = { t = t, what = what, fn = fn } end

at(0.5, "pickup out", function()
  local p = start0
  local why
  id, why = vehicle.spawn("models/pickup_paint_standin.obj", Vec(p.x, groundUnder(p) + 0.5, p.z), { yaw = yawOut, mass = 1800 })
  if not id then
    print("zz_paint.lua: no pickup: " .. tostring(why))
    return
  end
  if SETS[set] then
    local ok, got = pcall(vehicle.paint, id, SETS[set])
    print("proof paint: set " .. set .. (ok and " painted" or (" refused: " .. tostring(got))))
  else
    print("proof paint: set none (its own)")
  end
end)
at(1.5, "read back", function()
  if not id then return end
  local p = vehicle.paint(id)
  print(string.format("proof paint: slots {%s} main %s secondary %s tertiary %s decal %s", table.concat(p.slots, ", "),
    fmt(p.main), fmt(p.secondary), fmt(p.tertiary), p.decal or "its own"))
end)

table.sort(steps, function(a, b) return a.t < b.t end)
local start = khy.time()
hook.Add("Tick", "cb.paint", function()
  if not start then return end
  local now = khy.time() - start
  while steps[nextStep] and now >= steps[nextStep].t do
    local s = steps[nextStep]
    s.fn()
    if s.what then print(string.format("proof paint: %.1f s %s", now, s.what)) end
    nextStep = nextStep + 1
  end
  if not id then return end
  shot()
  if not steps[nextStep] and now >= 4.0 then
    print("proof paint: done")
    start = nil
  end
end)
print("zz_paint.lua: vehicle-paint run, set " .. set)
