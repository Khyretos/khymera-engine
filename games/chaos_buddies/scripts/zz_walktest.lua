-- zz_walktest.lua: KHY_OPTION_WALKTEST=1: 3 s into the menu scene the lobby's Start fires (hook CbLobbyStart), so a run
-- with KHY_SHOTS films the walk out (Kees 2026-12-09: "no walking animation, it just glides").
if not (khy.option and khy.option("walktest") == "1") then return end
local t0, fired = khy.time(), false
hook.Add("Think", "cb.walktest", function()
  if not fired and khy.time() - t0 > 3 then
    fired = true
    print("walktest: firing CbLobbyStart")
    hook.Run("CbLobbyStart")
  end
end)
