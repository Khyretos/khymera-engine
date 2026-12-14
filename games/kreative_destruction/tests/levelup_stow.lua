-- levelup_stow.lua (test, G232, Kees 30 Nov: "stowable and reopenable to assign skill points later"): two stat points
-- (as a level-up gives), the level panel opened, put away with a point unspent, opened again, a point spent.
-- --frames 200. TEST lines each step. Shots: f50 open, f90 put away (the note under the money says how to open it),
-- f150 open again after spending one.
local f, S = 0, shared.state
local str0
hook.Add("Think", "zz_levelup_stow", function()
  f = f + 1
  if not shared.levelPanelPress then if f == 5 then print("TEST FAIL levelup_stow: no hud test hooks") end return end
  if f == 20 then S.points = 2; str0 = S.strength; print("TEST 2 points to spend") end
  if f == 30 then shared.levelPanelPress() end
  if f == 40 then print(("TEST opened: %s"):format(tostring(shared.levelPanelOpen()))) end
  if f == 60 then shared.levelPanelPress() end
  if f == 70 then print(("TEST put away: open %s, points kept %d"):format(tostring(shared.levelPanelOpen()), S.points)) end
  if f == 100 then shared.levelPanelPress() end
  if f == 110 then print(("TEST opened again: %s"):format(tostring(shared.levelPanelOpen()))) end
  if f == 120 then shared.levelPanelPick("strength") end
  if f == 130 then
    local ok = S.points == 1 and S.strength == (str0 or 0) + 1
    print(("TEST spent one: strength %d -> %d, points %d"):format(str0 or -1, S.strength, S.points))
    print("TEST " .. (ok and "PASS" or "FAIL") .. " levelup_stow")
  end
end)
