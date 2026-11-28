-- 01_state.lua: the player's progress: money, level, stats, tools (docs/SPEC.md M10 saves it).
-- Every script reads and changes shared.state; nothing else keeps a copy.
-- Kept across a script reload (shared survives it), made fresh on a new game.

local B = shared.balance
if not shared.state then
  local s = {}
  for k, v in pairs(B.start) do s[k] = v end
  s.tools = { claw = true } -- what you own; the shop (M7) adds to it
  s.tool = "claw"           -- what is in your hands
  s.energy = B.staminaMax(s.stamina) -- the stamina bar now
  s.points = 0              -- level-up points not spent yet (hud.lua)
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
