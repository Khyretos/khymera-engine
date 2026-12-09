-- throw_arc.lua: the line that shows where a thrown crate will go (Kees 2026-12-09: "a continuous line, kind of
-- physical, you see it will hit the wall"; the first try was a chain of squares). The path is points in the world
-- (crates.lua simulates the flight); this draws them as one connected line on screen: every point goes through
-- camera.toScreen and a thin turned box joins each pair, the ends overlapping so there is no gap (as outline.lua does
-- for the pickup outline). shared.cb.throwArc.set(points, hit) draws; set(nil) hides. hit: "wall", "ground" or nil.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
shared.cb = shared.cb or {}
local SEG = 64
local K = tune.table("throw_arc", { -- Inspector > Game settings > Throw arc
  LINE = 0.55, -- the line, in vh
  HALO = 1.3, -- the soft glow under it, vh
}, "Throw arc")

local parts = {}
for i = 0, SEG - 1 do parts[#parts + 1] = string.format('<div class="e h" id="h%d"></div>', i) end
for i = 0, SEG - 1 do parts[#parts + 1] = string.format('<div class="e l" id="l%d"></div>', i) end
parts[#parts + 1] = '<div class="e end" id="end"></div>'
local doc = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; }
  div { display: block; }
  .e { position: absolute; left: 0px; top: 0px; width: 0px; height: 0px; display: none; transform-origin: 0px 50%; }
  .l { background-color: #ffffffee; }
  .h { background-color: #ffffff30; }
  .end { transform-origin: 50% 50%; }
</style></head>
<body>]] .. table.concat(parts) .. [[</body>
</rml>]])

local last = {}
local function prop(id, name, value)
  local k = id .. name
  if last[k] ~= value then last[k] = value; ui.property(doc, id, name, value) end
end
local function place(id, p0, p1, thick)
  local dx, dy = p1[1] - p0[1], p1[2] - p0[2]
  local len = math.sqrt(dx * dx + dy * dy)
  if len < 0.02 then prop(id, "display", "none") return end
  local ux, uy = dx / len, dy / len
  prop(id, "display", "block")
  prop(id, "left", string.format("%.2fvh", p0[1] - ux * thick * 0.5))
  prop(id, "top", string.format("%.2fvh", p0[2] - uy * thick * 0.5 - thick * 0.5))
  prop(id, "width", string.format("%.2fvh", len + thick))
  prop(id, "height", string.format("%.2fvh", thick))
  prop(id, "border-radius", string.format("%.2fvh", thick * 0.5))
  prop(id, "transform", string.format("rotate(%.2fdeg)", math.deg(math.atan(dy, dx))))
end
-- the screen's width over its height from the camera (as outline.lua)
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

local wanted = nil -- {points, hit}
shared.cb.throwArc = { set = function(points, hit) wanted = points and { points = points, hit = hit } or nil end }

local shown = 0
hook.Add("Think", "cb.throwarc", function()
  local used = 0
  if wanted then
    local asp = aspect()
    local pts, step = {}, math.max(1, math.ceil(#wanted.points / SEG))
    for i = 1, #wanted.points, step do
      local x, y = camera.toScreen(wanted.points[i])
      pts[#pts + 1] = x and { x * asp * 100, y * 100 } or false
    end
    local lastP = wanted.points[#wanted.points]
    local lx, ly = camera.toScreen(lastP)
    if (#wanted.points - 1) % step ~= 0 then pts[#pts + 1] = lx and { lx * asp * 100, ly * 100 } or false end
    for i = 1, math.min(#pts - 1, SEG) do
      if pts[i] and pts[i + 1] then
        place("h" .. (i - 1), pts[i], pts[i + 1], K.HALO)
        place("l" .. (i - 1), pts[i], pts[i + 1], K.LINE)
        used = i
      end
    end
    local e = pts[#pts]
    if e then
      local c = wanted.hit == "wall" and "#ff4a3df0" or "#ffd633f0"
      prop("end", "display", "block")
      prop("end", "background-color", c)
      prop("end", "left", string.format("%.2fvh", e[1] - 1.1))
      prop("end", "top", string.format("%.2fvh", e[2] - 1.1))
      prop("end", "width", "2.2vh")
      prop("end", "height", "2.2vh")
      prop("end", "border-radius", "1.1vh")
    else
      prop("end", "display", "none")
    end
  else
    prop("end", "display", "none")
  end
  for i = used, shown - 1 do
    prop("h" .. i, "display", "none")
    prop("l" .. i, "display", "none")
  end
  shown = used
end)
print("throw_arc.lua: a connected line for the crate throw")
