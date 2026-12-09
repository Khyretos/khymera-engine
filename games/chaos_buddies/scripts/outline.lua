-- outline.lua: a thin white outline round the thing E would use (Kees 2026-11-27: "just a white
-- outline of the shape/object"), as the engine's interaction outline looks (InteractionModule:
-- the screen outline of the thing's box, a white line with a faint halo). This game has no
-- InteractionModule in its C++, so the scripts draw it: the 8 corners of the thing's box go
-- through camera.toScreen, their outer edge (convex hull) is drawn with thin turned boxes.
--
--   shared.cb.outline.set(key, centre, half, yawDeg)   outline this box (key: "crate", "item", ...)
--   shared.cb.outline.set(key, nil)                    no outline for that key
-- When several keys have a box, the nearest to player 1 wins: one outline at a time.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}

local EDGES = 8         -- a box's outline has at most 6 sides
local K = tune.table("outline", { -- Inspector > Game settings > Outline (Kees 2026-12-06 editor-first)
  LINE = 0.22, -- the line, in vh (about 2.4 px at 1080p)
  HALO = 0.75, -- the soft halo under it, vh
  PAD = 0.03, -- metres between the thing and its outline
}, "Outline")
local COLOR, GLOW = "#fffffff2", "#ffffff38"

local parts = {}
for i = 0, EDGES - 1 do
  parts[#parts + 1] = string.format('<div class="e h" id="h%d"></div>', i)
end
for i = 0, EDGES - 1 do
  parts[#parts + 1] = string.format('<div class="e l" id="l%d"></div>', i)
end
local doc = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; }
  div { display: block; }
  .e { position: absolute; left: 0px; top: 0px; width: 0px; height: 0px; display: none; transform-origin: 0px 50%; }
  .l { background-color: ]] .. COLOR .. [[; }
  .h { background-color: ]] .. GLOW .. [[; }
</style></head>
<body>]] .. table.concat(parts) .. [[</body>
</rml>]])

local boxes = {}        -- key -> { centre, half, yaw }
local set = {}
-- info (optional) is what the pickup callout says: { name = "Build crate", action = "Break", input = "cb_slap", condition = 0..1 }
set.set = function(key, centre, half, yaw, info)
  if centre then
    local b = { centre = centre, half = half, yaw = yaw or 0 }
    for k, v in pairs(info or {}) do b[k] = v end
    boxes[key] = b
  else
    boxes[key] = nil
  end
end
shared.cb.outline = set

-- the screen's width over its height, from the camera itself (a step right and a step up from the
-- view's middle land the same number of pixels away)
local function aspect()
  local eye, f = camera.position(), camera.forward()
  local r = Vec(-f.z, 0, f.x)
  local rl = r:length()
  if rl < 1e-3 then return 16 / 9 end
  r = r * (1 / rl)
  local u = Vec(r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x)
  local mid = eye + f
  local cx, cy = camera.toScreen(mid)
  local rx = camera.toScreen(mid + r * 0.05)
  local _, uy = camera.toScreen(mid + u * 0.05)
  if not (cx and rx and uy) then return 16 / 9 end
  local dx, dy = math.abs(rx - cx), math.abs(uy - cy)
  if dx < 1e-6 then return 16 / 9 end
  return dy / dx
end

