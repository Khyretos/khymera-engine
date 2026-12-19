-- stamina.lua: stamina (G575, Kees 10 Dec 22:24: "a stamina bar below the health, a little thunder icon and a yellow bar,
-- because otherwise running is too powerful"). Sprinting drains it; it comes back a moment after you stop; empty, the
-- sprint button only runs (person.noSprint "stamina") until it is back to RESTART. The bar: hud.lua (shared.cb.stamina).
--   shared.cb.stamina(pid) -> share 0..1, tired (true while too low to sprint)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet

local S = tune.table("stamina", {
  MAX = 100,          -- points
  DRAIN = 22,         -- points a second while sprinting (about 4.5 s from full)
  REGEN = 18,         -- points a second back while not sprinting
  REGEN_DELAY = 0.8,  -- s after the last sprint before it comes back
  RESTART = 30,       -- points it must be back to before you can sprint again once empty
  SPRINT_MPS = 6.4,   -- m/s on the ground that counts as a sprint (run 5, sprint 8: Kees 12 Dec; was 4.4 over a 3.6 run)
}, "Stamina")

local left, tired, lastPos, lastSprint, speed = {}, {}, {}, {}, {}
shared.cb.stamina = function(pid)
  return (left[pid] or S.MAX) / math.max(1, S.MAX), tired[pid] == true
end

hook.Add("Think", "cb.stamina", function(dt)
  dt = math.min(dt or khy.dt(), 0.1)
  if dt <= 0 then return end
  local now = khy.time()
  shared.cb.each(function(person)
    local id = person.id
    left[id] = left[id] or S.MAX
    local here = person.pos()
    local was = lastPos[id]
    lastPos[id] = here
    if was then
      local v = Vec(here.x - was.x, 0, here.z - was.z):length() / dt
      speed[id] = (speed[id] or v) * 0.8 + v * 0.2
    end
    -- shared.cb.scriptSprint[id]: a script's sprint (player.steer fast in a proof run) counts as the button held
    -- (G575, BUILD 1bad4bd02: the proof sprinted at 8 m/s with no button down and the bar stayed full)
    local button = person.held("sprint") or (shared.cb.scriptSprint and shared.cb.scriptSprint[id]) == true
    -- (Kees 16 Dec 00:33: holding a crate the sprint button drained stamina while the pace stayed the carry pace): no
    -- sprint, no drain, while anything is in your arms
    local carrying = person.carry and person.carry() ~= nil
    local sprinting = button and not carrying and (speed[id] or 0) >= S.SPRINT_MPS and not tired[id]
    if sprinting then
      left[id] = math.max(0, left[id] - S.DRAIN * dt)
      lastSprint[id] = now
      if left[id] <= 0 then
        tired[id] = true
        if person.noSprint then person.noSprint("stamina", true) end
        print(string.format("stamina: %s is out of breath", id))
      end
    elseif now - (lastSprint[id] or -10) >= S.REGEN_DELAY then
      left[id] = math.min(S.MAX, left[id] + S.REGEN * dt)
    end
    if tired[id] and left[id] >= S.RESTART then
      tired[id] = nil
      if person.noSprint then person.noSprint("stamina", false) end
    end
  end)
end)
