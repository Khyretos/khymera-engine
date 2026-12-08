-- fade_outside_kept.lua (test, G388 2026-12-08): player.cameraFade's 6th, how see-through the rest of the wall in the way
-- is, outlives a call with no arguments (a query: pickup.lua saves the fade that way before it turns it off) and comes
-- back as the 6th value, so { player.cameraFade() } restores it all. Before, a query set it to 0 and the rest of the
-- wall went solid. --frames 40. TEST lines: PASS or FAIL with the values.
local f = 0
hook.Add("Think", "zz_fade_outside_kept", function()
  f = f + 1
  if f ~= 20 then return end
  local walls = physics.layer("Walls")
  player.cameraFade(true, 0.99, 2.4, 0.8, walls, 0.5)
  local saved = { player.cameraFade() } -- a query, as pickup.lua's save
  local afterQuery = saved[6]
  player.cameraFade(false)
  player.cameraFade(table.unpack(saved)) -- pickup.lua's restore
  local _, amount, _, _, _, restored = player.cameraFade()
  local five = select(6, player.cameraFade(true, 0.9, 2.4, 0.8, walls)) -- a call that leaves the 6th out: solid, as before
  local ok = afterQuery == 0.5 and restored == 0.5 and math.abs(amount - 0.99) < 1e-6 and five == 0
  print(("TEST %s: outside after a query %s, after the restore %s (amount %.2f); a call without it %s"):format(
    ok and "PASS" or "FAIL", tostring(afterQuery), tostring(restored), amount, tostring(five)))
end)
