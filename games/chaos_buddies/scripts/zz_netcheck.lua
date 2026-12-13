-- zz_netcheck.lua: the online proof (Kees 2026-12-13, the friends demo: "make sure all net elements work correctly ...
-- all data is transferred properly and all players control their own character"). Only with KHY_OPTION_NETCHECK=1 on
-- every PC of an online match. Once a second each PC sends what it sees ("cb.netcheck": its own player, the friends it
-- draws, the meter, the crates, how much of each base still stands); the others compare it with their own view and
-- print one line per element:
--   netcheck PASS|FAIL <element>: <numbers>
-- Elements: me-as-they-see-me (my body on their screen vs where I am), them-as-I-see-them (their body here vs where
-- they say they are), meter (red/blue % equal), crates (the same count), standing (each shared base structure's m^3).
-- A summary every 10 s: "netcheck summary: <element> <pass>/<total> ...". Read it in both PCs' logs.
if (khy.option and khy.option("netcheck")) ~= "1" then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not cbnet or not net then return print("netcheck: no cbnet in this build") end

local POS_M = tonumber(khy.option("netcheck_pos_m") or "") or 1.0 -- a body may trail its owner by this (lag at sprint speed)
local METER = 2 -- % points
local STAND = 0.05 -- share of the structure's volume
local tally = {}
local function verdict(element, ok, text)
  local t = tally[element] or { pass = 0, total = 0 }
  tally[element] = t
  t.total = t.total + 1
  if ok then t.pass = t.pass + 1 end
  print(string.format("netcheck %s %s: %s", ok and "PASS" or "FAIL", element, text))
end

local function structures()
  local out = {}
  for _, team in ipairs({ "red", "blue" }) do
    local b = shared.cb.bases and shared.cb.bases[team]
    if b and b.wall and b.wall.structure then out[#out + 1] = b.wall.structure end
    if b and b.structure then out[#out + 1] = b.structure end
  end
  return out
end
local function standing()
  local out = {}
  for i, id in ipairs(structures()) do
    local ok, now, total = pcall(breakable.standing, id)
    out[i] = ok and now or -1
    out["t" .. i] = ok and total or -1
  end
  return out
end
local function crateCount()
  local n = 0
  if shared.cb.crateNet and shared.cb.crateNet.list then
    local list = shared.cb.crateNet.list(function() return "-" end)
    n = #list
  end
  return n
end
local function snapshot()
  local me = shared.cb.people and shared.cb.people.p1
  local p = me and me.pos()
  local seen = {}
  for _, r in ipairs(cbnet.remotes()) do
    if r.pos then seen[#seen + 1] = { id = r.id, x = r.pos.x, z = r.pos.z } end
  end
  local d = shared.cb.demolished or {}
  return { by = cbnet.playerId(0), x = p and p.x or 0, z = p and p.z or 0, seen = seen,
           red = d.red or 0, blue = d.blue or 0, crates = crateCount(), stand = standing(), role = (cbnet.state()) }
end

timer.Create("cb.netcheck.send", 1, 0, function()
  local _, on = cbnet.state()
  if on then net.send("cb.netcheck", snapshot()) end
end)

hook.Add("NetMessage", "cb.netcheck", function(name, data)
  if name ~= "cb.netcheck" or type(data) ~= "table" then return end
  local mine = snapshot()
  local who = tonumber(data.by) or -1
  -- my body on their screen
  for _, s in ipairs(type(data.seen) == "table" and data.seen or {}) do
    if tonumber(s.id) == mine.by then
      local d = math.sqrt((tonumber(s.x) - mine.x) ^ 2 + (tonumber(s.z) - mine.z) ^ 2)
      verdict("me-as-they-see-me", d <= POS_M, string.format("friend %d draws me %.2f m from where I am (%.1f,%.1f)", who, d, mine.x, mine.z))
    end
  end
  -- their body on my screen
  for _, s in ipairs(mine.seen) do
    if s.id == who then
      local d = math.sqrt((s.x - tonumber(data.x)) ^ 2 + (s.z - tonumber(data.z)) ^ 2)
      verdict("them-as-I-see-them", d <= POS_M, string.format("friend %d's body here is %.2f m from where they are (%.1f,%.1f)", who, d, tonumber(data.x), tonumber(data.z)))
    end
  end
  local dr, db = math.abs((tonumber(data.red) or 0) - mine.red), math.abs((tonumber(data.blue) or 0) - mine.blue)
  verdict("meter", dr <= METER and db <= METER, string.format("red %.0f/%.0f blue %.0f/%.0f (friend %d / here)", tonumber(data.red) or 0, mine.red, tonumber(data.blue) or 0, mine.blue, who))
  verdict("crates", tonumber(data.crates) == mine.crates, string.format("friend %d has %s, here %d", who, tostring(data.crates), mine.crates))
  local st = type(data.stand) == "table" and data.stand or {}
  for i = 1, #structures() do
    local a, b, total = tonumber(st[i]), mine.stand[i], mine.stand["t" .. i]
    if a and b and a >= 0 and b >= 0 and total and total > 0 then
      verdict("standing", math.abs(a - b) <= STAND * total, string.format("structure %d: friend %d %.2f m3, here %.2f m3 of %.2f", i, who, a, b, total))
    end
  end
end)

timer.Create("cb.netcheck.summary", 10, 0, function()
  local parts = {}
  for _, e in ipairs({ "me-as-they-see-me", "them-as-I-see-them", "meter", "crates", "standing" }) do
    local t = tally[e]
    parts[#parts + 1] = string.format("%s %d/%d", e, t and t.pass or 0, t and t.total or 0)
  end
  print("netcheck summary: " .. table.concat(parts, ", "))
end)
print("netcheck: on (KHY_OPTION_NETCHECK=1): one line per element a second, a summary every 10 s")
