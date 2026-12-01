-- night_house.lua (test): the meteorite house at night under the site's floodlights (BUILD's PC run 2026-12-01: the
-- house went white about 55 s in, when dusk turned the posts on). Run with KHY_OPTION_METEOR=off (the house whole).
-- Sets the clock to 22:00 and looks at the house from the plot; TEST lines: each floodlight's distance to the house.
local f = 0
hook.Add("Think", "zz_night_house", function()
  f = f + 1
  local h = shared.meteorHouse
  local look = shared.look
  if f == 5 and look and look.setHour then look.setHour(22) end
  if not h then return end
  local o = h.pos
  local cam = khy.option("nightcam") == "back" and { o + Vec(-1.5, 2.4, -4.6), o + Vec(1.5, 1.6, -2.0) } or { o + Vec(-7.0, 3.0, 7.0), o + Vec(0, 1.5, -1.0) }
  if f >= 6 then camera.hold(cam[1], cam[2], { blend = 0 }) end
  if f == 10 then
    local w, d = 7.5, 5.0
    for i, p in ipairs(look and look.posts or {}) do
      local dx = math.max(0, math.abs(p.pos.x - o.x) - w / 2)
      local dz = math.max(0, math.abs(p.pos.z - o.z) - d / 2)
      print(("TEST lamp %d at (%.1f %.1f %.1f): %.2f m from the house's footprint"):format(i, p.pos.x, p.pos.y, p.pos.z, math.sqrt(dx * dx + dz * dz)))
    end
  end
end)
