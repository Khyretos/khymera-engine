-- zz_console_check.lua: KHY_OPTION_PROOF=console, the G660 gate for Chaos Buddies: every cb_ console command and one
-- vehicle scenario per vehicle in data/items.json are registered (the engine's own "help" and "scenario" lists, typed
-- with console.run); a missing one is a script error, so the run fails. Nothing is spawned. Off otherwise. Run 10 s:
--   KHY_OPTION_PROOF=console
if (khy.option and khy.option("proof")) ~= "console" then return end
local WANT = { "cb_god", "cb_crates", "cb_money", "cb_sandbox", "cb_rival", "cb_win", "cb_items", "cb_item", "cb_vehicle", "cb_team", "cb_base" }
local function has(list, name)
  for line in tostring(list):gmatch("[^\n]+") do
    if line == name or line:sub(1, #name + 1) == name .. " " then return true end
  end
  return false
end
local f = 0
hook.Add("Think", "cb.proof.console", function()
  f = f + 1
  if f ~= 60 then return end
  local con = console
  if not (con and con.run) then error("zz_console_check: no engine console in this build") end
  local help, missing = con.run("help"), {}
  for _, name in ipairs(WANT) do if not has(help, name) then missing[#missing + 1] = name end end
  local scen, n = con.run("scenario"), 0
  local items = shared.cb and shared.cb.file and shared.cb.file("items") or {}
  for key, it in pairs(items) do
    if type(it) == "table" and it.vehicle ~= nil then
      n = n + 1
      if not has(scen, "vehicle_" .. key) then missing[#missing + 1] = "vehicle_" .. key end
    end
  end
  print(string.format("CONSOLE %d commands and %d vehicle scenarios looked for, %d missing%s", #WANT, n, #missing,
        #missing > 0 and (": " .. table.concat(missing, ", ")) or ""))
  if n == 0 then error("zz_console_check: no vehicles in data/items.json to check") end
  if #missing > 0 then error("zz_console_check: not registered: " .. table.concat(missing, ", ")) end
end)
