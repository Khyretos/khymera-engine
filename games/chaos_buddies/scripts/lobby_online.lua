-- luacheck: read globals cbnet cb cblobby (src/Online.cpp, src/Versus.cpp; nil in a build without them)
-- lobby_online.lua: friends go from the lobby into the match together. online.lua, which keeps two PCs in the same match,
-- runs only in the match scene, so a friend waiting in the lobby never heard that the host had started: they stayed there
-- until they pressed Start themselves. In the menu scene (_setup_lobby.lua) this script does it:
--   the host   presses Start: its map, seed, teams, rules and colours go to everyone ("cb.lobbystart").
--   a friend   takes them and walks out of the door as well. One who comes into the lobby while the host's match runs hears
--              online.lua's "cb.setup" (once a second) and goes in the same way. After a match the lobby stays theirs: only
--              the host's next match takes them along.
if not cbnet or not net then return end

-- ------------------------------------------------------------------ the match as it goes over the network (also online.lua)
local TEAM_IDS = { "red", "blue", "green", "yellow", "orange", "purple", "pink", "teal" }
shared.cb.netMatch = {
  setup = function()
    local out = {}
    for k, v in pairs(shared.cb.setup or {}) do
      local t = type(v)
      if (t == "string" or t == "number" or t == "boolean") and k ~= "colours" then out[k] = v end -- (colours: paints)
    end
    return out
  end,
  paints = function()
    local t = cblobby and cblobby.teams and cblobby.teams()
    if not t then return nil end
    local out = {}
    for _, id in ipairs(TEAM_IDS) do
      local c = t[id] or {}
      out[#out + 1] = tonumber(c.index) or 0
      out[#out + 1] = tonumber(c.trimIndex) or 0
    end
    return out
  end,
  -- the paints as sent ("2.8.4.9...", or a table) as a list; nil when it isn't one for every team
  paintList = function(paints)
    if type(paints) == "string" then
      local list = {}
      for n in paints:gmatch("[^.]+") do list[#list + 1] = tonumber(n) or -1 end
      paints = list
    end
    if type(paints) ~= "table" or #paints ~= #TEAM_IDS * 2 then return nil end
    return paints
  end,
}
if not (shared.cb.inMenu and shared.cb.inMenu() and cblobby and cblobby.start) then return end

-- ------------------------------------------------------------------ the menu scene
local leaving = false -- Start was pressed here: they walk out
local function role()
  local r, on = cbnet.state()
  return on and r or "offline"
end
hook.Add("CbLobbyStart", "cb.lobby.online", function()
  leaving = true
  if role() ~= "host" then return end
  local M = shared.cb.netMatch
  local ok, why = pcall(net.send, "cb.lobbystart", { s = M.setup(), p = table.concat(M.paints() or {}, "."), by = 0 })
  if not ok then print("online: WARNING the friends in the lobby could not be told of the start: " .. tostring(why)) end
end)
hook.Add("NetMessage", "cb.lobby.online", function(name, data, from)
  if (name ~= "cb.lobbystart" and name ~= "cb.setup") or type(data) ~= "table" or (tonumber(from) or 0) ~= 0 or role() ~= "client" then return end
  if type(data.s) ~= "table" or type(data.s.map) ~= "string" then return end
  if not cblobby.isOpen() and ui and ui.menuOpen and ui.menuOpen() then return end -- (on the title menu: not in the lobby yet)
  local match = tonumber(data.m)
  if name == "cb.setup" and match and match == shared.cb.netHostMatchNo then return end -- the match they came back from
  shared.cb.setup, shared.cb.netSetup, shared.cb.netSetupKey = data.s, data.s, nil
  shared.cb.netHostMatchNo = match -- (nil at a start: online.lua takes the first number it hears)
  local paints = shared.cb.netMatch.paintList(data.p)
  if paints and cblobby.setNetTeams then cblobby.setNetTeams(paints) end
  if leaving then return end
  leaving = true
  print(string.format("online: the host plays %s (%s teams); this PC goes along from the lobby", data.s.map, tostring(data.s.bases)))
  if cblobby.isOpen() then return cblobby.start() end
  shared.cb.toMatch = true
  cb.restart()
end)
-- "Join <name>" on the title menu only closes the menu: the lobby opens, with everyone in it
hook.Add("Think", "cb.lobby.online", function()
  local r = role()
  if r == "offline" then shared.cb.netHostMatchNo = nil end -- (the next host counts from its own first match)
  if r ~= "client" or leaving or cblobby.isOpen() or (ui and ui.menuOpen and ui.menuOpen()) then return end
  cblobby.open()
end)
