-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- data.lua: reads the game's data files (data/match.json, items.json,
-- crates.json) once, checks them and keeps them in `shared.cb.data` (each
-- script also reads what it needs with cb.data). Not shared.cb.crates: that
-- is the live crate list (crates.lua).
-- Every number in the game is in those files (docs/DECISIONS.md D4).
local function load(name)
  local t, why = shared.cb.file(name)
  if not t then error("data/" .. name .. ".json: " .. tostring(why)) end
  return t
end

shared.cb = shared.cb or {}
shared.cb.data = { match = load("match"), items = load("items"), crates = load("crates") }

local m, n = shared.cb.data.match, 0
for _ in pairs(shared.cb.data.items) do n = n + 1 end
print(string.format("Chaos Buddies data: %s frame + %s walls, win at %d%%, %d items (c4 costs %d crates)",
  m.base_material.frame, m.base_material.wall, m.win_demolish_pct, n, shared.cb.data.items.c4.cost))
