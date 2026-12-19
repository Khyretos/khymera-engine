-- _colours.lua: each team's colours (Kees 2026-12-05: "you select your main colour, your base should be the main colour
-- you have, then the secondary colour for details ... the opponent's team cannot be the same colour as yours, and you
-- can select the opponent team's colours"). Loads first ("_c" sorts before every other script) so the bases, the HUD,
-- the rival and the allies all read one place:
--   shared.cb.teamColour(team) -> main Vec, trim Vec   team = "red", "blue", "green", "yellow" (the level's base ids)
--   shared.cb.teamName(team)   -> "Green"              the colour's name, for the feed and the signs
--   shared.cb.teamHex(team)    -> "#33b84c"            for the HUD's RCSS
-- The team ids stay the level's words; only the colours follow the lobby (src/Versus.cpp lobbyPicks: player 1's picks
-- for player 1's team, player 2's or the lobby's "Other team's colour" row for the other, never two the same).
-- Without the lobby (tests, KHY_MAIN_MENU=0) the teams wear data/teams.json's colours.
shared.cb = shared.cb or {}

-- (19 Dec: the colours are the engine's teams, data/teams.json: teams.all() is the lobby's picks over the file's defaults,
-- no two teams the same main colour; this file's own table and src/Versus.cpp's are gone)
local atLoad = teams.all() -- as at this load: a change in the lobby restarts the match (setup.lua, teamColoursKey)
local function of(team)
  local t = atLoad
  return t[team] or t.red or { main = Vec(0.5, 0.5, 0.5), trim = Vec(0.22, 0.22, 0.24), name = "Grey" }
end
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
  local t = teams.all()
  local out = {}
  for _, id in ipairs(teams.ids()) do
    if t[id] then out[#out + 1] = tostring(t[id].index) .. "." .. tostring(t[id].trimIndex) end
  end
  return table.concat(out, ",")
end
print(string.format("_colours.lua: teams red=%s blue=%s", of("red").name, of("blue").name))
