-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- _data.lua: every data file's numbers and true/false in the editor (Kees 2026-12-06, editor-first: every tunable
-- editable in the editor; EDITOR thread audit editor-first-audit-1206.md "CB: data files").
-- data.load(name) (the engine's, khy/ScriptGameData.h; cb.data is it under the old name) gives data/<name>.json as one table
-- all round, kept up to date when the file changes. shared.cb.file(name) (what every script calls) reads each file
-- once per load and hands it out
-- as one table, made a game setting group with tune.table ("data.match", "data.items", "data.crates" ...): Inspector >
-- Game settings shows every number of it, saved in tuning.json over the JSON's own values, written into the table at
-- once. Scripts that read a value when it is used see an edit at once; values a script copied at its load take it at
-- the next match (cb.restart).
-- It loads before every script that reads data (files starting with _ load first, in name order; _colours.lua and
-- _fit.lua read none).

shared.cb = shared.cb or {}
local read = data.load -- the engine's reader (cb is read-only: the wrapper lives in shared)
local loaded = {} -- this load's tables, by name

shared.cb.file = function(name)
  local t = loaded[name]
  if t then return t end
  local why
  t, why = read(name)
  if not t then return nil, why end
  if tune and tune.table then tune.table("data." .. name, t, "Data: " .. name) end
  loaded[name] = t
  return t
end
