-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- health.lua: each person's health (design/05: 100, a goofy party game).
--
--   shared.cb.health(who)            -> health left (who: "p1", "p2")
--   shared.cb.hurt(who, amount, why [, from]) takes health; at 0 you are knocked out
--                                    and start again at your base, protected
-- Hook "CbHurt" (who, amount, why, left) tells the others (the HUD flashes).
-- The barbed wire hurts (wire.lua), and so do slaps and blasts (slap.lua,
-- design/05 numbers; explosives hurt everyone in reach, the blaster too, D48). Flying wall
-- stones knock you out without taking health (knockout.lua).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local match = assert(shared.cb.file("match"))
local FULL = match.health or 100

shared.cb = shared.cb or {}
local health = { p1 = FULL, p2 = FULL }

shared.cb.health = function(who) return health[who] or FULL end

shared.cb.hurt = function(who, amount, why, from)
  if not health[who] or amount <= 0 then return end
  health[who] = math.max(0, health[who] - amount)
  hook.Run("CbHurt", who, amount, why, health[who])
  if health[who] > 0 then return end
  -- knocked out: back home, full health, spawn protection
  local person = shared.cb.people and shared.cb.people[who]
  local base = person and shared.cb.bases and shared.cb.bases[person.team]
  print(string.format("health: %s knocked out (%s); back at the %s base", who, why or "?", person and person.team or "?"))
  -- shot dead: the toy falls apart where it stood (toy_break.lua, Kees 9 Dec)
  if (why == "a shot" or why == "a headshot") and shared.cb.toyBreak then shared.cb.toyBreak(who, from) end
  if shared.cb.dropCarried then shared.cb.dropCarried(who) end
  -- your items fall where you went down (the lobby's "Drop items on death", on to start with)
  local setup = shared.cb.setup
  if (not setup or setup.drop_on_death ~= false) and shared.cb.dropAll then shared.cb.dropAll(who) end
  if base then person.teleport(base.spawn, base.gate.out) end
  health[who] = FULL
  if shared.cb.protect then shared.cb.protect(who) end
end

-- health back (a crate's health drop, crates.lua): up to full; returns what was given
shared.cb.heal = function(who, amount)
  if not health[who] or amount <= 0 then return 0 end
  local before = health[who]
  health[who] = math.min(FULL, health[who] + amount)
  hook.Run("CbHealed", who, health[who] - before, health[who])
  return health[who] - before
end
shared.cb.healthFull = function() return FULL end

print(string.format("health: %d each; at 0 you start again at your base", FULL))
