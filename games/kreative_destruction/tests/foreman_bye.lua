-- foreman_bye.lua (test): the foreman's goodbye when the tutorial is done (foreman.lua; Kees 2026-12-06 13:04: "Hey,
-- come over here, please" ... "you're on your own" ... walks to his truck, gets in, "wisdom is not for sale", drives off,
-- never seen again). --frames 700, KHY_OPTION_INTRO=off. The waits are shortened here (the game's are in the editor,
-- Game settings > foremanBye). TEST lines: seated at the start; each step of the goodbye; gone and saved at the end.
local f = 0
local S = shared.state
local FM = shared.foreman
local F = FM.farewell
F.byeFor, F.standFor, F.lastFor, F.walk = 1.5, 1.0, 1.5, 2.5
F.drive.seconds = 5
local was
local function say(what) print(("TEST f%d %s: step %s, foreman there %s, truck %s, gone %s"):format(f, what, tostring((FM.bye())),
  tostring((FM.man())), tostring(select(2, FM.ute())), tostring(S.foremanGone == true))) end
hook.Add("Think", "zz_bye", function()
  f = f + 1
  local sp = FM.spot
  if f == 10 then
    say("start (tutorial running)")
    local u = FM.ute()
    -- a camera outside the base that sees its door and the truck
    local mid = u and (sp + u) * 0.5 or sp
    camera.hold(mid + Vec(9, 6, 9), mid + Vec(0, 1, 0), { blend = 0 })
  end
  if f == 12 then S.tutorial = #FM.steps + 3 end
  if f == 20 then say("tutorial done") end
  if f == 40 then player.teleport(sp + Vec(1.2, 0.5, 0.6)) end
  local step = FM.bye()
  if step ~= was then was = step; say("now") end
end)
