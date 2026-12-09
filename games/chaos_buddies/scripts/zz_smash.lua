-- zz_smash.lua: KHY_OPTION_PROOF=smash, the base-smash performance run (Kees 2026-12-07: "a perf run while
-- destroying things", the same every run, on the PC and the phone).
--
-- Player 1 smashes the red base on a fixed timetable, the camera on the wall the whole time:
--    1 s   14 m out in front of the red outer wall with a bazooka
--    3 s   six rockets round one spot of the brick wall left of the gate, 1 m apart (one every 2.5 s)
--   18 s   8 m out with C4: three charges thrown at the wall's face round that spot, set off together at 27 s
--   28 s   a second wave of three at the hole, set off at 37 s
--   37.5 s 14 m out again: four rockets through the hole at the house
--   50 s   done ("proof smash: done" in the log); the debris settles until the run ends
-- Every step is on the game clock (khy.time), so with KHY_FIXED_DT=60 each frame does the same thing on any
-- machine; only the frame times differ. Run it with KHY_OPTION_RIVAL=0 (no rival walking in), and with
-- KHY_BENCHMARK=60 for the frame-time report (runtime/benchmark/chaos_buddies_<stamp>.json).
-- The timetable is in SMASH below; KHY_OPTION_SMASH_LOOPS=n runs it n times (the house is rebuilt by the
-- next round only if the game rebuilds it; otherwise later rounds hit what is left). KHY_OPTION_SMASH_FROM=s starts
-- later (checking only). KHY_OPTION_SMASH_NUDGE=m aims every shot that far along the wall (a second sample).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
local mode = khy.option and khy.option("proof")
if mode ~= "smash" then return end

local SMASH = {
  standOut = 14,  -- m from the wall for the rockets
  c4Out = 6,      -- m from the wall for the charges
  rocketEvery = 2.5,
  aims = { -6, -5, -4 }, -- m along the wall from the gate's middle for each pair of rockets: the brick left of
                         -- the steel gate (cloud check: charges at 0 stuck on the gate), close together for one breach
  second = { -5.5, -4.5, -5 }, -- the second C4 wave, at the hole
  house = { -5.5, -4.5 },      -- the rockets at the house go through the hole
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

-- KHY_OPTION_SMASH_NUDGE=m moves every aim that far along the wall: a second sample of the same smash (the run has
-- no random numbers, so a seed changes nothing), for telling a real change from chaos in an A/B (G480).
local nudge = tonumber(khy.option("smash_nudge") or "") or 0
-- The camera yaw that puts the crosshair on a point along the wall, from where you stand.
local function yawAt(from, along)
  local target = gate + side * (along + nudge)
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
-- C4 in two waves of three, thrown at the wall's face round the rockets' holes, each wave set off at once
local function wave(t0, aims, pitch, label)
  at(t0, label, function()
    player.teleport(c4Spot, out * -1)
    shared.cb.equip(me, "c4")
  end)
  for k, along in ipairs(aims) do
    local tk = t0 + 1 + (k - 1) * 2.5
    at(tk - 0.6, nil, function() player.view("third", pitch, yawAt(c4Spot, along)) end)
    at(tk, string.format("charge %d thrown at %+.0f m", k, along), function() shared.cb.useHeld("p1") end)
    at(tk + 0.3, nil, function() shared.cb.equip(me, "c4") end)
  end
  at(t0 + 1 + #aims * 2.5 + 0.5, "charges set off", function() charges = charges + (shared.cb.detonate("p1") or 0) end)
end
wave(18, SMASH.aims, -8, "8 m out with C4")
wave(28, SMASH.second, -10, "the second wave, 8 m out with C4")
at(37.5, "rockets at the house through the hole, 14 m out with a bazooka", function()
  player.teleport(rocketSpot, out * -1)
  shared.cb.equip(me, "bazooka")
end)
for k = 1, 4 do
  local t0 = 39 + (k - 1) * SMASH.rocketEvery
  local along = SMASH.house[(k - 1) % #SMASH.house + 1]
  at(t0 - 0.4, nil, function() player.view("third", 2, yawAt(rocketSpot, along)) end)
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
  local here = steps[nextStep]
  local setsUp = here and here.t <= from + 0.01 and here.what and here.what:find("with")
  if setup and not setsUp then steps[nextStep - 1] = setup; nextStep = nextStep - 1 end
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
