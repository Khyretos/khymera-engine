-- wire_door.lua: a door wired to a button. The button is a trigger zone (a named zone
-- is a thing: it fires onEnter and onLeave), the door is a thing with two inputs.
-- The wires are one line each, the same as the editor's Wires panel writes to wires.json.
-- (docs/WIRES.md, docs/ZONES.md)

physics.box { pos = Vec(0, 0.01, 2), size = Vec(2, 0.02, 2), color = Vec(0.9, 0.3, 0.3), static = true } -- the button, on the floor
physics.box { pos = Vec(-2.25, 1.25, -2), size = Vec(2.5, 2.5, 0.3), color = Vec(0.5, 0.5, 0.55), static = true }
physics.box { pos = Vec(2.25, 1.25, -2), size = Vec(2.5, 2.5, 0.3), color = Vec(0.5, 0.5, 0.55), static = true }

local door = nil
local function setDoor(closed)
  if closed and not door then
    door = physics.box { pos = Vec(0, 1.25, -2), size = Vec(2, 2.5, 0.2), color = Vec(0.6, 0.4, 0.25), static = true }
  elseif not closed and door then
    physics.remove(door)
    door = nil
  end
end
setDoor(true)

zone.track("player", 1, function() return player.position() end)
zone.add { name = "button", pos = Vec(0, 1, 2), size = Vec(2, 3, 2), who = "player" }

-- The door: what it does when it is sent "open" or "close".
wire.thing { name = "door", pos = Vec(0, 1.25, -2),
  inputs = { open = function() setDoor(false) end, close = function() setDoor(true) end } }

-- The wires: standing on the button opens the door, stepping off shuts it a second later.
wire.on("button", "onEnter", function() wire.send("door", "open") end)
wire.on("button", "onLeave", function() timer.Simple(1, function() wire.send("door", "close") end) end)
