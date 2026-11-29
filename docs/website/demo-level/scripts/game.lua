-- The website's browser demo (docs/website/demo-level): the starter game's level (games/template) plus a place
-- for every other move the starter player has. tools/packaging/web_export.py --project puts it in the export.
-- Sound materials by name: M.Stone, M.Wood, M.Metal, ... (the engine plays
-- an impact sound when bodies with a material hit something).
local M = audio and audio.materials() or {}

-- A static box: part of the level. `size` is the full size in metres.
local function block(pos, size, color, material)
  return physics.box { pos = pos, size = size, color = color, material = material or M.Stone or 0, static = true }
end

-- The ground and four low walls around it.
block(Vec(0, -0.25, 0), Vec(40, 0.5, 40), Vec(0.36, 0.42, 0.36))
local wall = Vec(0.55, 0.52, 0.48)
block(Vec(0, 0.5, -20), Vec(40, 1, 0.5), wall)
block(Vec(0, 0.5, 20), Vec(40, 1, 0.5), wall)
block(Vec(-20, 0.5, 0), Vec(0.5, 1, 40), wall)
block(Vec(20, 0.5, 0), Vec(0.5, 1, 40), wall)

-- Stairs up to a platform: the character climbs 25 cm steps by itself.
local accent = Vec(0.85, 0.55, 0.25)
for step = 0, 7 do
  local h = 0.25 * (step + 1)
  block(Vec(-6, h / 2, -2 - step * 0.4), Vec(3, h, 0.4), accent)
end
block(Vec(-6, 1, -6.2), Vec(3, 2, 2.4), wall)

-- A fence to vault (press jump in front of it) and a block to climb.
block(Vec(4, 0.5, -3), Vec(3, 1, 0.2), Vec(0.75, 0.62, 0.35), M.Wood)
block(Vec(4, 0.7, -8), Vec(3, 1.4, 1.5), Vec(0.5, 0.55, 0.62))

-- Two walls to hang from (jump at the top, move sideways to shimmy, jump
-- to climb up, crouch to let go). The first has its face under the edge
-- (a braced hang, feet on the wall), the second an overhang (a free hang).
block(Vec(12, 1.5, -8.75), Vec(4, 3, 1.5), wall)
block(Vec(-12, 1.35, -9), Vec(4, 2.7, 1), wall)
block(Vec(-12, 2.75, -8.2), Vec(4, 0.5, 1.6), accent)

-- A pile of crates to push around (walk into them).
for i = 0, 5 do
  physics.box {
    pos = Vec(8 + (i % 3) * 0.62, 0.3 + math.floor(i / 3) * 0.62, 2),
    size = Vec(0.6, 0.6, 0.6),
    density = 150,
    material = M.Wood or 0,
    color = Vec(0.62, 0.45, 0.28),
  }
end

-- Everything else the body does by itself (games/template/animation): turns its shoulders in a tight gap,
-- ducks and crawls under a low roof, holds its arms out on a narrow beam, brushes a wall, leans on slopes.
player.gestures { reach = true, pickUp = true, squeeze = true, balance = true, slope = true, look = true, wallTouch = true }

local stone, plank = Vec(0.58, 0.55, 0.50), Vec(0.62, 0.45, 0.28)

-- A tunnel too low to walk in: walk at it and the body ducks, then goes on hands and knees.
block(Vec(-10.7, 0.6, 7), Vec(0.3, 1.2, 4), stone)
block(Vec(-9.3, 0.6, 7), Vec(0.3, 1.2, 4), stone)
block(Vec(-10, 1.025, 7), Vec(1.1, 0.35, 4), accent)

-- A gap too narrow for the shoulders: the body turns sideways to get through.
block(Vec(-15.67, 1.2, 7), Vec(0.6, 2.4, 3), stone)
block(Vec(-14.33, 1.2, 7), Vec(0.6, 2.4, 3), stone)

-- Steps up to a narrow wall top, with a drop on both sides: arms out for balance.
for step = 0, 3 do
  local h = 0.25 * (step + 1)
  block(Vec(12, h / 2, 11.8 - step * 0.4), Vec(1.2, h, 0.4), accent)
end
block(Vec(12, 0.5, 7.7), Vec(0.34, 1.0, 5.4), stone)

-- A lantern to pick up, carry and put down again (E, or Y on a controller).
local lanternModel = models.load("lantern")
local lantern = { pos = Vec(-2.5, 0, 3.5), held = false, inst = nil }
local function putDown(at)
  lantern.pos = Vec(at.x, 0, at.z)
  lantern.inst = lanternModel and models.spawn(lanternModel, { pos = lantern.pos }) or nil
end
putDown(lantern.pos)

local function near(a, b, reach) return Vec(a.x - b.x, 0, a.z - b.z):length() < reach end
local function useLantern()
  if not lanternModel then return end
  local me = player.position()
  if lantern.held then
    player.hold(nil)
    lantern.held = false
    putDown(me + Vec(0.45, 0, -0.45))
  elseif lantern.inst and near(me, lantern.pos, 1.6) then
    local grip = { instance = lantern.inst, model = lanternModel, grip = 0.92, radius = 0.012, low = true }
    if not player.pickUp(lantern.pos + Vec(0, 0.12, 0), grip) then
      models.remove(lantern.inst)
      player.hold(lanternModel, grip)
    end
    lantern.held = true
  end
end

-- A sparring dummy with a powered ragdoll: push it (G, or X) when you stand near; it falls and gets up.
local man = models.load("assets/animations/UAL1_Standard.fbx")
local dummy = nil
if man then
  dummy = models.spawn(man, { pos = Vec(2.5, 0, 3), yaw = 0, tint = Vec(0.45, 0.55, 0.85) })
  anim.play(dummy, "Idle_Loop", 0.1)
  local ok, why = ragdoll.add(dummy, { mass = 75, tuning = "humanoid" })
  if not ok then kke.log("web demo: no ragdoll for the dummy (" .. tostring(why) .. ")") end
end
local function pushDummy()
  if not dummy then return end
  local me, at = player.position(), models.position(dummy)
  local s = ragdoll.info(dummy)
  -- Where it stands: its ragdoll's feet once it has fallen at least once (before that they are not set yet).
  if s and s.feet and s.feet:length() > 0.01 then at = s.feet end
  if not near(me, at, 2.5) or (s and s.physical) then return end
  local away = Vec(at.x - me.x, 0, at.z - me.z):normalized()
  ragdoll.hit(dummy, at + Vec(0, 1.3, 0), away * 7 + Vec(0, 0.8, 0), { fall = true, from = me + Vec(0, 1.3, 0) })
end

input.define("push", "Push the dummy", "G", "x")
hook.Add("Think", "web.moves", function()
  if input.pressed("interact") then useLantern() end
  if input.pressed("push") then pushDummy() end
end)

hook.Add("Init", "game.hello", function()
  print("Welcome! Click the view, then WASD to move, Space to jump, Shift to sprint.")
end)
