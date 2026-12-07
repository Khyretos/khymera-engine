-- fade_walls_only.lua (test, G388, Kees 2026-12-07 on the phone: "items ... should remain completely opaque, the box
-- should not be semi-transparent"): the camera fade fades walls only. You stand 1.6 m out from the meteor house's
-- south wall; the camera is inside the house, looking out at you through that wall; a wooden box (an item) and a cardboard model box
-- (as the welcome box) sit between the wall and you. The wall fades round you, the box stays solid. KHY_OPTION_FADEALL=1: the fade on every layer, as
-- before (the box faded too). --frames 260. Shot f250. TEST lines: the layers each is on, the fade's layers.
local f, S = 0, shared.state
local box, ready
hook.Add("Think", "zz_fade_walls_only", function()
  f = f + 1
  local H = shared.structures and shared.structures.meteorHouse
  if not H then return end
  local lo, hi = Vec(1e9, 0, 1e9), Vec(-1e9, 0, -1e9)
  for _, p in ipairs(H.parts) do
    local c, h = H.origin + p.pos, p.size * 0.5
    lo = Vec(math.min(lo.x, c.x - h.x), 0, math.min(lo.z, c.z - h.z))
    hi = Vec(math.max(hi.x, c.x + h.x), 0, math.max(hi.z, c.z + h.z))
  end
  local midX = (lo.x + hi.x) * 0.5
  local me = Vec(midX, H.origin.y, lo.z - 1.6)
  if f == 120 then
    player.teleport(me, Vec(0, 0, -1))
    local s = breakable.structure { pos = Vec(midX + 0.35, H.origin.y, lo.z - 0.75), ground = false,
      parts = { { pos = Vec(0, 0.25, 0), size = Vec(0.5, 0.5, 0.5), material = "wood", chunk = 0 } } }
    box = s
    -- and a model box, as the welcome box is drawn (models/unit_box.obj scaled): no layer, as props and items have
    local m = models.spawn(models.load("models/unit_box.obj"), { pos = Vec(midX - 0.45, H.origin.y + 0.3, lo.z - 0.8), tint = Vec(0.75, 0.55, 0.3) })
    models.aim(m, Vec(midX - 0.45, H.origin.y + 0.3, lo.z - 0.8), Vec(0, 0, 1), Vec(0, 1, 0), Vec(0.6, 0.6, 0.6))
    if khy.option("fadeall") then player.cameraFade(true, 0.95, 2.4, 0.8, 0xFFFFFFFF) end
    local _, _, _, _, layers = player.cameraFade()
    print(("TEST house wall layers %s, box layers 1 (Default), the fade's layers %s; house south wall at z %.2f"):format(
      tostring(physics.layer("Walls")), tostring(layers), lo.z))
    ready = true
  end
  if ready and f >= 200 then
    camera.hold(Vec(midX, H.origin.y + 1.3, lo.z + 2.0), me + Vec(0, 0.6, 0), { blend = 0 })
  end
  if f == 250 then print(("TEST f250: you at %s, box %s"):format(tostring(player.position()), tostring(box))) end
end)
