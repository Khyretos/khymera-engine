-- throw_arc.lua: the line that shows where a thrown crate will go (Kees 2026-12-09: "a continuous line, kind of
-- physical, you see it will hit the wall"; the first try was a chain of squares). The path is points in the world
-- (crates.lua simulates the flight); this draws them as one connected line on screen: every point goes through
-- camera.toScreen and a thin turned box joins each pair, the ends overlapping so there is no gap (as outline.lua does
-- for the pickup outline). shared.cb.throwArc.set(points, hit, n) draws player n's arc (default 1); set(nil, nil, n)
-- hides it. hit: "wall", "ground" or nil. G744 (Kees 2026-12-13, 4 players: "it shows the aiming widget as if it is at
-- single player view, notice it going out of the middle"): in split screen each arc goes through its own player's
-- camera (camera.toScreen(pos, n)) and is cut to that player's part of the window.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
shared.cb = shared.cb or {}
local SEG = 64
local K = tune.table("throw_arc", { -- Inspector > Game settings > Throw arc
  LINE = 0.55, -- the line, in vh
  HALO = 1.3, -- the soft glow under it, vh
}, "Throw arc")

local MAXP = 4
local parts = {}
for n = 1, MAXP do
  for i = 0, SEG - 1 do parts[#parts + 1] = string.format('<div class="e h" id="h%d_%d"></div>', n, i) end
  for i = 0, SEG - 1 do parts[#parts + 1] = string.format('<div class="e l" id="l%d_%d"></div>', n, i) end
  parts[#parts + 1] = string.format('<div class="e end" id="end%d"></div>', n)
end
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
-- player n's part of the window (0..1, top left): the whole window with one view
local function viewOf(n)
  local count = players and players.count and players.count() or 1
  if count <= 1 or not players.view then return 0, 0, 1, 1, count end
  local x, y, w, h = players.view(n)
  return x or 0, y or 0, w or 0, h or 0, count
end

local wanted = {} -- [n] = {points, hit}
shared.cb.throwArc = { set = function(points, hit, n)
  n = math.floor(tonumber(n) or 1)
  if n < 1 or n > MAXP then return end
  wanted[n] = points and { points = points, hit = hit } or nil
end }

local shown = {}
local function drawOne(n, asp)
  local w = wanted[n]
  local used = 0
  local vx, vy, vw, vh, count = viewOf(n)
  if w and vw > 0 and vh > 0 and (n == 1 or count > 1) then
    -- a point counts only inside its player's part of the window (a little margin), else that piece of the line goes
    local function at(p)
      local x, y = camera.toScreen(p, n)
      if not x or x < vx - 0.002 or x > vx + vw + 0.002 or y < vy - 0.002 or y > vy + vh + 0.002 then return false end
      return { x * asp * 100, y * 100 }
    end
    local pts, step = {}, math.max(1, math.ceil(#w.points / SEG))
    for i = 1, #w.points, step do pts[#pts + 1] = at(w.points[i]) end
    if (#w.points - 1) % step ~= 0 then pts[#pts + 1] = at(w.points[#w.points]) end
    for i = 1, math.min(#pts - 1, SEG) do
      if pts[i] and pts[i + 1] then
        place("h" .. n .. "_" .. (i - 1), pts[i], pts[i + 1], K.HALO)
        place("l" .. n .. "_" .. (i - 1), pts[i], pts[i + 1], K.LINE)
        used = i
      end
    end
    local e = pts[#pts]
    local id = "end" .. n
    if e then
      local c = w.hit == "wall" and "#ff4a3df0" or "#ffd633f0"
      -- the end dot shrinks with the view (a quarter's dot is half the size of the whole window's)
      local d = 2.2 * math.max(0.5, math.min(vw, vh) ^ 0.5)
      prop(id, "display", "block")
      prop(id, "background-color", c)
      prop(id, "left", string.format("%.2fvh", e[1] - d * 0.5))
      prop(id, "top", string.format("%.2fvh", e[2] - d * 0.5))
      prop(id, "width", string.format("%.2fvh", d))
      prop(id, "height", string.format("%.2fvh", d))
      prop(id, "border-radius", string.format("%.2fvh", d * 0.5))
    else
      prop(id, "display", "none")
    end
  else
    prop("end" .. n, "display", "none")
  end
  for i = used, (shown[n] or 0) - 1 do
    prop("h" .. n .. "_" .. i, "display", "none")
    prop("l" .. n .. "_" .. i, "display", "none")
  end
  shown[n] = used
end

hook.Add("Think", "cb.throwarc", function()
  local asp = next(wanted) and aspect() or 16 / 9
  for n = 1, MAXP do drawOne(n, asp) end
end)
print("throw_arc.lua: a connected line for the crate throw, one per player in split screen")
