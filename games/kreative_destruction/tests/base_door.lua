-- base_door.lua (test): the base office's door faces the street, where you come in (Kees 2026-12-06 12:56: "the base
-- should face the player"; site.level.json office yaw -90). --frames 150. A camera at the yard's start looks at the base;
-- also a shot from inside, at the seated foreman. TEST line: the base's yaw and where its door points.
local f = 0
hook.Add("Think", "zz_door", function()
  f = f + 1
  local b = shared.base
  if f == 10 and b then
    local st = (shared.site and shared.site.start) or Vec(0, 0, 11)
    local door = b.toWorld(Vec(1.52, 0, 1.37))
    local out = b.toWorld(Vec(3, 0, 1.37)) - door
    print(("TEST base yaw %.0f, door at (%.1f, %.1f), it opens toward (%.2f, %.2f); you start at (%.1f, %.1f)"):format(b.yaw, door.x, door.z, out.x, out.z, st.x, st.z))
    camera.hold(st + Vec(0, 1.7, 0), b.pos + Vec(0, 1.5, 0), { blend = 0 })
  end
  if f == 90 and b then
    local fm = shared.foreman.spot
    camera.hold(b.toWorld(Vec(1.0, 2.2, 1.6)), fm + Vec(0, 0.9, 0), { blend = 0 })
  end
end)
