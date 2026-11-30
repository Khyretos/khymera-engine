-- wreck_house.lua: the tutorial's meteorite house (wreck.lua; Kees 2026-11-29). TEST lines: it is built, the meteorite
-- broke its corner, and the shed next to it still stands whole ("the shed that survived miraculously").
local f, before = 0, nil
hook.Add("Think", "zz_wreck", function()
  f = f + 1
  local w, hut = shared.wreck, shared.hut
  if not w or not hut then return end
  if f == 2 then before = breakable.pieces(hut.id) end
  if f == 200 then
    print(("TEST wreck parts %d, pieces now %d"):format(w.parts, breakable.pieces(w.id)))
    print(("TEST meteorite down %s"):format(tostring(shared.meteorite ~= nil and #shared.meteorite > 0)))
    print(("TEST shed pieces %d (was %d)"):format(breakable.pieces(hut.id), before or -1))
  end
end)
