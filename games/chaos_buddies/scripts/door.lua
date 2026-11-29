-- door.lua: the person door in each base's gate (Kees 2026-11-23, D42).
--
-- The door is shut at the start. Your team opens and closes it with E (pad
-- Y) from either side; the other team can't. Left open, anyone walks in;
-- shut, the only way into a base is a hole blown in its outer wall. It
-- slides sideways, behind the gate leaf, when it opens.
--
-- For the other scripts, in shared.cb.door:
--   isOpen(team), set(team, open), pos(team)
-- (rival.lua opens its own door when it passes and keeps yours in its
-- navmesh as a wall while it is shut.)

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("door.lua: no bases yet (arena.lua failed?)")
  return
end

local STEEL = Vec(0.36, 0.4, 0.45)
local REACH = 2.0
local doors = {} -- team -> {base, open, body, button}

local function label(d) return d.open and "Close door" or "Open door" end

local function place(d)
  if d.body then physics.remove(d.body) end
  local door = d.base.door
  -- open: slid along the gate, a hand's width outside the leaf so they don't touch
  local at = d.open and (door.pos + door.slide * door.width + d.base.gate.out * 0.14) or door.pos
  d.body = physics.box { pos = at, size = door.size, color = STEEL, static = true }
  d.relabel = true -- in this script's own hook: buttons belong to the script that placed them
end

local function set(team, open)
  local d = doors[team]
  if not d or d.open == open then return end
  d.open = open
  -- moved in this script's own hook (below): a body can only be removed by the script that
  -- made it, and set() is also called from rival.lua's hook
  d.replace = true
  if audio then audio.impact(d.base.door.pos, "Metal", 0.4) end
end

for team, base in pairs(bases) do
  if not base.door then
    print("door.lua: " .. team .. " has no door in the level (a shape named \"" .. team .. " door\")")
  else
  local d = { team = team, base = base, open = false }
  doors[team] = d
  -- placed a moment after loading: the rival's navmesh is built from the
  -- static bodies there at load time, and a door baked into it would stay
  -- shut for paths even when open (rival.lua blocks your shut door itself)
  timer.Simple(0.2, function() place(d) end)
  -- player 1 (red) gets the engine button on the red door only: an enemy can't open it
  if button and team == shared.cb.people.p1.team then
    d.button = button.add { pos = base.door.pos, label = label(d), reach = REACH, press = function() set(team, not d.open) end }
    -- its white outline while the prompt shows (outline.lua): the door where it is, shut or slid open
    shared.cb.outlineShapes = shared.cb.outlineShapes or {}
    shared.cb.outlineShapes[d.button] = function()
      local door = d.base.door
      local at = d.open and (door.pos + door.slide * door.width + d.base.gate.out * 0.14) or door.pos
      return at, door.size * 0.5, 0
    end
  end
  end
end

-- player 2's E (its own door only; player 1's goes through the button)
hook.Add("Think", "cb.door.p2", function()
  for _, d in pairs(doors) do
    if d.replace then d.replace = nil; place(d) end
    if d.relabel and d.button then button.label(d.button, label(d)) end
    d.relabel = nil
  end
  -- empty hands and a crate in reach: E picks the crate up (crates.lua), so the door's
  -- button steps aside; with a crate in your arms the door works and you keep the crate
  local p1 = shared.cb.people.p1
  local rd = p1 and doors[p1.team]
  if rd and rd.button and button.enabled then
    local wanted = not (shared.cb.crateInReach and shared.cb.crateInReach(p1))
    if rd.enabledNow ~= wanted then button.enabled(rd.button, wanted); rd.enabledNow = wanted end
  end
  shared.cb.each(function(person)
    if person.id == "p1" or not person.pressed("interact") then return end
    local d = doors[person.team]
    if shared.cb.crateInReach and shared.cb.crateInReach(person) then return end
    if d and (person.pos() - d.base.door.pos):length() < REACH + 0.6 then set(person.team, not d.open) end
  end)
end)

shared.cb.door = {
  isOpen = function(team) return doors[team] ~= nil and doors[team].open end,
  set = set,
  -- is this engine button a door's? (crates.lua: the door doesn't block picking up a crate)
  isButton = function(id)
    for _, d in pairs(doors) do if d.button == id then return true end end
    return false
  end,
  -- does E work this person's own door right now? (crates.lua keeps the crate in the arms then)
  inReach = function(person)
    local d = doors[person.team]
    if not d then return false end
    if person.id == "p1" then return d.button ~= nil and button.near() == d.button end
    return (person.pos() - d.base.door.pos):length() < REACH + 0.6
  end,
  pos = function(team) return bases[team].door and bases[team].door.pos or bases[team].gate.pos end,
}

print("door: a shut person door in each gate (E opens and closes your own)")
