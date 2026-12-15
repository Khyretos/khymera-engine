-- zz_town_wreck_walk.lua: the "town_wreck_walk" scenario (G430 after-destruction A/B, in-order 2026-12-15). Developer builds only.
-- Town 1, three houses blasted (no hand play), then a walk 110 m away, a 10 s settle, then 10 s measured: fps average, 1% low,
-- breakable.count() and dormancy.counts(). Run it with KHY_OPTION_DORMANT=1 and =0 (same build, 3 runs each); a house asleep
-- should stop costing physics once its player is far, so the wreck of three houses is where dormancy has to show.
--
--   KHY_OPTION_DORMANT=1 KHY_SCENARIO=town_wreck_walk:45 ./kreative_destruction       (runs it, then quits; real time, NOT KHY_FIXED_DT)
--   phone: the same env through --esa env (KHY_OPTION_DORMANT=1 / 0, KHY_SCENARIO=town_wreck_walk:45)
-- Log lines "town_wreck_walk: ..." (TEST-style, grep them). The scenario's own JSON also records the whole 45 s.
if not console then return end

local run
local PHASE = { blast = 120, away = 600, settle = 1200, done = 1800 } -- frames from the start (about 60 per second)

local function lotAt(L, i) return L.lots[i] end

console.scenario("town_wreck_walk", "Town 1: 3 houses blasted, a walk 110 m away, then fps / 1% low / breakable.count with dormancy on or off: scenario run town_wreck_walk 45", function()
  if not (shared.enterTown and shared.town1 and shared.town1.layout) then return "town_wreck_walk: needs town 1 (KD with the town layout)" end
  shared.enterTown()
  run = { f = 0, dts = {}, houses = 0 }
  return ("town_wreck_walk: started, KHY_OPTION_DORMANT=%s"):format(tostring(khy.option("dormant")))
end)

hook.Add("Think", "zz.town_wreck_walk", function()
  if not run then return end
  run.f = run.f + 1
  local f = run.f
  local L = shared.town1 and shared.town1.layout
  if not L then return end
  local o = Vec(L.origin[1], L.origin[2], L.origin[3])
  -- three houses, 150 frames apart: stand 14 m off its corner (it wakes at 8 m from its edge), then three blasts through it
  for k = 1, 3 do
    local t0 = PHASE.blast + (k - 1) * 150
    local lot = lotAt(L, k)
    if lot then
      local c = o + Vec(lot.pos[1], 0, lot.pos[2])
      if f == t0 then player.teleport(c + Vec(-14, 0.5, -14)) end
      if f == t0 + 30 or f == t0 + 50 or f == t0 + 70 then
        local n = breakable.blast(c + Vec(0, 1.5, 0), 5.0, 300000, 4)
        print(("town_wreck_walk: house %d blast at frame %d broke %d bonds"):format(k, f, n))
      end
    end
  end
  if f == PHASE.away then
    local lot = lotAt(L, 1)
    player.teleport(o + Vec(lot.pos[1] - 110, 0.5, lot.pos[2]))
    local a, d = dormancy.counts()
    print(("town_wreck_walk: 110 m away at frame %d: houses awake %d dormant %d, breakables %d"):format(f, a, d, breakable.count()))
  end
  if f == PHASE.settle then
    local a, d = dormancy.counts()
    print(("town_wreck_walk: measuring from frame %d: awake %d dormant %d, breakables %d"):format(f, a, d, breakable.count()))
  end
  if f > PHASE.settle and f <= PHASE.done then run.dts[#run.dts + 1] = khy.dt() end
  if f == PHASE.done then
    local n, sum = #run.dts, 0
    for _, v in ipairs(run.dts) do sum = sum + v end
    table.sort(run.dts)
    local worst = math.max(1, math.floor(n * 0.01))
    local w = 0
    for i = n - worst + 1, n do w = w + run.dts[i] end
    local a, d = dormancy.counts()
    print(("town_wreck_walk: RESULT dormant=%s frames %d, fps avg %.1f, 1%% low %.1f, breakables %d, houses awake %d dormant %d"):format(
      tostring(khy.option("dormant")), n, n / math.max(sum, 1e-6), worst / math.max(w, 1e-6), breakable.count(), a, d))
    run = nil
  end
end)
