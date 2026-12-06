-- intro_gift.lua (test): the welcome box stands beside the contractor on the first morning and opens once he has
-- handed it over (intro.lua IntroGiftReady + welcome_box.lua; Kees 2026-12-06 12:57: "the old guy who has you sign
-- should have the welcome gift next to him"). --frames 260, KHY_OPTION_SAVE=off, KHY_OPTION_METEOR=off, intro on.
-- TEST lines: the box at the greeting (shut, beside him), after signing (the handover: "I have a welcome gift for you").
local f = 0
local W = shared.welcomeBox
local start = shared.site.start
local function box() local st = W.state(); return st and ("box at (%.1f, %.1f), open %s, %d inside"):format(st.pos.x, st.pos.z, tostring(st.open), st.items) or "no box" end
hook.Add("Think", "zz_gift", function()
  f = f + 1
  local st = shared.intro.step and shared.intro.step() or "?"
  if f == 10 then
    print(("TEST greeting: step %s, %s"):format(tostring(st), box()))
    local b = W.state()
    if b then camera.hold(b.pos + Vec(2.5, 1.8, 3.2), b.pos + Vec(-0.4, 1.0, 0), { blend = 0 }) end
  end
  if f == 30 then player.teleport(start + Vec(1.8, 0, 0.2), Vec(0, 0, 1)) end
  if f == 40 then shared.intro.press() end
  if f == 70 then shared.intro.press() end
  if f == 200 then print(("TEST after signing: step %s, %s"):format(tostring(st), box())) end
end)
