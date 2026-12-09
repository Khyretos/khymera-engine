-- protect_look.lua: spawn protection shown on the character, not as a countdown (Kees).
-- While someone is protected (rules.lua's shared.cb.protectedFor > 0) their body is slightly
-- see-through and pulses between more and less see-through; the moment it ends it is fully
-- solid again, in its own colours (opacity only: the tint is never touched).
-- Every player (shared.cb.people) and the rival (shared.cb.rivalBody, rival.lua).
-- The rules themselves (how long, attacking ends it) stay in rules.lua.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local K = tune.table("protect_look", { -- Inspector > Game settings > Spawn protection look (Kees 2026-12-06 editor-first)
  LOW = 0.5, -- opacity at the pulse's most see-through (0.3 left the body almost gone)
  HIGH = 0.85, -- and at its least
  PULSE_HZ = 2.5, -- pulses a second
}, "Spawn protection look")

local faded = {}             -- who -> the instance we made see-through (so we make that one solid again)
shared.cb = shared.cb or {}
shared.cb.protectLook = {}   -- who -> the opacity set last (1 = solid), to check the effect from the editor
local seen = shared.cb.protectLook

local function solid(who)
  local inst = faded[who]
  if inst then pcall(models.opacity, inst, 1) end
  faded[who] = nil
  seen[who] = 1
end

local function look(who, inst, now)
  local left = shared.cb.protectedFor and shared.cb.protectedFor(who) or 0
  if left > 0 and inst then
    if faded[who] and faded[who] ~= inst then solid(who) end -- a new body (skin change): the old one solid
    local wave = 0.5 + 0.5 * math.sin(now * K.PULSE_HZ * 2 * math.pi)
    local a = K.LOW + (K.HIGH - K.LOW) * wave
    if pcall(models.opacity, inst, a) then faded[who] = inst; seen[who] = a end
  elseif faded[who] then
    solid(who)
  end
end

-- Under the game's menu (the title before Play, pause) Think stops: a body left mid-pulse stayed dotted behind the
-- title (Kees's PC 2026-11-30). So everyone is solid while the menu is up, and the pulse picks up again after.
local function allSolid() for who in pairs(faded) do solid(who) end end
hook.Add("Menu", "cb.protect_look", function(open) if open then allSolid() end end)

hook.Add("Think", "cb.protect_look", function()
  local cbs = shared.cb
  if not cbs then return end
  if ui and ui.menuOpen and ui.menuOpen() then allSolid() return end
  local now = khy.time()
  for id, person in pairs(cbs.people or {}) do
    if person.playing() then
      look(id, person.body and person.body(), now)
    elseif faded[id] then
      solid(id)
    end
  end
  look("rival", cbs.rivalBody, now)
end)

-- when this script is saved again or the game stops, nobody stays see-through
hook.Add("Shutdown", "cb.protect_look", allSolid)

print(string.format("protect_look: protected bodies pulse between %.0f%% and %.0f%% solid, %.1f times a second",
  K.LOW * 100, K.HIGH * 100, K.PULSE_HZ))
