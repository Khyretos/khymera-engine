-- window_light.lua: a dark hut lit only through its window. A light
-- portal makes the sky's light inside a room come in through the window,
-- so the room is dim except where the window sees out. (docs/cookbook/world.md)

local wall = Vec(0.62, 0.58, 0.52)
local function block(pos, size) return physics.box { pos = pos, size = size, color = wall, static = true } end

-- A 4 x 4 m hut with its door on the south side and a window facing east.
local C = Vec(-12, 0, 8)
block(C + Vec(0, 3.1, 0), Vec(4.4, 0.2, 4.4))                -- roof
block(C + Vec(0, 1.5, -2.1), Vec(4.4, 3, 0.2))               -- north wall
block(C + Vec(-2.1, 1.5, 0), Vec(0.2, 3, 4.4))               -- west wall
block(C + Vec(-1.4, 1.5, 2.1), Vec(1.6, 3, 0.2))             -- south wall, left of the door
block(C + Vec(1.4, 1.5, 2.1), Vec(1.6, 3, 0.2))              -- right of the door
block(C + Vec(0, 2.6, 2.1), Vec(1.2, 1, 0.2))                -- over the door
-- The east wall, with a window hole 1.2 m wide and 1 m tall (1.2 to 2.2 m up).
block(C + Vec(2.1, 0.6, 0), Vec(0.2, 1.2, 4.4))              -- under the window
block(C + Vec(2.1, 2.65, 0), Vec(0.2, 0.9, 4.4))             -- over it
block(C + Vec(2.1, 1.7, -1.4), Vec(0.2, 1, 1.6))             -- beside it
block(C + Vec(2.1, 1.7, 1.4), Vec(0.2, 1, 1.6))

-- The portal sits in the window hole and points into the room.
local id, why = portal.add {
  pos = C + Vec(2.1, 1.7, 0), normal = Vec(-1, 0, 0), width = 1.2, height = 1,
  room = { min = C + Vec(-2, 0, -2), max = C + Vec(2, 3, 2) },
}
print(id and "The hut is lit through its window" or ("No portal: " .. tostring(why)))
-- How much sky light gets in anyway, bouncing round the room (0..1).
portal.leak(0.1)
