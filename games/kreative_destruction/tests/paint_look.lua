-- paint_look.lua (test, G448): the pickup and the aanhanger in town, painted by vehicle.paint (red main, blue second,
-- yellow third) to see which parts each model_cuts.json slot holds. --frames 720 (the run starts at f520).
-- Shots: f600 side, f640 back corner, f680 from above. TEST lines: the slots each vehicle has.
local f, O = 0, 520
local pid, tid
local VIEWS = { [600] = { side = 7.5, up = 2.0, back = 1.0 }, [640] = { side = 5.5, up = 3.5, back = -9.0 },
                [680] = { side = 1.0, up = 10.0, back = -2.5 } }
local SET = { main = Vec(0.85, 0.08, 0.06), secondary = Vec(0.08, 0.2, 0.9), tertiary = Vec(0.95, 0.85, 0.05) }
hook.Add("Think", "zz_paint_look", function()
  f = f + 1
  if f == O + 10 then
    shared.state.yardAccess, shared.state.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  elseif f == O + 50 then
    pid, tid = shared.pickup.id(), shared.trailer.id()
    if khy.option("paint") ~= "none" then
      for name, id in pairs({ pickup = pid, trailer = tid }) do
        local p = id and vehicle.paint(id, SET)
        print(("TEST %s slots: %s"):format(name, p and table.concat(p.slots or {}, ",") or "none"))
      end
    end
  end
  for at, v in pairs(VIEWS) do
    if pid and f >= at - 12 and f <= at + 1 then
      local st = vehicle.state(pid)
      local r = math.rad(st.yaw or 0)
      local fwd, right = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
      local mid = st.pos + fwd * -3.0 + Vec(0, 0.8, 0)
      camera.hold(mid + right * v.side + fwd * v.back + Vec(0, v.up, 0), mid, { blend = 0 })
    elseif f == at + 2 then
      camera.release(0)
    end
  end
end)
