-- centre.lua: a brick pavement on the centre drop zone (the grey 14 x 14 m square, "drop centre"),
-- with a concrete kerb round it. Visual only: the level's patch under it still collides (arena.lua).
-- The bricks are Synty's (POLYGON_Horror_Carnival Brick_Brown_01) on our own flat tile,
-- models/ground_paving.obj; the kerb uses models/ground_concrete.obj.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local TILE = 3.5            -- metres the brick picture covers once
local Y = 0.012             -- just over the patch's top (0.01)
local KERB = 0.35

local function drop()
  for _, d in ipairs((shared.cb and shared.cb.drops) or {}) do
    if d.kind == "centre" then return d.pos, d.radius end
  end
  return Vec(0, 0, 0), 7
end

local paving = models.load("models/ground_paving.obj")
local concrete = models.load("models/ground_concrete.obj")
if not paving then
  print("centre: models/ground_paving.obj did not load; the centre stays plain")
  return
end

local mid, half = drop()
local n = math.max(1, math.floor(half * 2 / TILE + 0.5))
local tile = half * 2 / n                    -- tiles that fill the square exactly
local BRICK = "assets/synty/POLYGON_Horror_Carnival/Textures/Buildings/Brick_Brown_01.png"
for i = 1, n do
  for j = 1, n do
    local t = models.spawn(paving, { pos = Vec(mid.x - half + (i - 0.5) * tile, Y, mid.z - half + (j - 0.5) * tile),
      scale = Vec(tile, 1, tile), group = "Centre/Pavement" })
    if models.texture then models.texture(t, BRICK) end
  end
end
if concrete then
  local long, off = half * 2 + KERB * 2, half + KERB / 2
  for _, k in ipairs({ { Vec(0, 0, off), Vec(long, 1, KERB) }, { Vec(0, 0, -off), Vec(long, 1, KERB) },
    { Vec(off, 0, 0), Vec(KERB, 1, half * 2) }, { Vec(-off, 0, 0), Vec(KERB, 1, half * 2) } }) do
    models.spawn(concrete, { pos = Vec(mid.x + k[1].x, Y + 0.002, mid.z + k[1].z), scale = k[2], group = "Centre/Kerb" })
  end
end
print(string.format("centre: brick pavement %.0f x %.0f m (%d x %d tiles) with a kerb", half * 2, half * 2, n, n))
