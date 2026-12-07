-- phone_portrait.lua (test, Kees 2026-12-07 phone: "the UI is not fitting ... in the vertical view"): a portrait phone
-- screen with the touch controls (KHY_PROMPT_STYLE=touch KHY_WINDOW=720x1600 KHY_TARGET=android, intro on, the strike
-- behind its cover). TEST lines: the input style and the screen; shots f60 (the cover) and f620 (the contractor's
-- speech card above the stick and buttons).
local f = 0
hook.Add("Think", "zz_phone_portrait", function()
  f = f + 1
  if f == 30 then print(("TEST input style %s"):format(tostring(input.style and input.style()))) end
  if f == 600 then print(("TEST at f600: intro step %s"):format(tostring(shared.intro and shared.intro.step()))) end
end)
