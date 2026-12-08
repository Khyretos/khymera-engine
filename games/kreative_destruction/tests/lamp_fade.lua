-- lamp_fade.lua (test): the site's lamps fade in at dusk, not in one frame (BUILD 2026-12-07: the ground's light jumped
-- 52 -> 93 the frame the clock reached sunset). Sets the clock a hair before sunset and watches look.level (0 off .. 1 on,
-- B.lampFade.seconds to get there). TEST lines: the biggest step in one frame, the level at the end, and one "TEST PASS"
-- when no step is over 5% and the lamps end fully on. Run with --frames (B.lampFade.seconds + 3) * 60.
local f, last, worst, startedAt = 0, 0, 0, nil
hook.Add("Think", "zz_lamp_fade", function()
  f = f + 1
  local look = shared.look
  if not (look and look.setHour) then return end
  if f == 5 then look.setHour(17.99) end
  if f > 5 then
    local step = math.abs(look.level - last)
    if step > worst then worst = step end
    if not startedAt and look.level > 0 then startedAt = f end
    last = look.level
  end
  local frames = math.floor(look.fadeSeconds() * 60) + 180
  if f == frames then
    print(("TEST lamp fade: biggest step in one frame %.4f, level at the end %.3f, started at frame %s"):format(worst, last, tostring(startedAt)))
    print((worst <= 0.05 and last >= 0.999) and "TEST PASS" or "TEST FAIL")
  end
end)
