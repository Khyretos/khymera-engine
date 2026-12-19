-- zz_view_scenarios.lua: fixed views of town 1 for proof shots and phone A/B runs (in-order, 19 Dec 2026). Developer builds only.
--
--   house_distance (G430): the player and camera at 100, 60 and 30 m from Rijtjeshuizen 2 (lot 2), 4 s each, looking at it. With
--     KHY_OPTION_DORMANT=1 the house is asleep: past about 70 m from its edge it is the simplified stand-in, nearer the full static
--     model; both must show walls, roof and windows, as with KHY_OPTION_DORMANT=0.
--       PC: KHY_OPTION_DORMANT=1 tests/run.sh house_distance 1080 --shots "540:g430-100m.png,780:g430-60m.png,1020:g430-30m.png"
--       phone: KHY_OPTION_DORMANT=1, KHY_SCENARIO=house_distance:20; screencap 3 s after each "view: house_distance N m" log line
--   lake_view (G605): the camera on the park lake's west shore looking across it (the lake is ocean.frag), still, for GPU ms A/B.
--       KHY_SCENARIO=lake_view:25 (plus the phone bench env), A default, B KHY_LEAN_SKY=0 (lean water and sky off)
-- Each step prints "view: ..." with the frame, so a phone screencap can be timed from the log.
if not console then return end

local run

local function town()
  local L = shared.town1 and shared.town1.layout
  if not L then return nil end
  return L, Vec(L.origin[1], L.origin[2], L.origin[3])
end

local STEPS = {
  house_distance = function(f, L, o)
    local lot = L.lots[2]
    local c = o + Vec(lot.pos[1], 0, lot.pos[2])
    -- from the west (no other building in between; lots 1 and 3 stand 25 m and 148 m along z)
    for k, d in ipairs({ 100, 60, 30 }) do
      local t0 = 300 + (k - 1) * 240
      if f >= t0 and f < t0 + 240 then
        local at = c + Vec(-d, 0, 0)
        if f == t0 then
          player.teleport(at + Vec(0, 0.5, 0), Vec(1, 0, 0))
          local a, dm = dormancy.counts()
          print(("view: house_distance %d m from Rijtjeshuizen 2 at frame %d (shot at frame %d), houses awake %d dormant %d"):format(d, f, t0 + 240 - 60, a, dm))
        end
        camera.hold(at + Vec(0, 2.2, 0), c + Vec(0, 3.5, 0), {})
      end
    end
    return f >= 300 + 3 * 240
  end,
  lake_view = function(f, L, o)
    local P = L.park and L.park.lake
    if not P then return true end
    local c = o + Vec(P.centre[1], 0, P.centre[2])
    local at = c + Vec(-(P.radius[1] + 12), 0, 0)
    if f == 300 then
      player.teleport(at + Vec(0, 0.5, 0), Vec(1, 0, 0))
      print(("view: lake_view on the west shore at frame %d"):format(f))
    end
    if f >= 300 then camera.hold(at + Vec(0, 3.0, 0), c + Vec(0, 0, 0), {}) end
    return false -- holds until the scenario ends
  end,
}

local function start(name)
  if not STEPS[name] then return "view: no view " .. tostring(name) end
  if not (shared.enterTown and shared.town1) then return name .. ": needs town 1" end
  shared.enterTown()
  run = { f = 0, step = STEPS[name], name = name }
  return name .. ": started (town 1 entered; the views start 300 frames later, when its houses have gone to sleep)"
end
shared.viewScenarios = { start = start } -- tests/house_distance.lua starts it at a known frame, so KHY_SHOTS frames line up
for name in pairs(STEPS) do
  console.scenario(name, "A fixed view of town 1 for proof shots (zz_view_scenarios.lua): scenario run " .. name .. " 20", function() return start(name) end)
end

hook.Add("Think", "zz.view_scenarios", function()
  if not run then return end
  run.f = run.f + 1
  local L, o = town()
  if not L then return end
  if run.step(run.f, L, o) then
    print(("view: %s done at frame %d"):format(run.name, run.f))
    run = nil
  end
end)
