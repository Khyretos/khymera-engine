-- characters.lua (test, G323 Kees 2026-12-06 17:10 decided "fresh start per character"): each character has its own
-- level, money and tools; only the profile (the tutorial done once) carries over. Needs KHY_OPTION_SAVE=on.
-- --frames 160. TEST lines: each character's money, level and foreman state after a switch, and the profile.
local f, towns = 0, 0
hook.Add("TownEntered", "zz_characters", function() towns = towns + 1 end)
local function line(what)
  local S, P = shared.state, shared.profile
  print(("TEST %s: character %s, money %s, level %s, foremanGone %s, profile tutorialDone %s, slot %s, towns %d"):format(what,
    tostring(P.character), tostring(S.money), tostring(S.level), tostring(S.foremanGone), tostring(P.tutorialDone),
    shared.save.slot(), towns))
end
hook.Add("Think", "zz_characters", function()
  f = f + 1
  if f == 30 then
    hook.Run("PlayMode", "new")
    local S = shared.state
    S.money, S.level, S.foremanGone = 500, 3, true
    shared.save.now("test")
    line("character 1 played")
    shared.save.character(2)
    line("switched to 2")
  elseif f == 60 then
    shared.state.money = 42
    shared.save.character(1)
    line("back to 1")
  elseif f == 90 then
    shared.save.character(2)
    line("back to 2")
  elseif f == 120 then
    shared.save.character(1) -- leave character 1 playing
    line("end")
  end
end)
