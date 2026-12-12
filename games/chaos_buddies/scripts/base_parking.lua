-- base_parking.lua: a parking spot in each base (Kees 2026-12-10: "where the current pad is can have vehicles ... at
-- least 3 to 4 vehicles ... that can ride out the garage"). The pad and the computer moved next to the house (levels:
-- the computer right of the house door, the pad behind it along the house wall); where the pad was, BAYS painted bays
-- side by side, each facing the garage door, so a vehicle drives straight out. vehicles.lua lands bought vehicles in a
-- free bay (shared.cb.parkingBays).
-- Laid out in the arena's red base (x -40..-20, gate at x -20), every other base is that one moved and turned.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
shared.cb = shared.cb or {}
if not (shared.cb.bases and shared.cb.baseAt) then return end

local K = tune.table("parking", {
  BAYS = 4,        -- bays in each base
  X0 = -39.2,      -- the bays' back end (red base frame, m)
  X1 = -32.4,      -- their front end, toward the garage
  Z0 = 3.2,        -- the first bay's edge
  WIDTH = 2.4,     -- m a bay is wide
  LINE = 0.12,     -- m a painted line is wide
}, "Base parking")

local WHITE = Vec(0.92, 0.92, 0.88)
local TEAMS = {}
for _, id in ipairs(shared.cb.teams or { "red", "blue" }) do if shared.cb.bases[id] then TEAMS[#TEAMS + 1] = id end end

local bays = {} -- team -> { {pos, yaw} }
local function paint(team, x0, z0, x1, z1)
  local cx, cz = shared.cb.baseAt(team, (x0 + x1) / 2, (z0 + z1) / 2)
  if not cx then return end
  local size = shared.cb.baseSize and shared.cb.baseSize(team, Vec(math.abs(x1 - x0), 0.012, math.abs(z1 - z0)))
    or Vec(math.abs(x1 - x0), 0.012, math.abs(z1 - z0))
  physics.box { pos = Vec(cx, 0.008, cz), size = size, yaw = shared.cb.baseOff and shared.cb.baseOff(team) or 0, color = WHITE, static = true }
end
for _, team in ipairs(TEAMS) do
  bays[team] = {}
  local n = math.max(0, math.floor(K.BAYS))
  for i = 0, n do -- the lines between and round the bays
    local z = K.Z0 + i * K.WIDTH
    paint(team, K.X0, z - K.LINE / 2, K.X1, z + K.LINE / 2)
  end
  if n > 0 then paint(team, K.X0, K.Z0, K.X0 + K.LINE, K.Z0 + n * K.WIDTH) end -- the back line
  for i = 1, n do
    local x, z = shared.cb.baseAt(team, (K.X0 + K.X1) / 2, K.Z0 + (i - 0.5) * K.WIDTH)
    if x then bays[team][#bays[team] + 1] = { pos = Vec(x, 0, z), yaw = shared.cb.baseTurn(team, 90) } end
  end
end
-- shared.cb.parkingBays(team) -> { {pos, yaw (facing the garage)} }
shared.cb.parkingBays = function(team) return bays[team] or {} end
print(string.format("base_parking: %d bays in each of %d bases", math.floor(K.BAYS), #TEAMS))
