-- meteor_house.lua (test): the lived-in Synty house a meteorite came down on (scripts/meteor_house.lua; Kees
-- 2026-11-30). Needs POLYGON_Town (not in git). TEST lines: parts and furniture, whole before the ball, how many
-- pieces after the smash, and that it stays still once frozen. The camera: front corner, the far side, inside, front.
local f, whole, frozenAt = 0, nil, nil
local startAt = {} -- furniture body -> where it stood at f2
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
  -- The furniture from where it was put (f2) to t=1.4 (f84), before the meteorite: none may move (BUILD 2026-12-01: a
  -- cabinet bigger than its room was pushed through a wall, 29 piece pairs over 20 mm; rooms.fit since). Prints the worst.
  if (f == 2 or f == 84) and carry and carry.inside then
    local index = {}
    for i, fid in ipairs(h.furniture) do index[fid] = i end
    local worst, moved, n, which = 0, 0, 0, "-"
    for _, q in ipairs(carry.inside(o + Vec(-4.5, -1, -3.5), o + Vec(4.5, 4, 3.5)) or {}) do
      local i = index[q.object]
      if i and f == 2 then startAt[q.body] = q.pos
      elseif i and startAt[q.body] then
        local m = (q.pos - startAt[q.body]):length()
        n = n + 1
        if m > 0.02 then moved = moved + 1 end
        if m > worst then worst, which = m, ("#%d"):format(i) end
      end
    end
    if f == 84 then
      print(("TEST meteor house furniture still by t=1.4: %d bodies, worst move %.3f m (%s), %d moved over 2 cm%s"):format(n, worst, which,
        moved, h.smashed and " (the meteorite came before t=1.4: not a fair measure)" or ""))
    end
  end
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
