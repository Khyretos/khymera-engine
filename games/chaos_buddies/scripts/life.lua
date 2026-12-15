-- life.lua: a few things that fall and move, so the scene feels alive (Kees: "let a few things fall
-- and move in the scene").
--   * a team flag on a pole in each base, waving in the wind
--   * a small flock of birds circling over the arena, flapping (models/bird.obj, our own)
--   * leaves drifting down under the trees by the field (the engine's "leaves" effect)
--   * now and then an apple drops from a tree in the field's corners, bounces and rolls (a real body)
--   * a dust devil wandering round the meadow outside the field
-- None of it touches the game's rules.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local TEAM = { red = Vec(0.85, 0.22, 0.2), blue = Vec(0.2, 0.4, 0.9) }
if shared.cb and shared.cb.teamColour then for team in pairs(TEAM) do TEAM[team] = (shared.cb.teamColour(team)) end end

-- Flags ---------------------------------------------------------------------------------------------
-- 10 m: well over the 4.5 m wall and the two-floor warehouse (Kees 2026-11-28: "barely hanging over the wall")
local POLE_H, FLAG_W, FLAG_H = 10.0, 2.2, 1.3
local flags = {}
for team, colour in pairs(TEAM) do
  local s = team == "red" and 1 or -1
  local base = Vec(-21.0 * s, 0, 12.3 * s)          -- the yard's corner by the gate (red's -21, 12.3)
  physics.box { pos = base + Vec(0, POLE_H / 2, 0), size = Vec(0.14, POLE_H, 0.14), color = Vec(0.75, 0.76, 0.78), static = true }
  physics.box { pos = base + Vec(0, POLE_H + 0.06, 0), size = Vec(0.18, 0.12, 0.18), color = Vec(0.9, 0.8, 0.3), static = true }
  local id = physics.box { pos = base + Vec(FLAG_W / 2, POLE_H - FLAG_H / 2, 0), size = Vec(FLAG_W, FLAG_H, 0.03),
    color = colour, static = true }
  flags[#flags + 1] = { id = id, base = base, phase = s > 0 and 0 or 1.7 }
end

-- Birds ---------------------------------------------------------------------------------------------
local birdModel = models.load("models/bird.obj")
local birds = {}
-- (Kees 15 Dec 23:36: KD's pigeons fly here now, birds.lua; these far-off V birds only without them)
if birdModel and not (shared.cb and shared.cb.pigeons) then
  for i = 1, 7 do
    birds[i] = { inst = models.spawn(birdModel, { pos = Vec(0, 30, 0), scale = 2.2, group = "Life/Birds" }),
      radius = 34 + (i % 3) * 7, height = 26 + (i % 4) * 2.5, speed = 0.16 + (i % 2) * 0.03, angle = i * 0.55,
      flap = i * 1.3 }
  end
end

-- Leaves under the trees by the field ---------------------------------------------------------------
local leaves = {}
local function startLeaves()
  local trees = (shared.cb and shared.cb.nearTrees) or {}
  table.sort(trees, function(a, b) return a:length() < b:length() end) -- the nearest to the arena first
  for i = 1, math.min(8, #trees) do
    local t = trees[i]
    local ok, f = pcall(fx.start, "leaves", Vec(t.x, 6, t.z))
    if ok and f then leaves[#leaves + 1] = f end
  end
end

-- Apples falling from the trees in the field's corners ----------------------------------------------
local CORNERS = { Vec(-54, 0, -34), Vec(-54, 0, 33), Vec(-4, 0, -33), Vec(54, 0, 34), Vec(54, 0, -33), Vec(4, 0, 33) }
local apples = {}
local APPLE_R = 0.09
-- An apple isn't a ball: on the ground it stops in a moment. A ball body rolls on and on (BUILD's PC
-- check 2026-11-30: 4 of 5 still creeping after 19 s), so once it has landed and slowed it is laid
-- down where it is as a fixed one.
local function settleApples()
  local now = khy.time()
  for _, a in ipairs(apples) do
    if not a.still and now - a.born > 1.5 and physics.valid(a.id) then
      local v = physics.velocity(a.id)
      if v and v:length() < 0.35 then
        local at = physics.position(a.id)
        physics.remove(a.id)
        a.id = physics.sphere { pos = at, radius = APPLE_R, static = true, color = a.color }
        a.still = true
      end
    end
  end
end
local function dropApple()
  local t = CORNERS[math.random(#CORNERS)]
  local a = math.random() * math.pi * 2
  local r = 0.8 + math.random() * 1.6
  local pos = Vec(t.x + math.cos(a) * r, 4.5 + math.random() * 1.5, t.z + math.sin(a) * r)
  local red = math.random() < 0.6
  local color = red and Vec(0.78, 0.14, 0.1) or Vec(0.5, 0.7, 0.15)
  local id = physics.sphere { pos = pos, radius = APPLE_R, density = 700, bounce = 0.35, friction = 0.7, color = color,
    velocity = Vec(math.random() - 0.5, 0, math.random() - 0.5) }
  apples[#apples + 1] = { id = id, born = khy.time(), color = color }
  if #apples > 14 then physics.remove(table.remove(apples, 1).id) end
end

-- A dust devil wandering round the meadow -----------------------------------------------------------
local devil, devilAngle = nil, 0

local t0, checked = nil, false
hook.Add("Init", "life.start", function()
  startLeaves()
  local ok, f = pcall(fx.start, "dust_devil", Vec(0, 0, 58))
  if ok then devil = f end
  for _ = 1, 3 do dropApple() end
  t0 = khy.time()
  if birds[1] then
    local p = models.position(birds[1].inst)
    print(string.format("life: %d birds, %d flags, %d leaf falls, dust devil %s; bird 1 at %.1f %.1f %.1f",
      #birds, #flags, #leaves, devil and "on" or "off", p.x, p.y, p.z))
  end
end)

timer.Create("life.apples", 7, 0, dropApple)

hook.Add("Think", "life.move", function(dt)
  local now = khy.time()
  settleApples()
  -- flags: a gentle wave about the pole, a little flutter
  for _, f in ipairs(flags) do
    local yaw = 15 * math.sin(now * 0.9 + f.phase) + 6 * math.sin(now * 3.1 + f.phase)
    local r = math.rad(yaw)
    local dir = Vec(math.cos(r), 0, -math.sin(r))
    local roll = 4 * math.sin(now * 4.3 + f.phase)
    physics.setPosition(f.id, f.base + Vec(0, POLE_H - FLAG_H / 2, 0) + dir * (FLAG_W / 2), Vec(0, yaw, roll))
  end
  -- birds: wide circles, bobbing, wings beating in bursts with glides between
  for _, b in ipairs(birds) do
    b.angle = b.angle + b.speed * dt
    local pos = Vec(math.cos(b.angle) * b.radius, b.height + math.sin(now * 0.7 + b.flap) * 1.5, math.sin(b.angle) * b.radius)
    local fwd = Vec(-math.sin(b.angle), 0, math.cos(b.angle))
    local yaw = math.deg(math.atan(fwd.x, fwd.z))
    local beat = math.sin(now * 0.5 + b.flap) > -0.2 and math.sin(now * 11 + b.flap) or 0.35
    models.move(b.inst, pos, yaw, Vec(2.2, 2.2 * beat, 2.2))
  end
  -- the dust devil: a slow loop round the field, out on the meadow
  if devil then
    devilAngle = devilAngle + dt * 0.05
    fx.move(devil, Vec(math.cos(devilAngle) * 75, 0, math.sin(devilAngle) * 52))
  end
  -- apples rot away after half a minute
  if apples[1] and now - apples[1].born > 30 then physics.remove(table.remove(apples, 1).id) end
  -- proof that things move: bird 1 and the newest apple two seconds after the start
  if t0 and not checked and now - t0 > 2 then
    checked = true
    local p = birds[1] and models.position(birds[1].inst)
    local a = apples[#apples] and physics.position(apples[#apples].id)
    print(string.format("life: after 2 s bird 1 at %s, an apple at %s",
      p and string.format("%.1f %.1f %.1f", p.x, p.y, p.z) or "-", a and string.format("%.1f %.2f %.1f", a.x, a.y, a.z) or "-"))
  end
end)
