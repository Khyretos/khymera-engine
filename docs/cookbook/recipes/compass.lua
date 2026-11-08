-- compass.lua: a compass to a beacon, in vector maths. A red light stands
-- out on the level; every second the script says how far it is, and
-- whether it is ahead of where you look, behind you or to one side.
-- (docs/cookbook/systems.md)

local beacon = Vec(8, 1.5, -10)
light.point { pos = beacon, color = Vec(1, 0.2, 0.1), intensity = 6, range = 6 }
print("The beacon is at " .. tostring(beacon))

timer.Create("compass.tick", 1, 0, function()
  local to = beacon - player.position()
  local flat = Vec(to.x, 0, to.z)          -- along the ground: height doesn't count
  local distance = flat:length()
  if distance < 2 then
    print("You're at the beacon")
    return
  end
  local dir = flat:normalized()            -- one metre long, toward the beacon
  local look = camera.forward()
  look = Vec(look.x, 0, look.z):normalized()
  local ahead = look:dot(dir)              -- 1 straight ahead, 0 at right angles, -1 behind
  local side = look:cross(dir).y           -- up out of the ground when it is to the left
  local where
  if ahead > 0.9 then where = "straight ahead"
  elseif ahead < -0.7 then where = "behind you"
  elseif side > 0 then where = "to your left"
  else where = "to your right" end
  local off = math.deg(math.acos(math.max(-1, math.min(1, ahead))))
  print(string.format("Beacon %.1f m away, %s (%.0f degrees off)", distance, where, off))
end)
