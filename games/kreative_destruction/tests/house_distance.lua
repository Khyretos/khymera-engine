-- house_distance.lua (test, in-order G430): zz_view_scenarios.lua's house_distance view started at frame 60, so the shots line up:
-- KHY_OPTION_DORMANT=1 tests/run.sh house_distance 1080 --shots "540:g430-100m.png,780:g430-60m.png,1020:g430-30m.png"
-- (100 m: the simplified stand-in, 60 m and 30 m: the full static model; every one with walls, roof and windows). Run again with
-- KHY_OPTION_DORMANT=0 for the same three shots of the house awake.
local f = 0
hook.Add("Think", "zz_house_distance", function()
  f = f + 1
  if f == 60 then
    if not (shared.viewScenarios and shared.viewScenarios.start) then print("TEST FAIL house_distance: zz_view_scenarios.lua is not loaded") return end
    print("TEST house_distance " .. shared.viewScenarios.start("house_distance"))
  end
end)
