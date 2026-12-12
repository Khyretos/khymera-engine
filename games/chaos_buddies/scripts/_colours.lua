-- _colours.lua: each team's colours (Kees 2026-12-05: "you select your main colour, your base should be the main colour
-- you have, then the secondary colour for details ... the opponent's team cannot be the same colour as yours, and you
-- can select the opponent team's colours"). Loads first ("_c" sorts before every other script) so the bases, the HUD,
-- the rival and the allies all read one place:
--   shared.cb.teamColour(team) -> main Vec, trim Vec   team = "red", "blue", "green", "yellow" (the level's base ids)
--   shared.cb.teamName(team)   -> "Green"              the colour's name, for the feed and the signs
--   shared.cb.teamHex(team)    -> "#33b84c"            for the HUD's RCSS
-- The team ids stay the level's words; only the colours follow the lobby (src/Versus.cpp cblobby.teams: player 1's
-- picks for player 1's team, player 2's or the lobby's "Other team's colour" row for the other, never two the same).
-- Without the lobby (tests, KHY_MAIN_MENU=0) the teams are red, blue, green and yellow.
shared.cb = shared.cb or {}

local DEFAULT = {
  red = { main = Vec(0.86, 0.13, 0.11), trim = Vec(0.22, 0.22, 0.24), name = "Red" },
  blue = { main = Vec(0.12, 0.34, 0.92), trim = Vec(0.22, 0.22, 0.24), name = "Blue" },
  green = { main = Vec(0.2, 0.72, 0.3), trim = Vec(0.22, 0.22, 0.24), name = "Green" },
  yellow = { main = Vec(0.98, 0.8, 0.15), trim = Vec(0.22, 0.22, 0.24), name = "Yellow" },
  -- (G506: up to 8 teams on the Ring; src/Versus.cpp kPaints' next four)
  orange = { main = Vec(0.98, 0.5, 0.1), trim = Vec(0.22, 0.22, 0.24), name = "Orange" },
  purple = { main = Vec(0.55, 0.28, 0.85), trim = Vec(0.22, 0.22, 0.24), name = "Purple" },
  pink = { main = Vec(0.98, 0.45, 0.7), trim = Vec(0.22, 0.22, 0.24), name = "Pink" },
  teal = { main = Vec(0.1, 0.7, 0.7), trim = Vec(0.22, 0.22, 0.24), name = "Teal" },
}
local teams = (cblobby and cblobby.teams and cblobby.teams()) or DEFAULT
-- (KHY_OPTION_TEAM_COLOURS=Green,Orange sets the picks for pictures and tests: src/Versus.cpp)

local function of(team) return teams[team] or DEFAULT[team] or DEFAULT.red end
shared.cb.teamColour = function(team)
  local t = of(team)
  return t.main, t.trim
end
shared.cb.teamName = function(team) return of(team).name end
shared.cb.teamHex = function(team, scale)
  local c = of(team).main * (scale or 1)
  local function b(x) return math.floor(math.max(0, math.min(1, x)) * 255 + 0.5) end
  return string.format("#%02x%02x%02x", b(c.x), b(c.y), b(c.z))
end
-- what the colours are now, as text: setup.lua reloads the match when it changes in the lobby (the bases repaint)
shared.cb.teamColoursKey = function()
  local t = cblobby and cblobby.teams and cblobby.teams()
  if not t then return "" end
  local out = {}
  for _, id in ipairs({ "red", "blue", "green", "yellow", "orange", "purple", "pink", "teal" }) do
    if t[id] then out[#out + 1] = tostring(t[id].index) .. "." .. tostring(t[id].trimIndex) end
  end
  return table.concat(out, ",")
end
print(string.format("_colours.lua: teams red=%s blue=%s", of("red").name, of("blue").name))
