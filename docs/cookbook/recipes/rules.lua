-- rules.lua: rules the game keeps, written as rules. Inside the market
-- hall (the red floor) you may walk or run but not sprint: sprint in there
-- (hold Shift) and the rule says it's broken, and why. The game only says
-- how things are (rules.set); the rules decide what that means.
-- (docs/cookbook/systems.md)

-- The hall: a red floor with a roof on four posts.
local min, max = Vec(-9, 0, 1), Vec(9, 0, 19)
physics.box { pos = Vec(0, 0.01, 10), size = Vec(18, 0.02, 18), color = Vec(0.55, 0.12, 0.1), static = true }
physics.box { pos = Vec(0, 4.1, 10), size = Vec(18.4, 0.2, 18.4), color = Vec(0.4, 0.3, 0.2), static = true }
for _, x in ipairs { -9, 9 } do
  for _, z in ipairs { 1, 19 } do
    physics.box { pos = Vec(x, 2, z), size = Vec(0.3, 4, 0.3), color = Vec(0.4, 0.3, 0.2), static = true }
  end
end

rules.add("walk in the hall", "in_hall == 1", "speed < 4.5")   -- running is 3.6 m/s, sprinting 6.2
rules.limit("on the level", "height", -1, 50)

-- What-if: a rule can be asked about facts that aren't so, before doing anything.
local ok, broken = rules.check({ in_hall = 1, speed = 6 })
print(string.format("Sprinting in the hall would be %s: %s", ok and "fine" or "against the rules", ok and "" or broken[1].rule))

-- Every frame, say how things are; the rules do the rest.
local wasOk, speed, before = true, 0, player.position()
hook.Add("Think", "rules.facts", function(dt)
  local p = player.position()
  local moved = Vec(p.x - before.x, 0, p.z - before.z):length()
  before = p
  if dt > 0 and moved < 2 then speed = speed + (moved / dt - speed) * math.min(1, dt * 8) end   -- smoothed; a teleport isn't speed
  rules.set("in_hall", p.x > min.x and p.x < max.x and p.z > min.z and p.z < max.z)
  rules.set("speed", speed)
  rules.set("height", p.y)
  local holds = rules.ok()
  if holds ~= wasOk then
    print(holds and "Every rule holds again" or ("Broken: " .. rules.broken()))   -- which rule, and why
    wasOk = holds
  end
end)
