-- zone_door.lua: a trigger zone. Stand on the green square and the door
-- opens; step off and it shuts two seconds later. The zone tells you when
-- the player goes in and comes out: no per-frame test.
-- (docs/cookbook/gameplay.md, docs/ZONES.md)

local DOOR_AT = Vec(0, 1.25, -2)

physics.box { pos = Vec(0, 0.01, 2), size = Vec(2, 0.02, 2), color = Vec(0.3, 0.9, 0.4), static = true }
-- The wall with a gap for the door.
physics.box { pos = Vec(-2.25, 1.25, -2), size = Vec(2.5, 2.5, 0.3), color = Vec(0.5, 0.5, 0.55), static = true }
physics.box { pos = Vec(2.25, 1.25, -2), size = Vec(2.5, 2.5, 0.3), color = Vec(0.5, 0.5, 0.55), static = true }

local door = nil
local function setDoor(closed)
  if closed and not door then
    door = physics.box { pos = DOOR_AT, size = Vec(2, 2.5, 0.2), color = Vec(0.6, 0.4, 0.25), static = true }
  elseif not closed and door then
    physics.remove(door)
    door = nil
  end
end
setDoor(true)

-- The zones watch what you tell them to: the player of this game is wherever player.position() says.
zone.track("player", 1, function() return player.position() end)

-- A box over the green square: two wide, three tall, two deep.
zone.add {
  name = "door pad", pos = Vec(0, 1, 2), size = Vec(2, 3, 2), who = "player",
  onEnter = function()
    timer.Remove("zone.close")             -- cancel a pending close
    setDoor(false)
    print("Door open")
  end,
  onLeave = function()
    timer.Create("zone.close", 2, 1, function() setDoor(true) end)
  end,
}
