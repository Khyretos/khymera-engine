-- pickup_upright.lua: does the pickup stay on its wheels (BUILD 8041047ae: pickup_ramp.lua's last frame showed it on its
-- roof). --frames 900. Into town, then the truck is only watched (f 30-300), driven straight (300-500, RT full), a hard
-- left at speed (500-650) and left to stand (650-900). Every 30 frames: up.y, speed, wheels on the ground; and when it
-- first goes past 60 degrees over, the frame and what it was doing. The flip reset (chunk C, KHY_OPTION_TRUCK_CB) puts it
-- back after 2 s: "TEST reset" says when up.y came back over 0.9.
-- TEST lines: the samples, "TEST over at f.. (phase)", "TEST reset at f..", and the lowest up.y per phase.
local f, S = 0, shared.state
local phase, overAt, low = "watch", nil, {}
hook.Add("Think", "zz_upright", function()
  f = f + 1
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
  end
  local id = shared.pickup and shared.pickup.id()
  local st = id and vehicle.state(id)
  if not (st and st.up) then return end
  if f == 300 then
    phase = "drive" -- (driven by the test with nobody in it: the CB pad controls would set the pedals each frame)
  end
  if f >= 300 and f < 650 then
    if st.parked and vehicle.park then vehicle.park(id, false) end -- (parked: asleep; pedals alone do not wake it, BUILD 16 Dec: speed 0.0)
    vehicle.drive(id, { throttle = 1, brake = 0, steer = f >= 500 and -1 or 0, handBrake = 0 })
    if f == 500 then phase = "hard left" end
  end
  if f == 650 then phase = "stand"; vehicle.drive(id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 }) end
  low[phase] = math.min(low[phase] or 1, st.up.y)
  if not overAt and st.up.y < 0.5 then
    overAt = f
    print(("TEST over at f%d (%s): up.y %.2f speed %.1f wheels %d"):format(f, phase, st.up.y, st.speed or 0, st.wheelsOnGround or -1))
  elseif overAt and overAt > 0 and st.up.y > 0.9 then
    print(("TEST reset at f%d (%.1f s after going over)"):format(f, (f - overAt) / 60))
    overAt = -1
  end
  if f % 30 == 0 then
    print(("TEST f%d %s: up.y %.2f speed %.1f wheels %d pos %.1f %.1f %.1f"):format(f, phase, st.up.y, st.speed or 0,
      st.wheelsOnGround or -1, st.pos.x, st.pos.y, st.pos.z))
  end
  if f == 890 then
    for _, k in ipairs({ "watch", "drive", "hard left", "stand" }) do
      print(("TEST lowest up.y while %s: %.2f"):format(k, low[k] or -1))
    end
  end
end)
