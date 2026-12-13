-- fp_idle.lua (test, KD, Kees 2026-12-13 "the camera, like kind of like a gimbal, just stays stuck in one place"): the
-- player stands idle in first person for 10 s, no input. TEST lines: how far the camera's position and its forward
-- drift over those 10 s (the idle sways the body; with the gimbal, main.cpp swayFollow 0, the view stays put).
-- --frames 1240; the idle runs f560-f1160 (the site is up by then on the cloud machines).
local f, A, B = 0, 560, 1160
local p0, d0, maxP, maxA = nil, nil, 0, 0
hook.Add("Think", "zz_fp_idle", function()
  f = f + 1
  if f == 500 then
    player.teleport(Vec(0, 0, 9), Vec(0, 0, -1))
    player.view("first", 0)
  end
  if f >= A and f <= B then
    local p, d = camera.position(), camera.forward()
    if not p0 then p0, d0 = p, d end
    maxP = math.max(maxP, (p - p0):length())
    maxA = math.max(maxA, math.deg(math.acos(math.max(-1, math.min(1, d:dot(d0))))))
    if (f - A) % 120 == 0 then
      print(("TEST f%d camera %.4f m from where it started, turned %.3f deg"):format(f, (p - p0):length(),
        math.deg(math.acos(math.max(-1, math.min(1, d:dot(d0)))))))
    end
  end
  if f == B then print(("TEST idle 10 s in first person: the camera moved at most %.4f m and turned at most %.3f deg"):format(maxP, maxA)) end
end)
