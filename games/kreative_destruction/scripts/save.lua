-- save.lua: your progress is kept (docs/SPEC.md M10): money, level, stats, tools, skills and the tutorial's step go
-- into a save slot (saves.*, docs/SAVING.md) when something changes (a pay-out, a level, a tool, a skill, a job done)
-- and every B.save.every seconds. 01_state.lua loads it at the start. The main menu's Play > "New game" starts over:
-- the slot is cleared and your progress goes back to a fresh start.
--
-- What you can edit, and where: B.save in scripts/00_balance.lua (the slot, how often, what is kept). Switch:
-- KHY_OPTION_SAVE=off saves nothing and starts fresh (tests). Tests: shared.save.now(), shared.save.reset().

local B, S = shared.balance, shared.state
local SV = B.save or {}
if not saves or not saves.write then
  print("save.lua: no saves in this build: progress is not kept")
  return
end
local off = khy.option("save") == "off"
local slot = SV.slot or "progress"

local played = 0
local function now(why)
  if off then return false end
  local data = {}
  for _, k in ipairs(SV.keys or {}) do data[k] = S[k] end
  local ok, reason = saves.write(slot, data, { title = ("Level %d, $%.0f"):format(S.level or 1, S.money or 0), playtime = played })
  if not ok then print("save.lua: not saved: " .. tostring(reason)) end
  if ok and why then print("save.lua: saved (" .. why .. ")") end
  return ok
end

local function reset()
  if not off then saves.remove(slot) end
  shared.freshState(S)
  if shared.skills and shared.skills.apply then shared.skills.apply() end
  print("save.lua: a new game: progress back to the start")
  hook.Run("NewGame")
end

for _, h in ipairs({ "PaidOut", "LevelUp", "ToolBought", "SkillLearned", "JobDone" }) do
  hook.Add(h, "save." .. h, function() now(h) end)
end
hook.Add("PlayMode", "save.new", function(mode) if mode == "new" then reset() end end)
-- G322 (Kees 2026-12-06 17:07): "New game, tutorial skipped" for players who did it once: a new game in the state the
-- tutorial ends in (the contract signed, the waiver's yard access, the foreman's list done and him gone; the basic
-- hammer and the magnet, as a new game has), started where B.save.skipTo says (the town). The free pickup
-- (S.vehicles.pickup) waits for the garage (G308). What you can edit: B.save.skipTo.
local function skipTutorial()
  reset()
  local steps = shared.foreman and shared.foreman.steps or {}
  S.introDone, S.yardAccess, S.foremanGone = true, true, true
  S.tutorial, S.tutorialV = #steps + 3, 5
  S.vehicles = S.vehicles or {}
  S.vehicles.pickup = true
  hook.Run("TutorialSkipped")
  now("tutorial skipped")
  print("save.lua: a new game with the tutorial skipped")
  if SV.skipTo then hook.Run("PlayMode", SV.skipTo) end
end
hook.Add("PlayMode", "save.skip", function(mode) if mode == "skip" then skipTutorial() end end)
shared.skipTutorial = skipTutorial -- tests
-- The menu's Play again (main.cpp): the scripts are about to run again, so the progress is written first.
hook.Add("LevelRestart", "save.restart", function() now("level restart") end)
local clock = 0
hook.Add("Think", "save.clock", function(dt)
  played = played + dt
  clock = clock + dt
  if clock >= (SV.every or 60) then
    clock = 0
    now()
  end
end)
shared.save = { now = now, reset = reset }
