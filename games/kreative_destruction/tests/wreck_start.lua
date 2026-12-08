-- wreck_start.lua (test, Kees 2026-12-08 22:53/22:55): the tutorial starts from the baked wreck: no meteorite, no fire,
-- no flames, the pieces already charred; a loose piece of it is picked up, put in the skip and paid for. Needs the
-- bake (wreck_bake.lua) in assets/baked. --frames 900; the run starts at f520 (the cloud's "Getting the site ready").
-- TEST lines: loaded, fires 0, burnt pieces, the piece sold ($). Shots (frames from the run start): f525 the first
-- frame after the load, f600 the wreck close, f880 the skip.
local f, O = 0, 520
local piece, paid = nil, 0
hook.Add("Paid", "zz_wreck_start", function(_, dollars, mat, mass)
  paid = paid + dollars
  print(("TEST paid: $%.2f for %.1f kg %s"):format(dollars, mass, tostring(mat)))
end)
hook.Add("Think", "zz_wreck_start", function()
  f = f + 1
  local H = shared.meteorHouse
  if not H then return end
  local at = H.hit or H.pos
  if f == O + 2 then
    local fires = shared.burn and shared.burn.count() or -1
    print(("TEST frame 1: smashed %s, baked %s, fires %d, burnt pieces %d, the rock %s"):format(tostring(H.smashed), tostring(not H.baking),
      fires, breakable.char and breakable.char(H.id) or -1, tostring(shared.meteorRock)))
  elseif f == O + 120 then -- a loose piece of the wreck (not held to the slab), the biggest a person can carry
    local best
    for _, q in ipairs(carry.inside(at - Vec(7, 1, 7), at + Vec(7, 3, 7)) or {}) do
      if q.mass > 2 and q.mass < 25 and (not best or q.mass > best.mass) then best = q end
    end
    piece = best
    print(("TEST a wreck piece: %s"):format(best and ("%.1f kg at %s"):format(best.mass, tostring(best.pos or best.center)) or "none"))
    if best then
      local lo, hi = shared.economy.bounds()
      local mid = (lo + hi) * 0.5
      player.teleport(mid + Vec(0, 0, -2.5), Vec(0, 0, 1))
      if carry.pickUp(best.body) then print("TEST placed in the skip: " .. tostring(carry.place(mid + Vec(0, 0.8, 0)))) end
    end
  elseif f == O + 220 then
    shared.skipPayOut()
  elseif f == O + 370 then
    print(("TEST money $%.2f, paid $%.2f"):format(shared.state.money or 0, paid))
    local ok = H.smashed and (shared.burn and shared.burn.count() or 0) == 0 and (breakable.char(H.id) or 0) > 0 and paid > 0
    print("TEST " .. (ok and "PASS" or "FAIL") .. " wreck_start")
  end
  if at and f <= O + 100 then
    camera.hold(Vec(at.x, 0, at.z) + Vec(-14, 9, 10), Vec(at.x, 1.2, at.z), { blend = 0 })
  elseif f == O + 101 then camera.release(0) end
end)
