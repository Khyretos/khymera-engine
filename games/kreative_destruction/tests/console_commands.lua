-- G660 gate (console_commands.lua): every KD dev console command, one vehicle scenario per yard vehicle and G673's
-- container_haul are registered. Reads the engine's own lists ("help" and "scenario", console.run) and fails the run
-- (a script error) when one is missing. Then kd_vehicles is typed and its answer logged. Nothing is spawned.
-- tests/run.sh console_commands 120
local f = 0
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local WANT = { "kd_tutorial", "kd_intro", "kd_max_level", "kd_unlock_all", "kd_superpower", "kd_money", "kd_stamina",
  "kd_reset", "kd_bake", "kd_character", "kd_vehicles", "kd_vehicle", "kd_item" }
local function has(list, name)
  for line in tostring(list):gmatch("[^\n]+") do
    if line == name or line:sub(1, #name + 1) == name .. " " then return true end
  end
  return false
end
hook.Add("Think", "zz_console_commands", function()
  f = f + 1
  if f ~= 60 then return end
  local con = rawget(_G, "console")
  if not (con and con.run) then error("console_commands: no engine console in this build") end
  local help, missing = con.run("help"), {}
  for _, name in ipairs(WANT) do if not has(help, name) then missing[#missing + 1] = name end end
  local scen = con.run("scenario")
  if not has(scen, "container_haul") then missing[#missing + 1] = "container_haul" end -- (G673)
  local n = 0
  for _, e in ipairs(shared.yard and shared.yard.catalogue or {}) do
    local name = "vehicle_" .. (tostring(e.kind):lower():gsub("[^%w]+", "_"))
    n = n + 1
    if not has(scen, name) then missing[#missing + 1] = name end
  end
  log("%d commands and %d vehicle scenarios looked for, %d missing%s", #WANT, n, #missing,
      #missing > 0 and (": " .. table.concat(missing, ", ")) or "")
  log("kd_vehicles says: %s", tostring(con.run("kd_vehicles")):gsub("\n", " | "))
  if n == 0 then error("console_commands: the yard catalogue is empty, no vehicle scenarios to check") end
  if #missing > 0 then error("console_commands: not registered: " .. table.concat(missing, ", ")) end
end)
