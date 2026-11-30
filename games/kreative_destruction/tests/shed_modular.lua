-- shed_modular.lua: the garden shed built from separate Synty pieces (building_shed.lua; Kees 2026-11-30). Needs the
-- POLYGON_Construction, POLYGON_BattleRoyale and POLYGON_Town packs (not in git). TEST lines: parts by material and how
-- many wear a model, the fastenings, that it stands whole for 3 s, and how many pieces a hit at the door's corner makes.
-- Shots (KHY_SHOTS): 70 front, 130 side, 300 after the hit. KHY_OPTION_SIDECAM=1 is not needed: the test holds the camera.
local f, before = 0, nil
hook.Add("Think", "zz_shed_modular", function()
  f = f + 1
  local hut, st = shared.hut, shared.structures and shared.structures.hut
  if not hut or not st then return end
  local o = hut.pos
  if f == 5 then
    local count, modelled, kinds = {}, 0, {}
    for _, p in ipairs(st.parts) do
      count[p.material] = (count[p.material] or 0) + 1
      if p.model then modelled = modelled + 1 end
    end
    for _, n in ipairs(hut.nails) do kinds[n.kind] = (kinds[n.kind] or 0) + 1 end
    local a, b = {}, {}
    for k, v in pairs(count) do a[#a + 1] = k .. " " .. v end
    for k, v in pairs(kinds) do b[#b + 1] = k .. " " .. v end
    table.sort(a); table.sort(b)
    print(("TEST shed parts %d (%s), with a model %d, fastenings %d (%s)"):format(#st.parts, table.concat(a, ", "), modelled, #hut.nails, table.concat(b, ", ")))
    before = breakable.pieces(hut.id)
    if player and player.teleport then player.teleport(o + Vec(3.5, 0, 4.5), Vec(-1, 0, -1)) end
  end
  if f == 10 or f == 60 then camera.hold(o + Vec(2.2, 1.7, 4.2), o + Vec(0, 1.2, 0), { blend = 0 }) end
  if f == 100 then camera.hold(o + Vec(-4.3, 2.6, -1.0), o + Vec(0, 1.2, 0), { blend = 0 }) end -- (the +x side is in the meteorite house)
  if f == 140 then
    print(("TEST shed whole after 3 s: pieces %d (was %d)"):format(breakable.pieces(hut.id), before or -1))
    camera.hold(o + Vec(2.2, 1.7, 4.2), o + Vec(0, 1.2, 0), { blend = 0 })
  end
  if f == 160 then
    local broke = breakable.blast(o + Vec(-0.9, 1.0, 1.6), 0.9, 40000, 2)
    print(("TEST shed hit at the door's corner broke %d bonds"):format(broke))
  end
  if f == 298 then print(("TEST shed pieces after the hit %d"):format(breakable.pieces(hut.id))) end
end)
