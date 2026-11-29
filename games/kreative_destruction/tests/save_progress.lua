-- save_progress.lua: the save test (M10). Copy the game's scripts/ with this file into a scratch folder (with levels/,
-- models/, interactions.json, assets/) and run tools/check_game kreative_destruction --headless --frames 40 --scripts
-- <folder>/scripts twice: first with KHY_OPTION_SAVETEST=write (sets $123.45, level 4, a sledge, a skill and saves),
-- then with KHY_OPTION_SAVETEST=read (prints what loaded, then plays "New game" and prints the fresh start).
local f = 0
local mode = khy.option("savetest")
hook.Add("Think", "zz_save", function()
  f = f + 1
  if f ~= 30 then return end
  local S = shared.state
  if mode == "write" then
    S.money = 123.45; S.level = 4; S.strength = 3; S.tools.sledge = true
    shared.skills.learn("quick_hands")
    print("zz_save: write ok=" .. tostring(shared.save.now("test")))
  elseif mode == "read" then
    print(("zz_save: read money=%.2f level=%d strength=%d sledge=%s quick=%s pts=%d"):format(S.money, S.level, S.strength,
      tostring(S.tools.sledge), tostring(shared.hasSkill("quick_hands")), S.skillPoints))
    hook.Run("PlayMode", "new")
    print(("zz_save: after new money=%.2f level=%d sledge=%s quick=%s exists=%s"):format(S.money, S.level,
      tostring(S.tools.sledge), tostring(shared.hasSkill("quick_hands")), tostring(saves.exists("progress"))))
  end
end)
