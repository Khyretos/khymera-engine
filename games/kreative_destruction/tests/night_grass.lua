-- night_grass.lua (test, G611 KD): the start view at night and at noon. Kees's PC frame (12 Dec) had the grass and the pale
-- ground slab day-bright at night while the walls went dark. KHY_OPTION_START_HOUR=23 KHY_OPTION_INTRO=off, --frames 690.
-- Shots f600, the camera held on the start view, and f680 the pool under the light post at (17.5, 5.3); the noon run is KHY_OPTION_START_HOUR=12. KHY_OPTION_ML=0.4 KHY_OPTION_MS=2: a moon light try.
-- TEST lines: the key light (sun or moon) and the exposure at each.
local f, O = 0, 520
local from, at
hook.Add("Think", "zz_night_grass", function()
  f = f + 1
  if f == O then
    local p = player.position()
    local fwd = camera.forward(); fwd = Vec(fwd.x, 0, fwd.z):normalized()
    from = p + Vec(0, 1.6, 0) - fwd * 3.2
    at = p + fwd * 6 + Vec(0, 0.8, 0)
    print(("TEST start view from (%.1f, %.1f, %.1f)"):format(from.x, from.y, from.z))
  end
  if f == 620 then from, at = Vec(6, 3.2, 14), Vec(14, 0, 5) end -- the lamp pool by the post at (17.5, 5.3)
  if from and f >= O then camera.hold(from, at, { blend = 0 }) end
  if f == 590 then
    print(("TEST f%d hour %.1f day %s"):format(f, clock.hour and clock.hour() or -1, tostring(clock.isDay())))
  end
  if f == 5 then -- KHY_OPTION_ML / KHY_OPTION_MS: clock.moonLight / clock.moonSky for this run (a tuning try)
    local ml, ms = tonumber(khy.option("ml") or ""), tonumber(khy.option("ms") or "")
    if ml then clock.moonLight(ml) end
    if ms then clock.moonSky(ms) end
    print(("TEST moon light %.2f, moon sky %.2f"):format(clock.moonLight(), clock.moonSky()))
  end
end)
