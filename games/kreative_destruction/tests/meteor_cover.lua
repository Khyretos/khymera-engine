-- meteor_cover.lua (test, G331, Kees 2026-12-07 phone): without the baked wreck the strike runs behind the cover; the
-- first thing you see is the wreck, the meteorite gone. Run with KHY_OPTION_BAKED=off, --frames 700. TEST lines: the
-- cover up while it falls, off after; the ball not in the scene. Shots: f60 (cover), f690 (the house after).
local f, downAt = 0, nil
hook.Add("MeteorDown", "zz_cover", function() downAt = f end)
hook.Add("Think", "zz_meteor_cover", function()
  f = f + 1
  local s = shared.structures.meteorHouse
  local o = s and s.origin or Vec(0, 0, 0)
  if f >= 600 then camera.hold(o + Vec(9, 7, 12), o + Vec(0, 1.5, 0), { blend = 0 }) end
  if f == 60 or f == 680 then
    print(("TEST f%d: MeteorDown at frame %s, smashed %s, rock kept %s"):format(f, tostring(downAt),
      tostring(shared.meteorHouse and shared.meteorHouse.smashed), tostring(shared.meteorRock ~= nil)))
  end
end)
