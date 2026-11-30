-- nail_collect.lua: pulled nails land, get picked up and are paid at the skip (Kees 2026-11-30: "the pulled nails should
-- be physical objects you can pick up", "a magnet tool", "empty them into the container"). Runs on the plank hut
-- (KHY_OPTION_HUT_MODEL=none), --frames 420. A nail is pulled on the sweet spot; TEST lines: it lies on the ground, the
-- magnet (the tool, trigger held) draws it into the toolbelt from 3 m, and standing by the skip pays it out.
local f, holding, firing, a = 0, false, false, nil
shared.tools.fakeInput = { held = function(x) return (x == "aim" and holding) or (x == "fire" and firing) end,
  pressed = function() return false end }
local N, S = shared.nails, shared.state
local function pick()
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and n.pos.y > 1.0 and n.pos.y < 1.5 and not n.gone then return n end
  end
end
local money0, steppedBack
hook.Add("Think", "zz_collect", function()
  f = f + 1
  if f == 30 then
    a = pick()
    player.teleport(Vec(a.pos.x + 0.35, 0, a.pos.z + 0.9), Vec(-0.35, 0, -1))
  end
  if f == 60 then holding = true; N.start(shared.balance.tools[1], { pos = a.pos }) end
  if holding and f < 200 and N.pulling() and N.pulling().t >= 0.65 then holding = false end
  -- out: he steps back 3 m at once, so the nail lands where he isn't (walking over it would take it)
  if a and a.gone and not steppedBack then steppedBack = true; player.teleport(player.position() + Vec(3, 0, 1.5), Vec(-1, 0, 0)) end
  if f == 270 then
    local l = shared.looseNails[1]
    print(("TEST pulled: gone %s, nails lying %d%s"):format(tostring(a.gone), #shared.looseNails,
      l and (" at height %.2f m"):format(l.pos.y) or ""))
    -- 3 m off it (not walking over it), magnet in hand
    S.tools.magnet = true
    print("TEST magnet in hand: " .. tostring(shared.tools.equip("magnet")))
  end
  if f == 280 then firing = true end
  if f == 350 then
    firing = false
    print(("TEST magnet: lying %d, toolbelt %d nails $%.2f"):format(#shared.looseNails, S.toolbelt and S.toolbelt.count or 0,
      S.toolbelt and S.toolbelt.pay or 0))
    money0 = S.money
    local lo, hi = shared.economy.bounds()
    player.teleport(Vec((lo.x + hi.x) / 2, 0, hi.z + 0.8), Vec(0, 0, -1))
  end
  if f == 380 then
    print(("TEST skip: toolbelt %d, paid $%.2f"):format(S.toolbelt and S.toolbelt.count or 0, (S.money or 0) - (money0 or 0)))
  end
end)
