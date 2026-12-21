-- medal_start.lua (test, G795 KD): no medal and 0% down at the job's start. The meteor's wreck of the house is where
-- the job starts from, so neither the strike nor the settling may give a medal. --frames 1300, the meteor on (as a new
-- game). TEST lines: the meteor down (frame), each house's % down every 2 s, every medal with its frame; at f1000 a
-- blast in the house (as a player's first hits), so its % goes up from 0 after; the verdict at f1290.
-- Shots: f960 (the job's start, no banner), f1060 (after the blast).
local f = 0
local medals, downAt = {}, nil
hook.Add("HouseMedal", "zz_medal_start", function(key, name, gone) medals[#medals + 1] = { f = f, text = ("%s %s %.0f%%"):format(key, name, gone * 100) } end)
hook.Add("MeteorDown", "zz_medal_start", function() downAt = downAt or f; print(("TEST f%d the meteor is down"):format(f)) end)
local function line()
  local out = {}
  for _, h in ipairs(shared.houses and shared.houses.list or {}) do out[#out + 1] = ("%s %.1f%%"):format(h.name, (h.gone or 0) * 100) end
  return table.concat(out, ", ")
end
hook.Add("Think", "zz_medal_start", function()
  f = f + 1
  if f % 120 == 0 then
    local s = shared.job and shared.job.startDown or {}
    print(("TEST f%d down: %s; started at: house %s, shed %s"):format(f, line(),
      s.meteorHouse and ("%.1f%% (%s uprights up)"):format(s.meteorHouse.vol * 100, tostring(s.meteorHouse.up)) or "-",
      s.hut and ("%.1f%%"):format(s.hut.vol * 100) or "-"))
    local u = shared.job and shared.job.uprights
    for _, h in ipairs(shared.houses and shared.houses.list or {}) do
      local x = u and h.id and u[h.id]
      if x and h.key == "meteorHouse" then print(("TEST f%d the house: by volume %.1f%% down (as built), uprights up %d of %d"):format(f, x.byVolume * 100, x.up, x.of)) end
    end
  end
  -- (G795, BUILD dfa439c21: the blast at the house's middle broke 145 bonds, but in the meteor's crater: the standing
  -- volume stayed 40.9% down, so nothing that stood came down and the sign rightly stayed 0%. The player's first hits
  -- now go where the house still stands: a heavy tool's blow (0.6 m) at the foot and the middle of each upright that
  -- stood at the job's start (job.lua startDown), and one 2 m blast at the first of them.)
  -- (G990 r3, LIST 21 Dec on 40992f280: what falls before the player first comes within START_NEAR (15 m) is the meteor's,
  -- so hits from the start spot 22 m away never count. The player walks up first: 10 m from the house at f940.)
  if f == 940 then
    for _, x in ipairs(shared.houses and shared.houses.list or {}) do
      if x.key == "meteorHouse" and x.at and player and player.teleport then
        player.teleport(Vec(x.at.x + 10, x.at.y - 2.5, x.at.z), Vec(-1, 0, 0)) -- (at is the sign, 4 m over the house's foot)
        print(("TEST f%d the player walks up to 10 m from the house"):format(f))
      end
    end
  end
  if f == 1000 then
    local mh = shared.meteorHouse
    local s = shared.job and shared.job.startDown and shared.job.startDown.meteorHouse
    local st = s and s.standing or {}
    if mh and mh.id then
      local left, all = breakable.standing(mh.id)
      print(("TEST f%d standing before the hits: %.2f of %.2f m3; %d uprights stood at the start"):format(f, left or 0, all or 0, #st))
    end
    local n = 0
    for _, u in ipairs(st) do
      for _, at in ipairs({ Vec(u.at.x, u.at.y - u.h * 0.5 + 0.25, u.at.z), u.at }) do
        n = n + breakable.blast(at + Vec(u.half + 0.3, 0, 0), 0.6, 300000, 3)
      end
    end
    if st[1] then n = n + breakable.blast(st[1].at, 2.0, 200000, 3) end
    print(("TEST f%d the player's first hits on the %d uprights still up: %d bonds"):format(f, #st, n))
  end
  if f == 1060 then
    local mh = shared.meteorHouse
    if mh and mh.id then
      local left, all = breakable.standing(mh.id)
      print(("TEST f%d standing after the hits: %.2f of %.2f m3"):format(f, left or 0, all or 0))
    end
  end
  if f == 1290 then
    local early = {}
    for _, m in ipairs(medals) do if m.f < 1000 then early[#early + 1] = ("f%d %s"):format(m.f, m.text) end end
    local h
    for _, x in ipairs(shared.houses and shared.houses.list or {}) do if x.key == "meteorHouse" then h = x end end
    local all = {}
    for _, m in ipairs(medals) do all[#all + 1] = ("f%d %s"):format(m.f, m.text) end
    print(("TEST medals: %s"):format(#all > 0 and table.concat(all, ", ") or "none"))
    -- (coordinator 14 Dec: % down counts from the job's start AND still moves up afterwards)
    local rose = h and (h.gone or 0) > 0.005
    if not rose then print("TEST FAIL medal_start: the house's % down did not rise after the blast") end
    local ok = #early == 0 and downAt ~= nil and rose
    print(("TEST %s medal_start: meteor down %s, medals before the first hit: %s; the house now %.1f%% down"):format(ok and "PASS" or "FAIL",
      downAt and ("at f" .. downAt) or "never (no strike: run with the meteor on)", #early > 0 and table.concat(early, ", ") or "none", h and (h.gone or 0) * 100 or -1))
  end
end)
