-- twod_base.lua: the 2D base kit. A tile level, a hero who walks and jumps, and a camera that follows him.
-- Change the level by editing `rows` (or paint it in the editor's 2D panel), and the hero below.
-- The whole 2D toolkit is in the manual: Help > Manual, "2D" (docs/TWO_D.md).

-- tiles.png is 4 x 2 cells: 0 brick, 1 ramp up to the right, 2 ramp up to the left, 3 plank, 4 crate, 5 ball, 6 and 7 the hero.
twod.atlas("art", "tiles.png", 4, 2)
twod.background(0.16, 0.18, 0.26)

-- The level, top row first: # brick, / and \ ramps, = a plank you jump up through, . empty.
local level = twod.tilemap { atlas = "art", legend = "#/\\=", oneway = "=",
  rows = {
    "#..............................#",
    "#..............................#",
    "#.............====.............#",
    "#..............................#",
    "#.......===..........===.......#",
    "#..............................#",
    "#............./##\\.............#",
    "#............/####\\............#",
    "################################",
  } }

-- The hero: a body that walks on the tiles, and the picture that follows it.
local hero = twod.body { pos = Vec(3, 2), size = Vec(0.6, 0.9) }
local heroSprite = twod.sprite { atlas = "art", frame = 6, body = hero, size = Vec(1, 1), anchor = Vec(0.5, 0.45), z = 2 }

-- A few crates to push.
for i = 0, 2 do
  local c = twod.rigid { pos = Vec(24 + i, 1.5), size = Vec(0.95, 0.95), density = 0.6 }
  twod.sprite { atlas = "art", frame = 4, rigid = c, size = Vec(0.95, 0.95) }
end

-- The controls: rebindable in the game's settings.
input.define("move.left", "Walk left", "A", "dpad_left")
input.define("move.right", "Walk right", "D", "dpad_right")
input.define("move.jump", "Jump", "Space", "a")

local speed, jump = 5, 11
hook.Add("Tick", "twod_base.hero", function(dt)
  local want = 0
  if input.held("move.left") then want = -1 end
  if input.held("move.right") then want = want + 1 end
  local _, vy = twod.velocity(hero)
  twod.velocity(hero, want * speed, vy)
  if twod.state(hero).ground and input.pressed("move.jump") then twod.velocity(hero, want * speed, jump) end
  if want ~= 0 then
    twod.set(heroSprite, { flip = want < 0 })
    twod.animate(heroSprite, { frames = { 6, 7 }, fps = 8 })
  else
    twod.animate(heroSprite)
    twod.set(heroSprite, { frame = 6 })
  end
  -- The camera follows the hero, 10 tiles high.
  local x = twod.position(hero)
  twod.camera(math.max(8, math.min(24, x)), 5, 10)
end)
