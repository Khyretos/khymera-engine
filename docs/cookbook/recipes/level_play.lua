-- level_play.lua: build a blockout level (made in the editor's Level panel, or imported from TrenchBroom) and
-- walk around in it. Every brush becomes a static box; the player start says where you begin.
-- (docs/LEVEL.md)

local name = "blockout"
local lv = blockout.read(name)

for _, p in ipairs(blockout.problems(name)) do
  print("level " .. p.kind .. ": " .. p.text)
end

for _, b in ipairs(lv.brushes) do
  physics.box { pos = b.pos, size = b.size, static = true, color = Vec(0.6, 0.62, 0.68) }
end

for _, e in ipairs(lv.entities) do
  if e.class == "info_player_start" then
    player.teleport(e.pos + Vec(0, 1, 0))
  end
end
