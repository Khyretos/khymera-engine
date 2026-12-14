-- yard.lua (test, G303 G304 G315 G329): the yard as KD's second place. Your pickup on the town's road, three pieces in
-- its bed (wood, steel, brick), E "Drive to the yard" (yard.trip), the load put in the mixed bin and cashed out on KD's
-- money, the yard upgraded to level 2 (wood and metal bins), the sort map board's card opened, and back to town.
-- --frames 420. TEST lines at each step. Shots: f200 the yard from above, f360 at the sort map board.
local f, Y, S = 0, nil, shared.state
local made = {}
local function piece(at, size, material)
  local s = breakable.structure { pos = at, ground = false, parts = { { pos = Vec(0, size.y / 2, 0), size = size, material = material, chunk = 0 } } }
  local b = s and (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
  if b then made[#made + 1] = b end
end
hook.Add("Think", "zz_yard", function()
  f = f + 1
  Y = shared.yard
  if f == 10 then
    -- G315: no yard without the contractor's waiver, then the waiver (intro.lua's signIt sets S.yardAccess) lets you in
    S.yardAccess = nil
    local ok, why = Y.enter()
    print(("TEST yardAccess before the waiver: %s, yard.enter %s (%s)"):format(tostring(S.yardAccess), tostring(ok), tostring(why)))
    S.yardAccess = true -- as the waiver does
    hook.Run("WaiverSigned", "test")
    print(("TEST yardAccess after the waiver: %s; %s"):format(tostring(S.yardAccess), ok and "FAIL (entered without it)" or "PASS waiver"))
    S.vehicles, S.money = { pickup = true }, 3000
    shared.enterTown()
  elseif f == 40 then
    local bed = Y.townBed()
    local c = bed and bed.centre
    -- with the Synty art the pickup is a real vehicle and the stand-in bed is not built (BUILD on 948658599: bins 0
    -- pieces): its bed's middle, in its own space (+z its front; B.yard.pickup rear, bed, bedFloor), as pickup.lua reads it
    local pid = not c and shared.pickup and shared.pickup.id and shared.pickup.id()
    local st = pid and vehicle.state(pid)
    if st and st.pos then
      local P = shared.balance.yard.pickup or {}
      local z, y, r = (P.rear or -2.6) + (P.bed or 2) / 2, (P.bedFloor or 0.9) + 0.1, math.rad(st.yaw or 0)
      c = st.pos + Vec(z * math.sin(r), y, z * math.cos(r))
    end
    print(("TEST town pickup bed at %s (%s)"):format(tostring(c), bed and "stand-in" or (pid and "real pickup" or "none")))
    if c then
      piece(c + Vec(-0.6, 0.1, 0), Vec(1.0, 0.1, 0.3), "wood")
      piece(c + Vec(0.3, 0.1, -0.4), Vec(0.8, 0.12, 0.12), "steel")
      piece(c + Vec(0.4, 0.1, 0.4), Vec(0.4, 0.25, 0.3), "brick")
    else
      print("TEST FAIL yard: no pickup bed in town")
    end
  elseif f == 100 then
    local ok, n, kg = Y.trip("yard")
    print(("TEST drove to the yard: %s, %s pieces, %.1f kg, player at %s"):format(tostring(ok), tostring(n), kg or -1, tostring(player.position())))
  elseif f == 150 then
    local v = Y.vehicles.Pickup or { kind = "Pickup", fleet = true } -- (the real pickup has no stand-in entry)
    local kg, pay = Y.load(v)
    print(("TEST yard pickup holds %.1f kg, pays about $%.2f; bins %d, yard level %d, parking errors %d"):format(kg, pay, #Y.bins, Y.level(), #Y.parkingErrors))
    -- unload into the mixed bin (as a player would carry them)
    local mixed
    for _, b in ipairs(Y.bins) do if b.name == "Mixed bin" then mixed = b end end
    for i, b in ipairs(made) do
      if carry.piece(b) and carry.pickUp(b) then carry.place(mixed.pos + Vec(-1 + i * 0.6, 0.6, 0)) end
    end
  elseif f == 190 then
    local mixed
    for _, b in ipairs(Y.bins) do if b.name == "Mixed bin" then mixed = b end end
    local list, total = Y.binContents(mixed)
    local before = S.money
    local paid = Y.cash(mixed)
    print(("TEST mixed bin held %d pieces worth $%.2f; cashed $%.2f, money %.2f -> %.2f"):format(#list, total, paid, before, S.money))
  elseif f >= 195 and f <= 200 then
    local O = shared.balance.yard.offset
    camera.hold(O + Vec(-10, 45, -45), O + Vec(-10, 0, -72), { blend = 0 })
    if f == 200 then timer.Simple(0.05, function() camera.release(0) end) end
  elseif f == 220 then
    local r, nxt = Y.upgrade()
    print(("TEST upgrade: %s to level %s, money %.2f, bins %d, wood goes to %s, glass goes to %s"):format(r, tostring(nxt and nxt.level), S.money, #Y.bins,
      tostring(Y.sortedTo("wood")), tostring(Y.sortedTo("glass"))))
  elseif f == 260 then
    player.teleport(shared.balance.yard.offset + Vec(-44, 0, -59.5), Vec(0, 0, -1))
  elseif f == 300 then
    local n = 0
    for _ in Y.mapRml():gmatch('class="row') do n = n + 1 end
    print(("TEST at the sort map board: card open %s, %d rows"):format(tostring(Y.mapOpen()), n))
  elseif f == 380 then
    local ok, n = Y.trip("town")
    print(("TEST drove to town: %s, %s pieces, player at %s"):format(tostring(ok), tostring(n), tostring(player.position())))
  end
end)
