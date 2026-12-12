-- door.lua: the person door in each base's gate (Kees 2026-11-23, D42).
--
-- The door is shut at the start. Your team opens and closes it with E (pad
-- Y) from either side; the other team can't. Left open, anyone walks in;
-- shut, the only way into a base is a hole blown in its outer wall.
-- It is hinged (Kees: a real hinged door): opening, it swings out of the base (K.OUTWARD; into it before 2026-12-09) on
-- its hinge side, driven by the hinge's motor, and stays a real body you can
-- bump; shut and settled it is a fixed slab again, so it can't be pushed in.
--
-- For the other scripts, in shared.cb.door:
--   isOpen(team), set(team, open), pos(team)
-- (rival.lua opens its own door when it passes and keeps yours in its
-- navmesh as a wall while it is shut.)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("door.lua: no bases yet (arena.lua failed?)")
  return
end

local STEEL = Vec(0.36, 0.4, 0.45)
local K = tune.table("door", { -- Inspector > Game settings > Door (Kees 2026-12-06 editor-first)
  REACH = 2.0,
  SWING = 95, -- degrees open
  TORQUE = 4000, -- N·m: enough to swing it, not to fling a person
  GAP = 0.03, -- m kept clear of the frame on each side (touching it, the hinge shook)
  BOTTOM = 0.16, -- m clear under the swinging leaf (PC check 10 Dec: at 0.015 it dragged on the raised street slab
                 -- outside the gate and stuck 13 degrees open; 0.16 swung fully open)
  OUTWARD = 1, -- 1: the door swings out of the base (Kees 2026-12-09: "door should open outwards"), 0: into it
}, "Door")
local doors = {} -- team -> {base, open, body, button}

local function label(d) return d.open and "Close door" or "Open door" end

-- The hinge: on the door's -slide edge, about the up axis; the swing's sign takes it into the base.
local function hingeOf(d)
  local door = d.base.door
  local hinge = door.pos - door.slide * (door.width / 2)
  local s, inward = door.slide, d.base.gate.out * (K.OUTWARD > 0.5 and 1 or -1) -- the way it swings (named from when it was always in)
  local turned = Vec(s.z, 0, -s.x) -- slide turned +90 degrees about up
  return hinge, (turned.x * inward.x + turned.z * inward.z) > 0 and 1 or -1
end

-- the door's turn now, degrees about up (the outline follows it)
local function angleOf(d) return d.joint and physics.jointValue(d.joint) or 0 end

local function clear(d)
  if d.joint then physics.removeJoint(d.joint) end
  if d.body then physics.remove(d.body) end
  d.joint, d.body = nil, nil
end

local function place(d)
  local door = d.base.door
  if d.open or d.swinging then
    if not d.joint then
      -- from shut: a moving slab on a hinge where the fixed one was
      clear(d)
      -- (door.size is the door's own, square to its base: a base turned off square, G506, turns it by door.turn)
      local own = door.size.x >= door.size.z and Vec(1, 0, 0) or Vec(0, 0, 1)
      local narrower = own * (2 * K.GAP)
      -- only the bottom comes up (the width stays): the leaf from BOTTOM over the floor to GAP / 2 under the frame's top
      local sz = door.size - narrower - Vec(0, K.BOTTOM + K.GAP / 2, 0)
      local at = door.pos + Vec(0, (K.BOTTOM - K.GAP / 2) / 2, 0)
      d.body = physics.box { pos = at, size = sz, yaw = door.turn or 0, color = STEEL, density = 250 }
      local hinge = hingeOf(d)
      d.joint = physics.joint { type = "hinge", a = d.body, pos = hinge, axis = Vec(0, 1, 0), min = -K.SWING - 5, max = K.SWING + 5 }
    end
    local _, sign = hingeOf(d)
    if d.joint then physics.motor(d.joint, "position", d.open and sign * K.SWING or 0, K.TORQUE) end
  else
    clear(d)
    d.body = physics.box { pos = door.pos, size = door.size, yaw = door.turn or 0, color = STEEL, static = true }
  end
  d.relabel = true -- in this script's own hook: buttons belong to the script that placed them
end

local function set(team, open)
  local d = doors[team]
  if not d or d.open == open then return end
  d.open = open
  d.swinging = true -- until it has swung shut (then it is made fixed again) or open
  -- moved in this script's own hook (below): a body can only be removed by the script that
  -- made it, and set() is also called from rival.lua's hook
  d.replace = true
  shared.cb.sfx("metal_hit", d.base.door.pos, 0.4, "Metal")
  hook.Run("CbDoor", team, open) -- (online.lua: the same door on the other PCs)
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
  -- player 1 gets the engine button on its own team's door only: an enemy can't open it (both doors
  -- have one, the other team's is off: online, a joiner's player 1 plays blue)
  if button then
    d.button = button.add { pos = base.door.pos, label = label(d), reach = K.REACH, press = function() set(team, not d.open) end }
    -- its white outline while the prompt shows (outline.lua): the door where it is, shut or slid open
    if callout and button.prompt then button.prompt(d.button, false) end -- the pickup callout says it
    shared.cb.outlineShapes = shared.cb.outlineShapes or {}
    shared.cb.outlineShapes[d.button] = function()
      local door = d.base.door
      local what = d.open and "Close" or "Open" -- (4th and 5th: the pickup callout's name and action, outline.lua)
      if d.body and d.joint and physics.valid(d.body) then return physics.position(d.body), door.size * 0.5, angleOf(d) + (door.turn or 0), "Door", what end
      return door.pos, door.size * 0.5, door.turn or 0, "Door", what
    end
  end
  end
end

-- player 2's E (its own door only; player 1's goes through the button)
hook.Add("Think", "cb.door.p2", function()
  for _, d in pairs(doors) do
    if d.replace then d.replace = nil; place(d) end
    -- swung shut: fixed again (locked); swung open: it stays on its hinge, held open by the motor
    if d.swinging and d.joint then
      local a = math.abs(angleOf(d))
      if not d.open and a < 2 then d.swinging = false; place(d)
      elseif d.open and a > K.SWING - 5 then d.swinging = false end
    end
    if d.relabel and d.button then button.label(d.button, label(d)) end
    d.relabel = nil
  end
  -- empty hands and a crate in reach: E picks the crate up (crates.lua), so the door's
  -- button steps aside; with a crate in your arms the door works and you keep the crate
  local p1 = shared.cb.people.p1
  for team, d in pairs(doors) do
    if d.button and button.enabled then
      local wanted = p1 ~= nil and team == p1.team and not (shared.cb.crateInReach and shared.cb.crateInReach(p1))
      if d.enabledNow ~= wanted then button.enabled(d.button, wanted); d.enabledNow = wanted end
    end
  end
  shared.cb.each(function(person)
    if person.id == "p1" or not person.pressed("interact") then return end
    if (shared.cb.inShop and shared.cb.inShop(person.id)) or (shared.cb.ringOpen and shared.cb.ringOpen(person.id)) then return end -- the shop has Y (items.lua)
    local d = doors[person.team]
    if shared.cb.crateInReach and shared.cb.crateInReach(person) then return end
    if d and (person.pos() - d.base.door.pos):length() < K.REACH + 0.6 then set(person.team, not d.open) end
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
    return (person.pos() - d.base.door.pos):length() < K.REACH + 0.6
  end,
  pos = function(team) return bases[team].door and bases[team].door.pos or bases[team].gate.pos end,
}

print("door: a shut person door in each gate (E opens and closes your own)")
