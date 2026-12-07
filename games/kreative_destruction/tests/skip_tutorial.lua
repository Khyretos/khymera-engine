-- skip_tutorial.lua (test, G322): the menu's "New game, tutorial skipped" (save.lua): a new game in the tutorial's
-- end state, started in the town. --frames 200. TEST lines: the state after, the intro's step, whether the town came.
local f, town = 0, false
hook.Add("TownEntered", "zz_skip", function() town = true end)
hook.Add("Think", "zz_skip_tutorial", function()
  f = f + 1
  if f == 30 then
    shared.state.money = 77 -- a game in progress: this goes back to the start
    hook.Run("PlayMode", "skip")
  end
  if f == 120 then
    local S = shared.state
    local owned = {}
    for k in pairs(S.owned or {}) do owned[#owned + 1] = k end
    table.sort(owned)
    print(("TEST money %s, owned %s, magnet %s, introDone %s, yardAccess %s, foremanGone %s, tutorial %s of %d steps, pickup %s"):format(
      tostring(S.money), table.concat(owned, ","), tostring(S.magnet), tostring(S.introDone), tostring(S.yardAccess),
      tostring(S.foremanGone), tostring(S.tutorial), #shared.foreman.steps, tostring(S.vehicles and S.vehicles.pickup)))
    print(("TEST intro step %s, town entered %s, work order shown %s"):format(tostring(shared.intro and shared.intro.step()), tostring(town),
      tostring(shared.foreman.cardShown())))
  end
end)
