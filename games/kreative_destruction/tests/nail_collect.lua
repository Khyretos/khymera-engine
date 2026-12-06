-- nail_collect.lua: pulled nails land, get picked up and are paid at the skip (Kees 2026-11-30: "the pulled nails should
-- be physical objects you can pick up", "a magnet tool", "empty them into the container"). Runs on the plank hut
-- (KHY_OPTION_HUT_MODEL=none), --frames 420. A nail is pulled on the sweet spot; TEST lines: it lies on the ground 3 m
-- off; walking to within the belt magnet's area (B.beltMagnet.radius, Kees 2026-12-06: no tool in the hands) it flies
-- to the magnet at the hip and stays stuck there, the magnet's kg goes up; standing by the skip pays it out.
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
    print(("TEST magnet: owned %s, not a tool in the bar %s"):format(tostring(S.magnet), tostring(not S.tools.magnet)))
    -- KHY_OPTION_MAGNET_SHOT=1: 40 more nails round it (the cluster on the magnet, for the proof shot)
    local l2 = shared.looseNails[1]
    if l2 and khy.option("magnet_shot") == "1" then
      for k = 1, 40 do shared.beltMagnet.drop(l2.pos + Vec(math.cos(k) * 0.4, 0, math.sin(k) * 0.4)) end
    end
    -- step to 1.5 m of it: inside the magnet's area, not on top of it
    if l2 then
      local me = player.position()
      local away = Vec(me.x - l2.pos.x, 0, me.z - l2.pos.z):normalized()
      player.teleport(Vec(l2.pos.x, 0, l2.pos.z) + away * 1.5, away * -1)
    end
  end
  if f == 296 and khy.option("magnet_shot") == "1" then -- out in the open for the proof shot (the nails stay on it)
    local st = (shared.site and shared.site.start) or Vec(0, 0, 6)
    player.teleport(Vec(st.x, 0, st.z), Vec(1, 0, 0))
  end
  if f == 300 and khy.option("magnet_shot") == "1" then -- close on the hip (the proof shot)
    local fr2 = shared.beltMagnet.frame.pos
    local fw = player.facing()
    local side = Vec(fw.z, 0, -fw.x)
    camera.hold(fr2 + side * 0.75 + fw * 0.35 + Vec(0, 0.15, 0), fr2, { blend = 0 })
  end
  if f == 330 then
    local fr = shared.beltMagnet.frame
    local me = player.position()
    print(("TEST magnet: lying %d, on the magnet %d nails drawn %d, %.3f kg $%.2f, hangs %.2f m up %.2f m to the side"):format(
      #shared.looseNails, S.toolbelt and S.toolbelt.count or 0, shared.beltMagnet.stuck(), S.toolbelt and S.toolbelt.kg or 0,
      S.toolbelt and S.toolbelt.pay or 0, fr.pos.y - me.y, Vec(fr.pos.x - me.x, 0, fr.pos.z - me.z):length()))
  end
  if f == 350 then
    money0 = S.money
    local lo, hi = shared.economy.bounds()
    player.teleport(Vec((lo.x + hi.x) / 2, 0, hi.z + 0.8), Vec(0, 0, -1))
  end
  if f == 380 then
    print(("TEST skip: toolbelt %d, paid $%.2f"):format(S.toolbelt and S.toolbelt.count or 0, (S.money or 0) - (money0 or 0)))
  end
end)
