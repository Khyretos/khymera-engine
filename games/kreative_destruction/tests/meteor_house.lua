-- meteor_house.lua (test): the lived-in Synty house a meteorite came down on (scripts/meteor_house.lua; Kees
-- 2026-11-30). Needs POLYGON_Town (not in git). TEST lines: parts and furniture, whole before the ball, how many
-- pieces after the smash, and that it stays still once frozen. The camera: front corner, the far side, inside, front.
local f, whole, frozenAt = 0, nil, nil
hook.Add("Think", "zz_meteor_house", function()
  f = f + 1
  local h = shared.meteorHouse
  if not h then if f == 5 then print("TEST meteor house: not built") end return end
  local o = h.pos
  if f == 5 then
    print(("TEST meteor house parts %d, furniture %d"):format(h.parts, #h.furniture))
    if player and player.teleport then player.teleport(o + Vec(9, 0, 9), Vec(-1, 0, -1)) end
  end
  if f == 6 or f == 60 then camera.hold(o + Vec(7.5, 5.5, 9.5), o + Vec(0, 1.2, 0), { blend = 0 }) end
  if f == 55 then whole = breakable.pieces(h.id); print(("TEST meteor house whole pieces %d"):format(whole)) end
  if h.smashed and not frozenAt then
    frozenAt = f
    print(("TEST meteor house smashed: pieces %d (was %d)"):format(breakable.pieces(h.id), whole or -1))
  end
  if frozenAt and f == frozenAt + 3 then camera.hold(o + Vec(-6, 4.5, 9.5), o + Vec(0, 1.0, 0), { blend = 0 }) end
  if frozenAt and f == frozenAt + 60 then camera.hold(o + Vec(1.0, 1.7, 2.1), o + Vec(-3.0, 0.8, -1.5), { blend = 0 }) end -- inside
  if frozenAt and f == frozenAt + 110 then camera.hold(o + Vec(7.5, 5.5, 9.5), o + Vec(0, 1.2, 0), { blend = 0 }) end
  if frozenAt and f == frozenAt + 150 then
    print(("TEST meteor house 3 s after freezing: pieces %d"):format(breakable.pieces(h.id)))
  end
end)
