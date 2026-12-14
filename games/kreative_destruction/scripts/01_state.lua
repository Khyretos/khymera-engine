-- 01_state.lua: the player's progress: money, level, stats, tools, skills (docs/SPEC.md M10: save.lua saves it).
-- Every script reads and changes shared.state; nothing else keeps a copy.
-- Kept across a script reload (shared survives it), made fresh on a new game.

local B = shared.balance
-- The UI's fonts (Kees 2026-11-29, style A+B): Caveat (pencil notes on site), Architects Daughter (blueprints at the
-- base). In ui/fonts with their licences (SIL OFL 1.1).
if ui.font then
  for _, f in ipairs({ "ui/fonts/Caveat-Regular.ttf", "ui/fonts/Caveat-Bold.ttf", "ui/fonts/ArchitectsDaughter-Regular.ttf" }) do
    local ok, why = ui.font(f)
    if not ok then print("01_state.lua: font " .. f .. ": " .. tostring(why)) end
  end
end
-- A fresh start's progress (also what "New game" goes back to: save.lua).
local function fresh(s)
  -- (keys other scripts keep for themselves, like the hot bar's, stay)
  for k, v in pairs(B.start) do s[k] = v end
  s.owned = { hammer = true } -- what you own; the shop adds to it (Kees 2026-12-06: the basic hammer, the claw the first $10 buy)
  s.tools = { hammer = true } -- what you carry on you (Kees 15:43: tools are physical; belt and back, B.loadout): the
                              -- rest of what you own hangs on the base's tool wall (site_base.lua)
  s.magnet = true           -- the belt magnet (nails.lua; Kees 2026-12-06: always on you, not a tool in the hands)
  s.tool = "hammer"         -- what is in your hands
  s.energy = B.staminaMax(s.stamina) -- the stamina bar now
  s.points = 0              -- level-up points not spent yet (hud.lua)
  s.skills = {}             -- skills.lua
  s.skillPoints = B.skillStart or 0
  s.tutorial = 1            -- foreman.lua
  s.hotbar = {}             -- tools_bar.lua: the tool in each slot
  s.hauls = 0               -- pickup loads paid out at the yard (container.lua, G436)
  return s
end
shared.freshState = fresh
-- G323 (Kees 2026-12-06 17:10, decided: a fresh start per character): each character has its own save slot (B.save.slot
-- for character 1, B.save.slot .. "_" .. n for character n: its level, money, yard and tools). Only the profile
-- (B.save.profile: the tutorial done once, cosmetics, which character plays) carries over between characters.
local PROFILE = (B.save or {}).profile or {}
local function slotOf(n)
  local base = (B.save or {}).slot or "progress"
  n = math.max(1, math.floor(tonumber(n) or 1))
  return n > 1 and (base .. "_" .. n) or base
end
shared.saveSlotOf = slotOf
shared.profile = shared.profile or { character = 1 }
local function readInto(s, slot)
  if khy.option("save") == "off" or not (saves and saves.exists and saves.exists(slot)) then return false end
  local data, info = saves.read(slot)
  if type(data) ~= "table" then
    print("01_state.lua: the saved progress can't be read (" .. tostring(info) .. "): a fresh start")
    return false
  end
  for _, k in ipairs((B.save or {}).keys or {}) do if data[k] ~= nil then s[k] = data[k] end end
  s.energy = B.staminaMax(s.stamina)
  s.tools = s.tools or {}
  -- (an older save, from before tools were carried: everything it owned was in s.tools, and is owned now; what
  -- you carry is then trimmed to the belt and back, B.loadout, below)
  if type(s.owned) ~= "table" then s.owned = {}; for id, on in pairs(s.tools) do if on then s.owned[id] = true end end end
  for id, on in pairs(fresh({}).owned) do if on then s.owned[id] = true end end -- the starter tools, in an older save too
  if s.tools.magnet then s.tools.magnet = nil; s.magnet = true end -- (an older save: the magnet was a tool)
  s.owned.magnet = nil
  if s.magnet == nil then s.magnet = true end
  if s.yardAccess == nil and (s.introDone or s.playerName) then s.yardAccess = true end -- signed before the waiver (G315) was in it
  print(("01_state.lua: progress loaded (%s): level %d, $%.2f"):format(slot, s.level or 1, s.money or 0))
  return true
end
shared.readProgress = readInto
if not shared.state then
  local s = fresh({})
  -- M10: what was saved (save.lua) on top; KHY_OPTION_SAVE=off starts fresh and saves nothing (tests).
  local S = B.save or {}
  -- Test builds start fresh every launch (Kees 2026-12-06 23:06: "reset the progress every time so I can start anew"):
  -- a tick box in the editor, Inspector > Game settings > "save freshStart" (on while the game is being made; off
  -- for a release). Progress is still saved, only not read back at the start.
  local freshStart = S.freshStart ~= false
  if tune and tune.flag then freshStart = tune.flag("save.freshStart", freshStart, "save freshStart", "Start every launch from a fresh game (testing). Default in 00_balance.lua B.save.freshStart") end
  if khy.option("freshstart") == "0" then freshStart = false end -- the tick box off, for a test (fresh_start.lua, G354)
  if freshStart then print("01_state.lua: a fresh start (B.save.freshStart: Game settings > save freshStart)") end
  local profile = shared.profile
  if khy.option("save") ~= "off" and saves and saves.exists and saves.exists(PROFILE.slot or "profile") then
    local data = saves.read(PROFILE.slot or "profile")
    if type(data) == "table" then for _, k in ipairs(PROFILE.keys or {}) do if data[k] ~= nil then profile[k] = data[k] end end end
  end
  if not freshStart then readInto(s, slotOf(profile.character)) end
  shared.state = s
end

-- The HUD steps aside while a menu is open (the main menu, pause, settings: hook "Menu") or one of the game's own
-- screens (the congratulations, the computer's shop: shared.setPanel). Each HUD script hides its own card on hook
-- "HudShown" (true = show), and reads shared.hudShown() when it opens it.
local menuOpen = ui.menuOpen and ui.menuOpen() or false
shared.hudShown = function() return not menuOpen and not shared.panelOpen end
local function tell() hook.Run("HudShown", shared.hudShown()) end
hook.Add("Menu", "state.hud", function(open)
  menuOpen = open and true or false
  tell()
end)
shared.setPanel = function(on)
  shared.panelOpen = on or nil
  tell()
end
