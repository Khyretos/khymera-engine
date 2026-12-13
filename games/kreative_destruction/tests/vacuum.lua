-- vacuum.lua (test): the vacuum cleaner (K7, Kees 2026-12-03). Runs on the plank hut (KHY_OPTION_HUT_MODEL=none),
-- --frames 460; with POLYGON_Town installed add KHY_OPTION_METEOR=off (the meteorite's debris trims the hut's pieces).
-- A blast knocks pieces off a wall; the player stands behind the nearest small ones, looking at them, the vacuum in
-- hand, trigger held for 3 s. TEST lines: the small pieces near the nozzle before and after, the bag (kg, pieces), the
-- 0.1 kg hand minimum (a light piece is not offered for pick-up), then standing by the skip empties the bag and pays.
local f, firing = 0, false
shared.tools.fakeInput = { held = function(x) return x == "fire" and firing end, pressed = function() return false end }
local S, B = shared.state, shared.balance
local V = B.vacuum
local target, money0
local function small()
  local me = player.position()
  local out = {}
  for _, p in ipairs(carry.inside(me - Vec(6, 3, 6), me + Vec(6, 3, 6))) do
    if math.max(p.size.x, p.size.y, p.size.z) <= V.size and p.mass <= V.mass then out[#out + 1] = p end
  end
  return out
end
local function near(at, r)
  local n = 0
  for _, p in ipairs(small()) do if (p.pos - at):length() <= r then n = n + 1 end end
  return n
end

hook.Add("Think", "zz_vacuum", function()
  f = f + 1
  if f == 40 then
    -- a nail on the front wall, so he stands outside it in the open (G635: any wall's nail stood him in the shed)
    local nail
    for _, n in ipairs(shared.hut and shared.hut.nails or {}) do
      if n.out and n.out.z > 0.5 and n.pos.y > 0.6 and n.pos.y < 1.4 then nail = n; break end
    end
    local at = nail and nail.pos or Vec(0, 1.2, 0)
    player.teleport(at + Vec(0, 0, 4), Vec(0, 0, -1))
    print(("TEST blast: %d bonds"):format(breakable.blast(at, 0.9, 6000, 2)))
  end
  if f == 200 then
    local list = small()
    local me = player.position()
    table.sort(list, function(a, b) return (a.pos - me):length() < (b.pos - me):length() end)
    target = list[1]
    local light = 0
    -- by what its stuff weighs (p.solid): the physics gives every loose piece at least 0.1 kg
    for _, p in ipairs(list) do if (p.solid or p.mass) < B.handMinKg then light = light + 1 end end
    print(("TEST small pieces about: %d (%d under %.1f kg)"):format(#list, light, B.handMinKg))
    for _, p in ipairs(list) do
      if (p.solid or p.mass) < B.handMinKg then
        print(("TEST hand minimum: a %.3f kg piece (weighs %.2f kg) offered for pick-up: %s"):format(p.solid or p.mass, p.mass,
          tostring(shared.carryWorth(p) and true or false)))
        break
      end
    end
    if target then
      local fwd = camera.forward()
      local flat = Vec(fwd.x, 0, fwd.z):normalized()
      player.teleport(Vec(target.pos.x, 0, target.pos.z) - flat * 1.4, flat)
    end
    S.tools.vacuum = true
    print("TEST vacuum in hand: " .. tostring(shared.tools.equip("vacuum")))
  end
  if f == 220 and target then
    local fwd = camera.forward()
    local nz = player.position() + Vec(0, 0.5, 0) + Vec(fwd.x, 0, fwd.z):normalized() * 0.7
    print(("TEST before: %d small pieces within %.1f m of the nozzle"):format(near(nz, V.reach), V.reach))
    firing = true
  end
  if f == 400 then
    firing = false
    local fwd = camera.forward()
    local nz = player.position() + Vec(0, 0.5, 0) + Vec(fwd.x, 0, fwd.z):normalized() * 0.7
    local b = S.bag or { kg = 0, count = 0, pay = 0 }
    print(("TEST after 3 s: %d small pieces within %.1f m; the bag %.2f kg in %d pieces, worth $%.2f (holds %d kg)"):format(
      near(nz, V.reach), V.reach, b.kg, b.count, b.pay, V.bag))
    money0 = S.money
    local lo, hi = shared.economy.bounds()
    player.teleport(Vec((lo.x + hi.x) / 2, 0, hi.z + 0.8), Vec(0, 0, -1))
  end
  if f == 440 then
    local b = S.bag or { kg = 0 }
    print(("TEST skip: bag now %.2f kg, paid $%.2f"):format(b.kg, (S.money or 0) - (money0 or 0)))
  end
end)
