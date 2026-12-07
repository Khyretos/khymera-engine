-- dev_console.lua: KD's own commands in the engine's dev console (G347, Kees 2026-12-07 00:06-00:07 NL: "build a
-- console window ... scenes from a tutorial, superpower moment, max level, everything unlocked ... infinite lives,
-- infinite health"). The console is the engine's (Shift+` in a dev build, never in an exported game; docs/SCRIPTING.md
-- "console"); this only registers commands. Without it (an older engine) the file does nothing.
--   kd_tutorial [step]   the foreman's work order from step N (1 = the start)
--   kd_intro             the contractor's intro again on the next start (and the waiver)
--   kd_max_level         level B.maxLevel, its points and skill points
--   kd_unlock_all        every tool owned and carried, every skill, the yard and every yard level
--   kd_superpower        the super skills (the lab's stone moment is not built yet: it says so)
--   kd_money [amount]    money (default 10000)
--   kd_stamina           stamina always full (the flag infinite_stamina; KD has no health to lose)
--   kd_reset             a fresh game now (also the engine's reset_progress, through the ResetProgress hook)
--   kd_character [n]     play as character n (its own level, money, tools; G323), no n: which one plays
--   kd_bake [file]       after the meteorite: the wreck baked to assets/baked/house_aftermath.json (G331, loaded at start after)
local con = rawget(_G, "console")
if type(con) ~= "table" or not con.command then return end
local B = shared.balance
local S = shared.state

local function say(text)
  if con.print then con.print(text) else print("dev_console.lua: " .. text) end
end
-- a command's words: the engine passes a list of strings (or one string); either works
local function word(args, i)
  if type(args) == "table" then return args[i] end
  if type(args) == "string" then
    local k = 0
    for w in args:gmatch("%S+") do k = k + 1; if k == i then return w end end
  end
  return nil
end
local function save() if shared.save and shared.save.now then shared.save.now() end end

con.command("kd_tutorial", "The foreman's work order from step N (default 1, the start)", function(args)
  local steps = shared.foreman and shared.foreman.steps or {}
  local n = math.max(1, math.min(#steps > 0 and #steps or 1, math.floor(tonumber(word(args, 1)) or 1)))
  S.tutorial = n
  S.foremanGone = nil
  local did = shared.foreman and shared.foreman.did
  if did then for k in pairs(did) do did[k] = nil end end
  if shared.foreman and shared.foreman.show then shared.foreman.show() end
  save()
  say(("work order at step %d of %d: %s"):format(n, #steps, steps[n] and steps[n].task or "?"))
end)

con.command("kd_intro", "The contractor's intro (and the waiver) again on the next start", function()
  S.introDone = nil
  S.yardAccess = nil
  save()
  say("the intro plays on the next start (turn off Game settings > save freshStart to keep this over a restart)")
end)

con.command("kd_max_level", "Level " .. tostring(B.maxLevel) .. " with its stat and skill points", function()
  local from = S.level or 1
  for n = from, B.maxLevel - 1 do
    S.points = (S.points or 0) + (B.pointsPerLevel or 0)
    S.skillPoints = (S.skillPoints or 0) + (B.skillPointsPerLevel or 0)
    hook.Run("LevelUp", n + 1)
  end
  S.level, S.xp = B.maxLevel, 0
  save()
  say(("level %d (was %d)"):format(S.level, from))
end)

local function unlockSkills(onlySuper)
  local n = 0
  for _, sk in ipairs(B.skills or {}) do
    if not onlySuper or tostring(sk.id):find("super") or tostring(sk.branch or ""):lower():find("super") then
      if not S.skills[sk.id] then S.skills[sk.id] = true; n = n + 1 end
    end
  end
  return n
end

con.command("kd_unlock_all", "Every tool (owned and carried), every skill, the yard and its levels", function()
  local tools = 0
  for _, t in ipairs(B.tools or {}) do
    if t.id and not S.owned[t.id] then S.owned[t.id] = true; tools = tools + 1 end
    if t.id then S.tools[t.id] = true end
  end
  local skills = unlockSkills(false)
  S.yardAccess = true
  local top = 0
  for _, y in ipairs(B.yardLevels or {}) do top = math.max(top, y.level or 0) end
  if top > 0 then S.yardLevel = top end
  hook.Run("ToolsChanged")
  save()
  say(("unlocked %d tools, %d skills, yard level %d"):format(tools, skills, top))
end)

con.command("kd_superpower", "The super skills (the lab stone's moment is not in the game yet)", function()
  local n = unlockSkills(true)
  save()
  say(("%d super skills unlocked; the underground lab and its stone are not built yet, so there is no scene to jump to"):format(n))
end)

con.command("kd_money", "Money (default 10000)", function(args)
  local amount = tonumber(word(args, 1)) or 10000
  S.money = (S.money or 0) + amount
  save()
  say(("money $%.2f"):format(S.money))
end)

-- the engine's flags (console.flag): on while set with "flag infinite_stamina" or this command
local function flagOn(name)
  if not con.flag then return false end
  local ok, on = pcall(con.flag, name)
  return ok and on == true
end
con.command("kd_stamina", "Stamina always full (flag infinite_stamina; KD has no health or lives)", function()
  if con.run then con.run("flag infinite_stamina") end
  say("infinite stamina: " .. (flagOn("infinite_stamina") and "on" or "off (type: flag infinite_stamina)"))
end)
hook.Add("Think", "devConsole.stamina", function()
  if flagOn("infinite_stamina") or flagOn("infinite_health") then S.energy = B.staminaMax(S.stamina) end
end)

local function reset()
  local keep = {}
  for k, v in pairs(S) do keep[k] = v end
  for k in pairs(S) do S[k] = nil end
  shared.freshState(S)
  S.hotbar = keep.hotbar or S.hotbar -- (the hot bar's own slots stay: tools_bar.lua keeps them)
  if shared.foreman and shared.foreman.did then for k in pairs(shared.foreman.did) do shared.foreman.did[k] = nil end end
  hook.Run("ToolsChanged")
  save()
  say("progress reset: a fresh game (level 1, $0, the hammer)")
end
con.command("kd_reset", "A fresh game now: level 1, no money, the hammer", reset)
hook.Add("ResetProgress", "devConsole.reset", reset)

con.command("kd_bake", "After the meteorite: bake the wreck to assets/baked/house_aftermath.json (loaded at start from then on)", function(args)
  local H = shared.meteorHouse
  if not (H and H.bake) then say("no meteorite house in this level") return end
  if not H.smashed then say("the meteorite hasn't come down yet: wait for it, then kd_bake") return end
  local n, why = H.bake(word(args, 1))
  say(n and ("baked %s breakables"):format(tostring(n)) or ("not baked: " .. tostring(why)))
end)

con.command("kd_character", "Play as character N: its own level, money and tools (only the tutorial skip carries over)", function(args)
  local n = tonumber(word(args, 1))
  local P = shared.profile or {}
  if not n then say(("character %d plays (tutorial done once: %s)"):format(P.character or 1, P.tutorialDone and "yes" or "no")) return end
  if not (shared.save and shared.save.character) then say("no saves in this build") return end
  local had = shared.save.character(n)
  say(("character %d: %s"):format(math.floor(n), had and "progress loaded" or "a fresh start"))
end)
