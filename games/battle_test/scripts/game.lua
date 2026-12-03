-- game.lua: the Battle Test's level. It is the starter game's level (the base world: the floor, the stairs, the
-- fence, the walls to hang from, the crates) made wider, 60 m square, so there is room to walk round the trainee
-- and to let it step through its cuts. Edit and save this file while the game runs: it reloads by itself.
--
-- The trainee, its weapons and the keys are in scripts/trainee.lua.

-- Sound materials by name: M.Stone, M.Wood, M.Metal, ... (the engine plays
-- an impact sound when bodies with a material hit something).
local M = audio and audio.materials() or {}

-- A static box: part of the level. `size` is the full size in metres.
local function block(pos, size, color, material)
  return physics.box { pos = pos, size = size, color = color, material = material or M.Stone or 0, static = true }
end

-- The ground and four low walls around it (the starter level's are 40 m; these are 60).
local WIDE = 60
block(Vec(0, -0.25, 0), Vec(WIDE, 0.5, WIDE), Vec(0.36, 0.42, 0.36))
local wall = Vec(0.55, 0.52, 0.48)
block(Vec(0, 0.5, -WIDE / 2), Vec(WIDE, 1, 0.5), wall)
block(Vec(0, 0.5, WIDE / 2), Vec(WIDE, 1, 0.5), wall)
block(Vec(-WIDE / 2, 0.5, 0), Vec(0.5, 1, WIDE), wall)
block(Vec(WIDE / 2, 0.5, 0), Vec(0.5, 1, WIDE), wall)

-- Stairs up to a platform: the character climbs 25 cm steps by itself.
local accent = Vec(0.85, 0.55, 0.25)
for step = 0, 7 do
  local h = 0.25 * (step + 1)
  block(Vec(-6, h / 2, -2 - step * 0.4), Vec(3, h, 0.4), accent)
end
block(Vec(-6, 1, -6.2), Vec(3, 2, 2.4), wall)

-- A fence to vault (press jump in front of it) and a block to climb.
block(Vec(4, 0.5, -3), Vec(3, 1, 0.2), Vec(0.75, 0.62, 0.35), M.Wood)
block(Vec(4, 0.7, -8), Vec(3, 1.4, 1.5), Vec(0.5, 0.55, 0.62))

-- Two walls to hang from (jump at the top, move sideways to shimmy, jump
-- to climb up, crouch to let go). The first has its face under the edge
-- (a braced hang, feet on the wall), the second an overhang (a free hang).
block(Vec(12, 1.5, -8.75), Vec(4, 3, 1.5), wall)
block(Vec(-12, 1.35, -9), Vec(4, 2.7, 1), wall)
block(Vec(-12, 2.75, -8.2), Vec(4, 0.5, 1.6), accent)

-- A pile of crates to push around (walk into them).
for i = 0, 5 do
  physics.box {
    pos = Vec(8 + (i % 3) * 0.62, 0.3 + math.floor(i / 3) * 0.62, 2),
    size = Vec(0.6, 0.6, 0.6),
    density = 150,
    material = M.Wood or 0,
    color = Vec(0.62, 0.45, 0.28),
  }
end

hook.Add("Init", "game.hello", function()
  print("Battle Test: the trainee stands ahead of you. The keys are on the card at the top left.")
end)
