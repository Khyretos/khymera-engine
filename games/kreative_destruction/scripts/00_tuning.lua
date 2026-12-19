-- 00_tuning.lua: every tool's and every KD system's numbers in the editor (Kees 2026-12-06 12:46: "every tool, every
-- vehicle, you are able to edit them through the editor ... the editor should be our eyes into the game").
--
-- The numbers in 00_balance.lua are only the defaults. Here each one becomes a game setting (tune.number): the editor's
-- Inspector, with nothing picked, lists them under Game settings, one group per tool or system ("tool_claw",
-- "beltMagnet", ...), as sliders. A change is saved in the game's tuning.json and the running game uses it within half
-- a second (the tables 00_balance.lua made are updated in place, so every script that reads them sees the new value).
-- On/off fields (true/false) become tick boxes (tune.flag); text (a tool's name, model, what it does) a box to type in
-- (tune.text, where the build has it). Vec fields and lists stay in 00_balance.lua.
-- Nested tables (a tool's charge, the magnet's hang) go one level down: "tool_claw.charge.max_s".
--
-- What you can edit, and where: the editor (Inspector > Game settings). Which tables are listed: TUNED below. The tools,
-- the yard levels and the vehicles' prices are not (they are in data/tools.json, yard_levels.json and vehicles.json:
-- Inspector > Game data).
-- shared.tuning.keys(): every key made here (tests).

local B = shared.balance
if not (tune and tune.number and tune.get) then print("00_tuning.lua: no tune.* in this build: the numbers stay as in 00_balance.lua") return end

local entries = {} -- { key, tbl, field, kind }
local function label(group, path)
  return (group .. " " .. path):gsub("_", " ")
end
local function range(v)
  if v < 0 then return v * 4, -v * 4 end
  return 0, math.max(1, v * 4)
end
local function declare(group, tbl, prefix, depth)
  local names = {}
  for k in pairs(tbl) do if type(k) == "string" then names[#names + 1] = k end end
  table.sort(names) -- the same order every run
  for _, k in ipairs(names) do
    local v = tbl[k]
    local path = prefix and (prefix .. "." .. k) or k
    local key = group .. "." .. path
    if type(v) == "number" then
      local lo, hi = range(v)
      tbl[k] = tune.number(key, v, lo, hi, label(group, path), "Default in 00_balance.lua: " .. tostring(v))
      entries[#entries + 1] = { key = key, tbl = tbl, field = k }
    elseif type(v) == "boolean" and tune.flag then
      tbl[k] = tune.flag(key, v, label(group, path), "Default in 00_balance.lua: " .. tostring(v))
      entries[#entries + 1] = { key = key, tbl = tbl, field = k }
    -- (text settings, e.g. a tool's model name: the engine's tune table has only flag and number, LuaCheck K101
    -- 2026-12-06; strings stay in 00_balance.lua until an engine tune.text exists, an editor gap for the task list)
    elseif type(v) == "table" and depth < 1 and not getmetatable(v) and #v == 0 then
      declare(group, v, path, depth + 1)
    end
  end
end

-- At Init (every script has made its tables by then: site_base.lua's B.base, welcome_box.lua's B.welcomeBox).
-- The tools, each its own group; then the systems (a table that is not there in this build is left out).
local TUNED = { "lampFade", "beltMagnet", "welcomeBox", "base", "vacuum", "nails", "carry", "foremanBye", "cameraFade", "meteorHouse", "loadout", "salvage", "anyTool", "shed", "debris", "interact", "cart", "containerTruck", "speedBumps", "home", "yardIntro", "miniLoader" }
hook.Add("Init", "00_tuning", function()
  -- The tools are in data/tools.json, which the editor's Game data section edits (19 Dec); declared here too, a
  -- setting would put its old value back every half second. KHY_OPTION_KD_TOOLS_TUNE=1: under Game settings as before
  -- (then a tool changed in Game data does not hold).
  if khy and khy.option and khy.option("kd_tools_tune") == "1" then
    for _, t in ipairs(B.tools or {}) do declare("tool_" .. t.id, t, nil, 0) end
  end
  -- the yard levels and vehicles (G317 prices) are in data/yard_levels.json and data/vehicles.json (Game data, 19 Dec);
  -- KHY_OPTION_KD_YARD_TUNE=1: under Game settings as before (then a change in Game data does not hold)
  if khy and khy.option and khy.option("kd_yard_tune") == "1" then
    for _, y in ipairs(B.yardLevels or {}) do declare("yard_level_" .. y.level, y, nil, 0) end
    for _, v in ipairs(B.vehicles or {}) do declare("vehicle_" .. v.kind, v, nil, 0) end
  end
  -- (loadout is in data/balance.json, Game data, 19 Dec: listed here too it would put old values back;
  -- KHY_OPTION_KD_DATA_TUNE=1 lists it as before)
  local inData = { loadout = not (khy and khy.option and khy.option("kd_data_tune") == "1") }
  for _, name in ipairs(TUNED) do
    if type(B[name]) == "table" and not inData[name] then declare(name, B[name], nil, 0) end
  end
  print(("00_tuning.lua: %d numbers and switches in the editor (Inspector > Game settings)"):format(#entries))
end)

-- Live: what the editor changed goes into the tables (twice a second).
local clock = 0
hook.Add("Think", "00_tuning", function(dt)
  clock = clock + (dt or 0.016)
  if clock < 0.5 then return end
  clock = 0
  for _, e in ipairs(entries) do
    local v = tune.get(e.key)
    if v ~= nil and e.tbl[e.field] ~= v then e.tbl[e.field] = v end
  end
end)

-- The layers the camera fade may fade (B.cameraFade.layers, a name or a list of names): the buildings go on them.
shared.wallLayers = function()
  local L = (B.cameraFade or {}).layers or "Walls"
  local m = 0
  for _, n in ipairs(type(L) == "table" and L or { L }) do m = m | (physics.layer and physics.layer(n) or 0) end
  return m
end
-- A building's breakable on the wall layers (it fades when it is between the camera and you; nothing else does).
shared.onWallLayers = function(id)
  if id and breakable and breakable.setLayers and shared.wallLayers() ~= 0 then breakable.setLayers(id, shared.wallLayers()) end
end
-- The camera fade follows its settings (player.cameraFade, in builds that have it).
local fadeWas
hook.Add("Think", "00_tuning.fade", function()
  local c = B.cameraFade
  if not (c and player.cameraFade) then return end
  local now = ("%s %.3f %.3f %.3f %s %.3f"):format(tostring(c.on), c.amount, c.width, c.edge or c.amount, tostring(c.layers), c.outside or 0)
  -- (the 4th value, the rim's fade, is CB's n89 engine change d2b70d18a; the 5th, the layers that fade, G339 2026-12-07;
  -- the 6th, how see-through the rest of the wall in the way is, Kees 2026-12-07 17:37)
  if now ~= fadeWas then
    fadeWas = now
    player.cameraFade(c.on, c.amount, c.width, c.edge or c.amount, shared.wallLayers(), c.outside or 0)
  end
end)

shared.tuning = { keys = function() local out = {} for i, e in ipairs(entries) do out[i] = e.key end return out end }
