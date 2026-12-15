-- town_look.lua (test, G635 KD): the town after G635: its three huts are the Synty-plank shed (shared.hutParts), the
-- pickup parked on the road at the kerb (B.yard.pickup) with the aanhanger behind it. --frames 760; the run starts at
-- f520. Shots: f600 the huts from the road, f700 the pickup and the road from behind it (G711: on town 1, f600 down
-- the street over the pickup, f700 the aanhanger and the pickup from behind; the old views with KHY_OPTION_TOWN_LAYOUT=old).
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
  -- G711: on town 1 (no more KHY_OPTION_TOWN_LAYOUT=old in run.sh) the views are the pickup's, where it parks on town 1's
  -- street: f600 down the street over it toward the first row's houses, f700 from behind it, the aanhanger and the street.
  -- The old placeholder's fixed views (its huts from the old road) with KHY_OPTION_TOWN_LAYOUT=old.
  local old = khy.option("town_layout") == "old"
  local st = f > O + 60 and shared.pickup and shared.pickup.id() and vehicle.state(shared.pickup.id())
  if old then
    if f > O + 60 and f < O + 140 then camera.hold(Vec(200, 3.0, 6), Vec(200, 1.2, -8), { blend = 0 }); player.teleport(Vec(200, 0, 8), Vec(0, 0, -1))
    elseif f >= O + 140 then camera.hold(Vec(166, 3.2, 12), Vec(184, 0.8, 7.8), { blend = 0 }); player.teleport(Vec(164, 0, 13), Vec(1, 0, -0.3)) end
  elseif st and st.pos then
    local r = math.rad(st.yaw or 0)
    local fwd, left = Vec(math.sin(r), 0, math.cos(r)), Vec(math.cos(r), 0, -math.sin(r))
    if f < O + 140 then -- behind and over it, looking on down the street
      camera.hold(st.pos - fwd * 9 + Vec(0, 4.5, 0), st.pos + fwd * 25 + Vec(0, 1.0, 0), { blend = 0 })
      player.teleport(st.pos - fwd * 14, fwd) -- (behind the camera, on the street)
    else -- from the pavement, behind its back corner: the aanhanger and the pickup's side
      camera.hold(st.pos - fwd * 14 + left * 5 + Vec(0, 3.2, 0), st.pos - fwd * 3 + Vec(0, 0.8, 0), { blend = 0 })
      player.teleport(st.pos + fwd * 7, fwd) -- (ahead of it on the street)
    end
  end
end)
