-- shop_yard.lua (test, G303; Kees 2026-12-12 19:53 "Computer stands in the yard close to the hut"): you come to town
-- with the yard open; the tools computer then stands at the yard by the office (it went with you to town before).
-- At the yard you walk up to it, open it and buy the claw hammer. --frames 1250; the run starts at f520.
-- TEST lines: where the computer stands after town, after the yard; the shop opens there; the buy.
-- Shots: f600 the town (where it stood before), f800 the yard office with the computer, f1100 the shop open there.
local f, O = 0, 520
local S = shared.state
local shop = shared.shop
local function where() local p = shop.spot(); return p and ("(%.0f, %.0f)"):format(p.x, p.z) or "in your inventory" end
hook.Add("Think", "zz_shop_yard", function()
  f = f + 1
  if f == O + 10 then
    S.yardAccess = true
    print("TEST before town, in the hut: " .. where())
    shared.enterTown()
  elseif f == O + 30 then
    print("TEST after town: " .. where())
  elseif f == O + 100 then
    shared.yard.enter()
    print("TEST at the yard: " .. where() .. ", the office " .. tostring(shared.yard.computerAt and "" or "") ..
      (shared.yard.shopAt and ("(by the office at %s)"):format(tostring(shared.yard.shopAt())) or ""))
  elseif f == O + 120 then
    local sp = shop.spot()
    player.teleport(Vec(sp.x, sp.y, sp.z + 1.4), Vec(0, 0, -1))
  elseif f == O + 400 then
    S.money = 25
    shop.setOpen(true)
  elseif f == O + 410 then
    print(("TEST open at the yard: %s"):format(tostring(shop.open())))
    shop.page("claw")
  elseif f == O + 500 then shop.press("buy")
  elseif f == O + 560 then shop.press("confirm")
  elseif f == O + 600 then
    print(("TEST bought at the yard: claw owned %s, $%.2f left"):format(tostring(S.owned and S.owned.claw == true), S.money))
  end
  if f >= O + 68 and f <= O + 81 then
    local t = shared.balance.town and shared.balance.town.start
    local p = player.position()
    camera.hold(p + Vec(6, 6, 10), p + Vec(0, 0.5, -6), { blend = 0 })
  elseif f >= O + 268 and f <= O + 281 then
    local sp = shop.spot()
    if sp then camera.hold(sp + Vec(5.5, 3.2, 6.5), sp + Vec(-2, 0.8, 0), { blend = 0 }) end
  elseif f == O + 82 or f == O + 282 then camera.release(0) end
end)
