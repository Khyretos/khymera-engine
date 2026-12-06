-- shop_pages.lua (test): the shop's list and a tool's page (shop.lua; Kees 2026-12-06: "a list with thumbnails; click
-- one for a description/usage page; confirm buys it, and the tool goes to the tool wall"). --frames 640 (each state held 150 updates, so a shot lands in it however long the start takes).
-- TEST lines: the list is open; the claw hammer's page; Buy asks to confirm (nothing bought yet); Confirm buys it
-- (money down by its price, the claw owned, on the base's wall when there is a base).
local f = 0
local S = shared.state
local shop = shared.shop
hook.Add("Think", "zz_shop", function()
  f = f + 1
  if f == 12 then local sp = shop.spot(); player.teleport(Vec(sp.x + 0.9, sp.y, sp.z), Vec(-1, 0, 0)) end -- at the computer
  if f == 20 then S.money = 25; shop.setOpen(true) end
  if f == 24 then print(("TEST open: %s, page %s"):format(tostring(shop.open()), tostring(shop.view()))) end
  if f == 170 then shop.page("claw") end
  if f == 174 then print(("TEST page: %s"):format(tostring(shop.view()))) end
  if f == 320 then shop.press("buy") end
  if f == 324 then
    local p, c = shop.view()
    print(("TEST buy pressed: page %s, confirm %s, claw owned %s, $%.2f"):format(tostring(p), tostring(c), tostring(S.tools.claw == true), S.money))
  end
  if f == 470 then shop.press("confirm") end
  if f == 474 then
    local ok = S.tools.claw == true
    local onWall = false
    for _, pg in ipairs(shared.base and shared.base.pegs or {}) do if pg.tool == "claw" then onWall = true end end
    print(("TEST confirm: bought %s, claw owned %s, $%.2f left, on the base's wall %s"):format(tostring(ok), tostring(S.tools.claw == true), S.money, tostring(onWall)))
  end
end)
