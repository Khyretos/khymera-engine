-- town1_deck.lua (test, G678, QW 13 Dec): the plank deck seen "floating in a garden" in the town 1 shots. Goes to town 1
-- (shared.enterTown) and looks at the skip's plank walkway (wheelbarrow.lua buildEndRamp: deck on posts, slope down) from
-- its side and its end, and at the skip. TEST lines: the skip's box, the deck's top and middle, the ground under the
-- deck's middle and under the slope's foot, the deck's gap to the skip's rim. --frames 760; shots f620 side, f700 end.
local f = 0
local R, LO, HI
local function down(p)
  local hit = physics.raycast(Vec(p.x, p.y + 0.5, p.z), Vec(0, -1, 0), 20)
  return hit and hit.pos.y
end
hook.Add("Think", "zz_town1_deck", function()
  f = f + 1
  if f == 500 then
    if not shared.enterTown then print("TEST FAIL town1_deck: no town here") return end
    shared.enterTown()
  elseif f == 560 then
    R = shared.cartRamp and shared.cartRamp()
    if shared.economy and shared.economy.bounds then LO, HI = shared.economy.bounds() end
    if not (R and R.deck and R.foot and LO) then print("TEST FAIL town1_deck: no ramp or skip") return end
    print(("TEST town1_deck skip (%.1f %.1f %.1f)..(%.1f %.1f %.1f)"):format(LO.x, LO.y, LO.z, HI.x, HI.y, HI.z))
    print(("TEST town1_deck deck top %.2f at (%.1f, %.1f), ground under it %s; foot (%.1f, %.1f) ground %s; skip rim %.2f"):format(
      R.deck.y, R.deck.x, R.deck.z, tostring(down(Vec(R.deck.x, -0.4, R.deck.z))), R.foot.x, R.foot.z,
      tostring(down(R.foot)), HI.y))
    local mid = (LO + HI) * 0.5
    print(("TEST town1_deck deck middle %.1f m from the skip's middle"):format((Vec(R.deck.x, 0, R.deck.z) - Vec(mid.x, 0, mid.z)):length()))
    for name, s in pairs(shared.structures or {}) do
      if name:match("^town1_") then
        local d = (Vec(s.origin.x, 0, s.origin.z) - Vec(mid.x, 0, mid.z)):length()
        if d < 25 then print(("TEST town1_deck near %s (%.0f m)"):format(name, d)) end
      end
    end
  end
  if R and R.deck and f == 600 then
    local d, ft = R.deck, R.foot
    local along = Vec(ft.x - d.x, 0, ft.z - d.z)
    local side = Vec(-along.z, 0, along.x)
    if side:length() > 0.01 then side = side * (1 / side:length()) end
    local c = (d + ft) * 0.5
    camera.hold(Vec(c.x, 1.2, c.z) + side * 7, Vec(c.x, 0.6, c.z))
  elseif R and R.deck and f == 680 then
    local mid = (LO + HI) * 0.5
    camera.hold(Vec(mid.x, 6, mid.z) + (Vec(R.deck.x, 0, R.deck.z) - Vec(mid.x, 0, mid.z)) * 3 + Vec(0, 0, 0.01), Vec(mid.x, 0.5, mid.z))
  elseif f == 740 then
    camera.release()
    print("TEST town1_deck done")
  end
end)
