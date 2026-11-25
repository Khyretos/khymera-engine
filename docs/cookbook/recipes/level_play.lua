-- level_play.lua: build a blockout level (made in the editor's Level panel, or imported from TrenchBroom) and
-- walk around in it. Every brush becomes a static box, a ramp or a round post its exact hull (cuts, such as doors, are
-- left open); the player start says
-- where you begin.
-- (docs/LEVEL.md)

local name = "blockout"
-- The level made in the editor's Level panel (<game>/levels/blockout.level.json); a game that has none yet gets a small room.
local ok, lv = pcall(blockout.read, name)
if ok then
  lv.brushes = blockout.boxes(name) -- the brushes as boxes with the cuts taken out
  for _, p in ipairs(blockout.problems(name)) do
    print("level " .. p.kind .. ": " .. p.text)
  end
else
  lv = {
    brushes = {
      { pos = Vec(0, -0.25, 0), size = Vec(12, 0.5, 12) },
      { pos = Vec(0, 1.5, -6), size = Vec(12, 3, 0.5) },
      { pos = Vec(0, 1.5, 6), size = Vec(12, 3, 0.5) },
      { pos = Vec(-6, 1.5, 0), size = Vec(0.5, 3, 12) },
      { pos = Vec(6, 1.5, 0), size = Vec(0.5, 3, 12) },
    },
    entities = { { class = "info_player_start", pos = Vec(0, 0, 0) } },
  }
end

for _, b in ipairs(lv.brushes) do
  if b.points then -- a wedge or a cylinder: its exact shape, so things roll down ramps (G45)
    physics.hull { pos = b.pos, points = b.points, yaw = b.yaw, static = true, color = Vec(0.6, 0.62, 0.68),
                   layers = b.layers, collidesWith = b.collidesWith } -- the brush's collision layers (G43), when it has its own
  else
    physics.box { pos = b.pos, size = b.size, yaw = b.yaw, static = true, color = Vec(0.6, 0.62, 0.68),
                  layers = b.layers, collidesWith = b.collidesWith }
  end
end

for _, e in ipairs(lv.entities) do
  if e.class == "info_player_start" then
    player.teleport(e.pos + Vec(0, 1, 0))
  end
end
