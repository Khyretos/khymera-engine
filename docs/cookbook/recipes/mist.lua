-- mist.lua: low mist that parts round you, curls behind you and closes
-- again, and balls thrown through it leave their own trails.
-- (docs/cookbook/gameplay.md "Mist that moves out of your way")
--
--   M   more or less mist (a blanket, patches, wisps)
--   B   throw a ball through it

mood.set("misty_morning")        -- mist is drawn in the fog, so the mood needs fog

mist.set {
  thickness = 1.4,               -- metres of mist where it is full
  density = 0.55,                -- how hard it is to see through
  coverage = 0.75,               -- 0 = wisps, 1 = a blanket
  refill = 0.12,                 -- how fast a path closes again
}

input.define("mist.amount", "More or less mist", "M")
input.define("mist.ball", "Throw a ball through the mist", "B")

local coverages = { 0.75, 0.45, 0.2, 1.0 }
local pick = 1
local balls = {}                 -- thrown balls, oldest first
local last                       -- where the walker was last frame
local quiet = 0                  -- seconds the walker moved and the mist did not

-- Where the walker's feet are. A game with a character says so (player.position());
-- without one it is the point the camera looks at, brought down to the mist's floor.
-- Never the camera itself: a third-person camera floats behind and above the
-- character, over the top of the mist, and a push up there moves nothing.
local function feet()
  if player and player.position then return player.position() end
  local at = camera.target and camera.target() or camera.position()
  return Vec(at.x, 0, at.z)   -- 0: the height the mist lies on (`base` in mist.set)
end

hook.Add("Think", "mist.push", function(dt)
  -- The walker: a push at hip height, with how fast they move, every frame.
  local pos = feet()
  local speed = Vec(0, 0, 0)
  if last and dt > 0 then
    speed = Vec((pos.x - last.x) / dt, 0, (pos.z - last.z) / dt)
  end
  last = pos
  mist.push(Vec(pos.x, pos.y + 0.9, pos.z), 0.6, speed)

  -- Every ball pushes too: a small, fast push leaves a thin trail.
  for _, id in ipairs(balls) do
    local p = physics.position(id)
    if p then mist.push(p, 0.3, physics.velocity(id)) end
  end

  if input.pressed("mist.amount") then
    pick = pick % #coverages + 1
    mist.set { coverage = coverages[pick] }
    print("mist coverage " .. coverages[pick])
  end

  if input.pressed("mist.ball") then
    local dir = camera.forward()
    local id = physics.sphere {
      pos = Vec(pos.x, pos.y + 1.0, pos.z),
      radius = 0.2,
      color = Vec(1.0, 0.8, 0.2),
      velocity = Vec(dir.x * 14, 2.5, dir.z * 14),
      bounce = 0.4,
    }
    table.insert(balls, id)
    if #balls > 12 then physics.remove(table.remove(balls, 1)) end
  end
end)

-- Once a second: what the mist costs, how hidden the walker is, and a warning
-- when pushes are sent but none reaches the mist (mist.info().pushes).
timer.Create("mist.report", 1, 0, function()
  local info = mist.info()
  local pos = feet()
  print(string.format("mist: %.3f ms a frame, %d%% mist where you stand, %d pushes moved it",
    info.ms, math.floor(mist.at(pos) * 100 + 0.5), info.pushes))
  quiet = info.pushes > 0 and 0 or quiet + 1
  if quiet == 3 then
    print("mist: nothing has moved the mist for 3 seconds. Pushes must be inside it: at most its thickness plus the push's radius above the ground.")
  end
end)
