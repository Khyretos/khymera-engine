-- shed_model.lua: the Synty garden shed rebuilt piece by piece (building.lua; Kees 2026-11-29 "rebuild it piece by
-- piece and add the properties of the materials and the nails"). Run with KHY_OPTION_HUT_MODEL=
-- assets/synty/POLYGON_Town/FBX/SM_Bld_GardenShed_01.fbx (the pack's model is not in git). TEST lines: the parts by
-- material, the nails and screws, that it stands whole for a while, and that pulling one board's nails frees just it.
local f, before = 0, nil
hook.Add("Think", "zz_shed", function()
  f = f + 1
  local hut = shared.hut
  if not hut then return end
  if f == 5 then
    local count, kinds = {}, {}
    for _, p in ipairs(shared.structures.hut.parts) do count[p.material] = (count[p.material] or 0) + 1 end
    for _, n in ipairs(hut.nails) do kinds[n.kind] = (kinds[n.kind] or 0) + 1 end
    local a, b = {}, {}
    for k, v in pairs(count) do a[#a + 1] = k .. " " .. v end
    for k, v in pairs(kinds) do b[#b + 1] = k .. " " .. v end
    table.sort(a); table.sort(b)
    print(("TEST parts %d (%s), fastenings %d (%s)"):format(hut.parts, table.concat(a, ", "), #hut.nails, table.concat(b, ", ")))
    before = breakable.pieces(hut.id)
    -- which parts stand alone: square ones touch face to face (within 2 mm), any join counts
    local ps, up = shared.structures.hut.parts, {}
    local function find(i) while up[i] and up[i] ~= i do i = up[i] end return i end
    local function join(a, b) up[find(a)] = find(b) end
    for i = 1, #ps do up[i] = i end
    for i, a in ipairs(ps) do
      for _, j in ipairs(a.joins or {}) do join(i, j) end
      for j = i + 1, #ps do
        local b = ps[j]
        if not a.right and not b.right then
          local gap, over = -1, 0
          for _, k in ipairs({ "x", "y", "z" }) do
            local d = math.abs(a.pos[k] - b.pos[k]) - (a.size[k] + b.size[k]) / 2
            if d > gap then gap = d end
            if d < -0.002 then over = over + 1 end
          end
          if gap <= 0.002 and over == 2 then join(i, j) elseif over == 3 then print(("TEST overlap %d %d"):format(i, j)) end
        end
      end
    end
    local groups = {}
    for i = 1, #ps do local r = find(i); groups[r] = groups[r] or {}; table.insert(groups[r], i) end
    for _, g in pairs(groups) do
      print(("TEST group of %d"):format(#g))
      if #g < 20 then
        local d = {}
        for _, i in ipairs(g) do d[#d + 1] = ("%d %s %s %s"):format(i, ps[i].material, tostring(ps[i].pos), tostring(ps[i].size)) end
        print("TEST apart: " .. table.concat(d, "; "))
      end
    end
  end
  if f == 120 then
    print(("TEST standing after 2 s: %d pieces (was %d)"):format(breakable.pieces(hut.id), before))
    -- one wall board: every nail that holds it out, then it should come off alone
    local board
    for _, n in ipairs(hut.nails) do
      if n.kind == "nail" and n.pos.y > 1.0 and n.pos.y < 1.5 then board = n.plank; break end
    end
    if board then
      local bodies = breakable.release(hut.id, board, Vec(0, 0, 0))
      print(("TEST board %d released: %d bodies"):format(board, bodies and #bodies or 0))
    end
  end
  if f == 300 then
    print(("TEST after the board: %d pieces"):format(breakable.pieces(hut.id)))
  end
end)
