-- data.lua: reads the game's data files (data/match.json, items.json,
-- crates.json) once and keeps them in `shared.cb` for the other scripts.
-- Every number in the game is in those files (docs/DECISIONS.md D4).
local function load(name)
  local t, why = cb.data(name)
  if not t then error("data/" .. name .. ".json: " .. tostring(why)) end
  return t
end

shared.cb = shared.cb or {}
shared.cb.match = load("match")
shared.cb.items = load("items")
shared.cb.crates = load("crates")

local m, n = shared.cb.match, 0
for _ in pairs(shared.cb.items) do n = n + 1 end
print(string.format("Chaos Buddies data: %s frame + %s walls, win at %d%%, %d items (c4 costs %d crates)",
  m.base_material.frame, m.base_material.wall, m.win_demolish_pct, n, shared.cb.items.c4.cost))
