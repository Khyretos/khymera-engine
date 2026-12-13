-- town_look.lua (test, G635 KD): the town after G635: its three huts are the Synty-plank shed (shared.hutParts), the
-- pickup parked on the road at the kerb (B.yard.pickup) with the aanhanger behind it. --frames 760; the run starts at
-- f520. Shots: f600 the huts from the road, f700 the pickup and the road from behind it.
local f, O = 0, 520
hook.Add("Think", "zz_town_look", function()
  f = f + 1
  if f == O + 10 then
    shared.state.yardAccess, shared.state.vehicles = true, { pickup = true, trailer = true }
    shared.enterTown()
  elseif f == O + 60 then
    local st = shared.pickup and shared.pickup.id() and vehicle.state(shared.pickup.id())
    print(("TEST pickup at %s yaw %.0f"):format(tostring(st and st.pos), st and st.yaw or -1))
    for i = 1, 3 do
      local h = shared.structures["town_hut_" .. i]
      print(("TEST town hut %d at %s, %d parts"):format(i, tostring(h and h.origin), h and #h.parts or 0))
    end
  end
  if f > O + 60 and f < O + 140 then camera.hold(Vec(200, 3.0, 6), Vec(200, 1.2, -8), { blend = 0 }); player.teleport(Vec(200, 0, 8), Vec(0, 0, -1))
  elseif f >= O + 140 then camera.hold(Vec(166, 3.2, 12), Vec(184, 0.8, 7.8), { blend = 0 }); player.teleport(Vec(164, 0, 13), Vec(1, 0, -0.3)) end
end)
