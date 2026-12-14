-- fresh_start.lua (test, G354, Kees 6 Dec 23:06: "reset the progress every time so I can start anew"): run it twice
-- (tests/run.sh saves here, KHY_OPTION_SAVE=on). Each start prints its money first: the second start is fresh with the
-- tick box on (B.save.freshStart, Game settings > save freshStart: 01_state.lua "a fresh start" and $0), and reads the
-- first run's $1234.56 back with KHY_OPTION_FRESHSTART=0 (the tick box off). Then the money is set to $1234.56 and saved.
-- --frames 120.
local f, S = 0, shared.state
hook.Add("Think", "zz_fresh_start", function()
  f = f + 1
  if f == 10 then
    print(("TEST start: money %.2f, level %d (%s)"):format(S.money or 0, S.level or 1,
      math.abs((S.money or 0) - 1234.56) < 0.01 and "the last run's progress read back" or "a fresh game"))
  end
  if f == 60 then
    S.money = 1234.56
    print(("TEST saved $1234.56: %s"):format(tostring(shared.save and shared.save.now and shared.save.now("test"))))
  end
end)
