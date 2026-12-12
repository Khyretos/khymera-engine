-- zz_sledge_wreck.lua: the "sledge_wreck" scenario (G471, QW 2026-12-08): the same sledge wreck of the shed every run,
-- for frame and physics numbers with and without the early rest for heaps (KHY_STILL_PARTS_REST=1), on the PC and the
-- phone. Developer builds only (console is nil in an exported game).
--
--   scenario run sledge_wreck 40          (console, Shift+`)
--   KHY_OPTION_GIVE=sledge KHY_FIXED_DT=60 KHY_SCENARIO=sledge_wreck:40 ./kreative_destruction   (runs it, then quits)
--
-- The sledge in hand (KHY_OPTION_GIVE=sledge), then eight full-charge sweet-spot swings (fire held
-- 1.2 s, as tests/sledge_shed.lua) from four fixed spots in front of the shed, two each, one every 2.5 s; the rest of
-- the time the pieces settle. Every step counts frames from the start, so with KHY_FIXED_DT=60 each run does the same.
-- What it did goes to the log as "sledge_wreck:" lines (swings, bonds broken, the shed's pieces before and after).
if not console then return end

local SW = {
  spots = { -0.9, 0.6, 1.4, -1.6 }, -- m along the shed's front from its middle, a step out from the front wall
  out = 2.8,                        -- m from the shed's middle to where the player stands (tests/sledge_shed.lua)
  every = 150,                      -- frames between swings
  hold = 72,                        -- frames the fire button is held: 1.2 s, the sweet spot of the 1.3 s charge
  swings = 8,
}

local run -- the running wreck: frame count, swing, totals; nil when none runs
local fire, pressedAt = false, -1

local function drive()
  if not run then return end
  run.f = run.f + 1
  local f = run.f
  local k = math.floor((f - 1) / SW.every) -- this swing's number, from 0
  local at = (f - 1) % SW.every
  if k < SW.swings then
    local hut = shared.hut
    if at == 0 and hut and hut.centre then
      local x = SW.spots[(k % #SW.spots) + 1]
      player.teleport(hut.centre + Vec(x, 0, SW.out), Vec(0, 0, -1))
    elseif at == 10 then
      fire, pressedAt = true, f
    elseif at == 10 + SW.hold then
      fire = false
    end
  elseif f == SW.swings * SW.every + 1 then
    fire = false
    shared.tools.fakeInput = nil -- the real input again
  end
  if f % 600 == 0 or f == SW.swings * SW.every + 1 then
    local id = shared.structures and shared.structures.hut and shared.structures.hut.id
    -- G298: pieces asleep in the air now (every piece checked), and how many breakable.supportedSleep woke so far
    local hangingNow, hangingWoken = -1, -1
    if breakable.hanging then hangingNow, hangingWoken = breakable.hanging() end
    print(("sledge_wreck: frame %d, %d swings, %d bonds broken, shed pieces %d (were %d), asleep in the air %d (woken %d)"):format(f,
      run.swung, run.broken, id and breakable.pieces(id) or -1, run.before, hangingNow, hangingWoken))
  end
end

hook.Add("ToolHit", "zz.sledge_wreck", function(t, hit, broken, mat, rel)
  if not run then return end
  run.swung = run.swung + 1
  run.broken = run.broken + (broken or 0)
end)
hook.Add("Think", "zz.sledge_wreck", drive)

console.scenario("sledge_wreck", "The shed wrecked with 8 sledge swings, then it settles: scenario run sledge_wreck 40", function()
  if not (shared.tools and shared.hut and shared.hut.centre) then return "sledge_wreck: needs the shed and tools.lua" end
  local cur = shared.tools.current and shared.tools.current()
  if not (cur and cur.id == "sledge") and shared.tools.equip then shared.tools.equip("sledge") end
  cur = shared.tools.current and shared.tools.current()
  if not (cur and cur.id == "sledge") then return "sledge_wreck: start with KHY_OPTION_GIVE=sledge (the sledge in hand)" end
  local id = shared.structures and shared.structures.hut and shared.structures.hut.id
  run = { f = 0, swung = 0, broken = 0, before = id and breakable.pieces(id) or -1 }
  shared.tools.fakeInput = {
    held = function(a) return a == "fire" and fire end,
    pressed = function(a) return a == "fire" and fire and run and run.f == pressedAt end,
  }
  return ("sledge_wreck: %d swings from %d spots, the shed has %d pieces"):format(SW.swings, #SW.spots, run.before)
end)
