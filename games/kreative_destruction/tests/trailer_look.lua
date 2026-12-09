-- trailer_look.lua (test, G489): the aanhanger parked behind the pickup in town, looked at from three sides for
-- before/after shots of its bed (--frames 700; the run starts at f520, after the cloud's "Getting the site ready").
-- Shots: f600 from the back corner high, f640 from the side low, f680 from above. TEST lines: its body and bed boxes.
local f, O = 0, 520
local tid
local VIEWS = { [600] = { side = 5.5, up = 3.2, back = -7.5 }, [640] = { side = 6.5, up = 1.1, back = -2.5 },
                [680] = { side = 0.8, up = 8.5, back = -3.6 } }
hook.Add("Think", "zz_trailer_look", function()
  f = f + 1
  if f == O + 10 then
    shared.state.yardAccess, shared.state.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  elseif f == O + 50 then
    tid = shared.trailer.id()
    local st = tid and vehicle.state(tid)
    print(("TEST trailer %s at %s yaw %.0f"):format(tostring(tid), tostring(st and st.pos), st and st.yaw or -1))
  end
  for at, v in pairs(VIEWS) do
    if tid and f >= at - 12 and f <= at + 1 then
      local st = vehicle.state(tid)
      local r = math.rad(st.yaw or 0)
      local fwd, right = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
      local mid = st.pos + fwd * -3.6 + Vec(0, 0.7, 0)
      camera.hold(mid + right * v.side + fwd * v.back + Vec(0, v.up, 0), mid, { blend = 0 })
    elseif f == at + 2 then
      camera.release(0)
    end
  end
end)
