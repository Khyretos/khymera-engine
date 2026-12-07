-- zz_smash.lua: KHY_OPTION_PROOF=smash, the base-smash performance run (Kees 2026-12-07: "a perf run while
-- destroying things", the same every run, on the PC and the phone).
--
-- Player 1 smashes the red base on a fixed timetable, the camera on the wall the whole time:
--    1 s   14 m out in front of the red outer wall with a bazooka
--    3 s   six rockets: two at the wall's left part, two at the middle, two at the right (one every 2.5 s)
--   19 s   walks 8 m closer; two C4 charges thrown at the foot of the wall, both set off
--   31 s   a third charge through the hole at the house; set off
--   38 s   four more rockets at the house through the holes
--   50 s   done ("proof smash: done" in the log); the debris settles until the run ends
-- Every step is on the game clock (khy.time), so with KHY_FIXED_DT=60 each frame does the same thing on any
-- machine; only the frame times differ. Run it with KHY_OPTION_RIVAL=0 (no rival walking in), and with
-- KHY_BENCHMARK=60 for the frame-time report (runtime/benchmark/chaos_buddies_<stamp>.json).
-- The timetable is in SMASH below; KHY_OPTION_SMASH_LOOPS=n runs it n times (the house is rebuilt by the
-- next round only if the game rebuilds it; otherwise later rounds hit what is left). KHY_OPTION_SMASH_FROM=s starts
-- later (checking only).
local mode = khy.option and khy.option("proof")
if mode ~= "smash" then return end

local SMASH = {
  standOut = 14,  -- m from the wall for the rockets
  c4Out = 6,      -- m from the wall for the charges
  rocketEvery = 2.5,
  aims = { -6, 0, 6 }, -- m along the wall from the gate for each pair of rockets
}

local base = shared.cb and shared.cb.bases and shared.cb.bases.red
local me = shared.cb and shared.cb.people and shared.cb.people.p1
if not (base and me and shared.cb.equip and shared.cb.useHeld and shared.cb.detonate) then
  print("zz_smash.lua: the smash run needs the red base and items.lua")
  return
end
local out = base.gate.out
local side = Vec(-out.z, 0, out.x)
local gate = Vec(base.gate.pos.x, 0, base.gate.pos.z)
local yawFacing = math.deg(math.atan(-out.x, out.z)) -- the camera's yaw looking at the wall (as zz_proof's seefilm)

-- The camera yaw that puts the crosshair on a point along the wall, from where you stand.
local function yawAt(from, along)
  local target = gate + side * along
  local d = target - from
  return math.deg(math.atan(d.x, -d.z))
end

local loops = tonumber(khy.option("smash_loops") or "") or 1
local steps = {}
local function at(t, what, fn) steps[#steps + 1] = { t = t, what = what, fn = fn } end

local rocketSpot = gate + out * SMASH.standOut
local c4Spot = gate + out * SMASH.c4Out
local shots, charges = 0, 0
local function fire()
  if shared.cb.useHeld("p1") then shots = shots + 1 end
end

at(1, "14 m out with a bazooka", function()
  player.teleport(rocketSpot, out * -1)
  shared.cb.equip(me, "bazooka")
end)
local t = 3
for i, along in ipairs(SMASH.aims) do
  for k = 1, 2 do
    at(t - 0.4, nil, function() player.view("third", 4, yawAt(rocketSpot, along)) end)
    at(t, string.format("rocket %d at %+.0f m", (i - 1) * 2 + k, along), fire)
    t = t + SMASH.rocketEvery
  end
  at(t - 1, nil, function() shared.cb.equip(me, "bazooka") end) -- fresh rockets for the next pair
end
at(19, "8 m closer with C4", function()
  player.teleport(c4Spot, out * -1)
  shared.cb.equip(me, "c4")
end)
for k, along in ipairs({ -3, 3 }) do
  local t0 = 20 + (k - 1) * 4
  at(t0, nil, function() player.view("third", -14, yawAt(c4Spot, along)) end)
  at(t0 + 1, string.format("charge %d thrown", k), function() shared.cb.useHeld("p1") end)
  at(t0 + 1.2, nil, function() shared.cb.equip(me, "c4") end)
end
at(29, "charges set off", function() charges = charges + (shared.cb.detonate("p1") or 0) end)
at(31, "a third charge at the house", function()
  shared.cb.equip(me, "c4")
  player.view("third", -4, yawFacing)
end)
at(32, nil, function() shared.cb.useHeld("p1") end)
at(36, "set off", function() charges = charges + (shared.cb.detonate("p1") or 0) end)
at(37, "rockets at the house", function()
  player.teleport(rocketSpot, out * -1)
  shared.cb.equip(me, "bazooka")
end)
for k = 1, 4 do
  local t0 = 38 + (k - 1) * SMASH.rocketEvery
  local along = (k % 2 == 0) and 2 or -2
  at(t0 - 0.4, nil, function() player.view("third", 6, yawAt(rocketSpot, along)) end)
  at(t0, string.format("house rocket %d", k), fire)
  if k == 2 then at(t0 + 1, nil, function() shared.cb.equip(me, "bazooka") end) end
end
local length = 50

-- KHY_OPTION_SMASH_FROM=19 starts at that game second (the earlier steps' set-up only: where you stand, what you hold),
-- for checking a later part quickly; perf runs leave it out.
local from = tonumber(khy.option("smash_from") or "") or 0
local start, nextStep, round = khy.time() - from, 1, 1
if from > 0 then
  local setup -- the last teleport/equip step before `from`
  while steps[nextStep] and steps[nextStep].t < from do
    if steps[nextStep].what and steps[nextStep].what:find("with") then setup = steps[nextStep] end
    nextStep = nextStep + 1
  end
  if setup then steps[nextStep - 1] = setup; nextStep = nextStep - 1 end
end
hook.Add("Tick", "cb.smash", function()
  if round > loops then return end
  local now = khy.time() - start
  while steps[nextStep] and now >= steps[nextStep].t do
    local s = steps[nextStep]
    s.fn()
    if s.what then print(string.format("proof smash: %.1f s %s", now, s.what)) end
    nextStep = nextStep + 1
  end
  if not steps[nextStep] and now >= length then
    print(string.format("proof smash: round %d done: %d rocket(s) fired, %d charge(s) went off", round, shots, charges))
    round, nextStep, start = round + 1, 1, khy.time()
    if round > loops then print("proof smash: done") end
  end
end)
print(string.format("zz_smash.lua: smash run, %d round(s) of %d s", loops, length))
