-- decals.lua: marks on the ground and walls. Press E to leave a scorch
-- mark where you look; footprints follow you and fade. decal.place projects a
-- texture onto whatever is under it. (docs/cookbook/world.md)

input.define("decals.mark", "Scorch mark", "E")

hook.Add("Think", "decals.mark", function()
  if not input.pressed("decals.mark") then return end
  local from = camera.position()
  local hit = physics.raycast(from, camera.forward(), 40)
  if hit then
    decal.place("scorch", hit.pos, { normal = hit.normal, size = 1.2, angle = math.random() * 6.28, life = 30 })
  end
end)

-- A footprint every 70 cm walked, turned the way the player faces; they
-- fade after 8 seconds, so there are never more than a trail's worth.
local last = player.position()
local left = true
hook.Add("Think", "decals.steps", function()
  local at = player.position()
  local step = Vec(at.x - last.x, 0, at.z - last.z)
  if step:length() < 0.7 then return end
  last = at
  local facing = player.facing()
  local side = Vec(facing.z, 0, -facing.x) * (left and 0.12 or -0.12)
  decal.place("footprint", at + side, { size = 0.35, angle = math.atan(facing.x, facing.z), life = 8, fade = 2, opacity = 0.7 })
  left = not left
end)

print("Built-in decal textures: " .. table.concat(decal.textures(), ", "))
