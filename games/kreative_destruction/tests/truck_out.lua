-- truck_out.lua (test, G341 Kees n89: "a parking spot it can drive out of; move the lights back, they sit inside the
-- truck"): the foreman's farewell drive, shortened (his lines 0.5 s). TEST lines: the truck's spot and the light posts
-- near it, then its way every 30 frames while it drives (where, heading, what is in the way: a ray along its nose).
-- Shots: f60 the truck parked from above, then from above while it drives out.
local f, S = 0, shared.state
local function near(a, b) return Vec(a.x - b.x, 0, a.z - b.z):length() end
hook.Add("Think", "zz_truck_out", function()
  f = f + 1
  local F = shared.foreman
  if f == 10 then
    local Fw = F.farewell
    Fw.byeFor, Fw.standFor, Fw.lastFor = 0.5, 0.3, 0.5
    local u = shared.uteSpot
    print(("TEST truck parked at %s yaw %s, route %d points"):format(tostring(u.pos), tostring(u.yaw), u.route and #u.route or 0))
    for _, e in ipairs((shared.level or {}).entities or {}) do
      if e.class == "light_post" and near(e.pos, u.pos) < 8 then print(("TEST light post %.1f m from the truck at %s"):format(near(e.pos, u.pos), tostring(e.pos))) end
    end
  end
  if f >= 20 and f < 80 then camera.hold(shared.uteSpot.pos + Vec(0, 22, 6), shared.uteSpot.pos, { blend = 0 }) end
  -- (G746: the f60 shot shows a figure on the road: the player at the game's start spot, before f80 puts them in the
  -- base; from above a standing figure is a dot with a long shadow. Said in the log so the picture can be read.)
  if f == 60 then print(("TEST f60 the player at %s, riding %s"):format(tostring(player.position()), tostring(player.riding and player.riding()))) end
  if f == 80 then
    S.tutorial = #F.steps + 3
    player.teleport(F.spot + Vec(0, 0, 1.5), Vec(0, 0, -1))
  end
  if f > 80 then
    local pos, head, step = F.truck()
    if pos then camera.hold(Vec(pos.x, 26, pos.z + 8), pos, { blend = 0 }) end
    if f % 30 == 0 then
      local hit
      if pos and head then
        local nose = Vec(math.sin(math.rad(head)), 0, math.cos(math.rad(head)))
        hit = physics.raycast(pos + Vec(0, 0.8, 0) + nose * 2.8, nose, 2.5)
      end
      print(("TEST f%d step %s truck %s heading %.0f, in the way %s"):format(f, tostring(step), tostring(pos), head or -1,
        hit and ("%.1f m"):format(hit.distance) or "nothing"))
    end
  end
end)
