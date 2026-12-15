-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- health.lua: each person's health (design/05: 100, a goofy party game).
--
--   shared.cb.health(who)            -> health left (who: "p1", "p2")
--   shared.cb.hurt(who, amount, why [, from, by]) takes health; at 0 you are knocked out (hook "CbPlayerOut" (who, by):
--                                    by = who did it, nil for nobody; the scoreboard counts it, G589)
--                                    and start again at your base, protected
-- Hook "CbHurt" (who, amount, why, left) tells the others (the HUD flashes).
-- The barbed wire hurts (wire.lua), and so do slaps and blasts (slap.lua,
-- design/05 numbers; explosives hurt everyone in reach, the blaster too, D48). Flying wall
-- stones knock you out without taking health (knockout.lua).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local match = assert(shared.cb.file("match"))
local FULL = match.health or 100

shared.cb = shared.cb or {}
local health = { p1 = FULL, p2 = FULL, p3 = FULL, p4 = FULL } -- (players 2 to 4: G517 local players)
-- G577 (Kees 10 Dec 22:27: Mia "respawns by parachute, not inside the base"): knocked out, you come back down by
-- parachute in front of your base's gate (ally.lua's drops), no input until you land, protected the whole way.
-- Inspector > Game settings > Respawn
local RESPAWN = tune.table("respawn", {
  CHUTE = 1, -- 1: back in by parachute; 0: at once at the base's spawn (the old way)
  OUT_M = 6, -- m in front of the gate it lands
  HEIGHT = 16, -- m it starts above the ground
  SPEED = 5, -- m/s it comes down
  -- Kees 15 Dec 21:35: "the characters should be holding like the handles of the parachute itself": 1 = you hang upright
  -- under it, both hands up on its handles (player.reach), HANDLE_W m apart, HANDLE_Y m over your feet (the canopy's
  -- foot is 2 m up, ally.lua); 0: lying under it (before)
  HANDLES = 1,
  HANDLE_W = 0.5,
  HANDLE_Y = 1.95,
}, "Respawn")
local function chuteBack(who, person, base)
  local gate = base.gate
  local spot = gate and gate.pos and (gate.pos + gate.out * RESPAWN.OUT_M) or base.spawn
  if nav and nav.ready and nav.ready() and nav.nearest then spot = nav.nearest(spot) or spot end
  local hang = RESPAWN.HANDLES == 1 and person.reach ~= nil
  if not hang then person.down(true) end
  if person.loseGrip then person.loseGrip() end
  local said = false
  shared.cb.airDrop {
    at = spot, height = RESPAWN.HEIGHT, speed = RESPAWN.SPEED, team = person.team,
    follow = function(pos)
      -- (a slap's knockout keeps the body until it gets up: it rides the chute after that)
      if not (shared.cb.isDown and shared.cb.isDown(who)) then
        if not hang then person.down(true) end
        person.teleport(pos, gate and gate.out or nil)
        if hang then
          local out = gate and gate.out and Vec(gate.out.x, 0, gate.out.z) or Vec(0, 0, 1)
          out = out:length() > 1e-3 and out:normalized() or Vec(0, 0, 1)
          local side = Vec(-out.z, 0, out.x) * (RESPAWN.HANDLE_W / 2)
          local top = pos + Vec(0, RESPAWN.HANDLE_Y, 0)
          person.reach(top + side, { hand = "right", hold = 0.15, weight = 1 })
          person.reach(top - side, { hand = "left", hold = 0.15, weight = 1 })
          if not said then said = true; print(string.format("health: %s hangs on the parachute's handles", who)) end
        end
      end
    end,
    onLand = function(pos)
      -- stood up first, so the engine's spawn guard checks the landing spot (it skips a body that is down, G577)
      if not (shared.cb.isDown and shared.cb.isDown(who)) then person.down(false) end
      person.teleport(pos, gate and gate.out or nil)
      if shared.cb.protect then shared.cb.protect(who) end
      print(string.format("health: %s landed back at %.1f %.1f", who, pos.x, pos.z))
    end,
  }
end

shared.cb.health = function(who) return health[who] or FULL end
shared.cb.healthFull = function() return FULL end -- (hud.lua's health bar)

shared.cb.hurt = function(who, amount, why, from, by)
  if not health[who] or amount <= 0 then return end
  health[who] = math.max(0, health[who] - amount)
  hook.Run("CbHurt", who, amount, why, health[who])
  if health[who] > 0 then return end
  -- knocked out: back home, full health, spawn protection
  local person = shared.cb.people and shared.cb.people[who]
  local base = person and shared.cb.bases and shared.cb.bases[person.team]
  print(string.format("health: %s knocked out (%s); back at the %s base", who, why or "?", person and person.team or "?"))
  hook.Run("CbPlayerOut", who, by)
  -- shot dead: the toy falls apart where it stood (toy_break.lua, Kees 9 Dec)
  if (why == "a shot" or why == "a headshot") and shared.cb.toyBreak then shared.cb.toyBreak(who, from) end
  if shared.cb.dropCarried then shared.cb.dropCarried(who) end
  -- your items fall where you went down (the lobby's "Drop items on death", on to start with)
  local setup = shared.cb.setup
  if (not setup or setup.drop_on_death ~= false) and shared.cb.dropAll then shared.cb.dropAll(who) end
  if base and RESPAWN.CHUTE == 1 and shared.cb.airDrop then chuteBack(who, person, base)
  elseif base then person.teleport(base.spawn, base.gate.out) end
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