-- the convex hull of points (monotone chain), anticlockwise
local function hull(pts)
  table.sort(pts, function(a, b) return a[1] < b[1] or (a[1] == b[1] and a[2] < b[2]) end)
  local function cross(o, a, b) return (a[1] - o[1]) * (b[2] - o[2]) - (a[2] - o[2]) * (b[1] - o[1]) end
  local lower, upper = {}, {}
  for _, p in ipairs(pts) do
    while #lower >= 2 and cross(lower[#lower - 1], lower[#lower], p) <= 0 do table.remove(lower) end
    lower[#lower + 1] = p
  end
  for i = #pts, 1, -1 do
    local p = pts[i]
    while #upper >= 2 and cross(upper[#upper - 1], upper[#upper], p) <= 0 do table.remove(upper) end
    upper[#upper + 1] = p
  end
  table.remove(lower); table.remove(upper)
  for _, p in ipairs(upper) do lower[#lower + 1] = p end
  return lower
end

-- the box's outline on screen, in vh (x across, y down), or nil when part of it is behind the camera
local function screenHull(b, asp)
  local pts = {}
  local r = math.rad(b.yaw)
  local cs, sn = math.cos(r), math.sin(r)
  local hx, hy, hz = b.half.x + K.PAD, b.half.y + K.PAD, b.half.z + K.PAD
  for _, sx in ipairs({ -1, 1 }) do
    for _, sy in ipairs({ -1, 1 }) do
      for _, sz in ipairs({ -1, 1 }) do
        local lx, lz = sx * hx, sz * hz
        local p = b.centre + Vec(lx * cs + lz * sn, sy * hy, -lx * sn + lz * cs)
        local x, y = camera.toScreen(p)
        if not x then return nil end
        pts[#pts + 1] = { x * asp * 100, y * 100 }
      end
    end
  end
  local h = hull(pts)
  if #h < 3 or #h > EDGES then return nil end
  return h
end

local last = {}
local function prop(id, name, value)
  local k = id .. name
  if last[k] ~= value then last[k] = value; ui.property(doc, id, name, value) end
end
local function place(id, p0, p1, thick)
  local dx, dy = p1[1] - p0[1], p1[2] - p0[2]
  local len = math.sqrt(dx * dx + dy * dy)
  if len < 0.05 then prop(id, "display", "none") return end
  local ux, uy = dx / len, dy / len
  local sx, sy = p0[1] - ux * thick * 0.5, p0[2] - uy * thick * 0.5 -- the ends overlap: closed corners
  prop(id, "display", "block")
  prop(id, "left", string.format("%.2fvh", sx))
  prop(id, "top", string.format("%.2fvh", sy - thick * 0.5))
  prop(id, "width", string.format("%.2fvh", len + thick))
  prop(id, "height", string.format("%.2fvh", thick))
  prop(id, "border-radius", string.format("%.2fvh", thick * 0.5))
  prop(id, "transform", string.format("rotate(%.2fdeg)", math.deg(math.atan(dy, dx))))
end

-- What is outlined: the thing whose "E ..." prompt shows now. button.near() is the button the engine
-- shows the prompt for; the script that placed it put its shape in shared.cb.outlineShapes[button]
-- (door.lua, items.lua: computer and items, crates.lua). Without a button in reach, set() boxes are
-- used (nearest first), for things that have no button.
shared.cb.outlineShapes = shared.cb.outlineShapes or {}
local function focused()
  local p1 = shared.cb.people and shared.cb.people.p1
  if not (p1 and p1.playing()) or shared.cb.over then return nil end
  local id = button and button.near and button.near()
  if id then
    local shape = shared.cb.outlineShapes[id]
    if not shape then return nil end
    local centre, half, yaw, name, action, condition, input = shape()
    return centre and { centre = centre, half = half, yaw = yaw or 0, name = name, action = action, condition = condition, input = input } or nil
  end
  local best, bestD = nil, math.huge
  local here = p1.pos()
  for _, b in pairs(boxes) do
    local d = (b.centre - here):length()
    if d < bestD then best, bestD = b, d end
  end
  return best
end

-- The pickup callout (engine CalloutModule, Kees 2026-11-30): a dot on the middle of the thing, a thin line to a
-- label beside the crosshair with its name, condition and "E  PICK UP". It replaces the white outline whenever the
-- game has the module; with no module (callout.show answers nil) the outline below is drawn as before.
-- In split screen player 1's view is the left half, the crosshair the middle of it.
local function callOut(best)
  if not (callout and callout.show) then return false end
  if not best then callout.hide("cb") return true end
  local split = shared.cb.count and shared.cb.count() > 1
  local ok = callout.show("cb", {
    pos = best.centre, name = best.name or "Item", condition = best.condition, label = best.action or "Use", input = best.input or "interact",
    viewMax = split and Vec(0.5, 1, 0) or nil, -- (cross is measured across that view: its middle is the default)
  })
  return ok == true
end

hook.Add("Think", "cb.outline", function()
  local best = focused()
  if callOut(best) then best = nil end
  local h = best and screenHull(best, aspect()) or nil
  local n = h and #h or 0
  for i = 0, EDGES - 1 do
    if i < n then
      local a, b = h[i + 1], h[(i + 1) % n + 1]
      place("h" .. i, a, b, K.HALO)
      place("l" .. i, a, b, K.LINE)
    else
      prop("h" .. i, "display", "none")
      prop("l" .. i, "display", "none")
    end
  end
end)
