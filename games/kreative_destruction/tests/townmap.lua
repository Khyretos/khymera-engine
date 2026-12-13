-- G432 (townmap.lua): the town map open over the base site, the shed shown as done (crossed out, DONE) and the house at
-- its real % with what to bring. Prints what the map holds. tests/run.sh townmap 240 (a picture at f200)
local f = 0
hook.Add("Think", "zz_townmap", function()
  f = f + 1
  if f == 120 and shared.townMap then
    shared.townMap.proofGone = { hut = 0.95 }
    shared.townMap.open(true)
  elseif f == 200 then
    local hs = shared.houses and shared.houses.list or {}
    for _, h in ipairs(hs) do print(("TEST map house %s: %d%% (shown %s)"):format(h.name, math.floor((h.gone or 0) * 100 + 0.5),
      h.key == "hut" and "DONE" or "its %")) end
    print(("TEST town map open: %s"):format(tostring(shared.townMap and shared.townMap.isOpen())))
  end
end)
