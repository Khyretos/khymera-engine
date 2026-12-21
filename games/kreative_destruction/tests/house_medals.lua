-- house_medals.lua (test, G431 KD): the shed's % down on its sign, its medals (bronze 50%, silver 75%, gold 90% = done)
-- and the notebook's house line. Blasts break the shed apart, then its loose pieces go into the skip a batch at a time
-- and the skip pays out (a paid piece is gone), until the job is done. The camera watches the shed and its sign.
-- --frames 2420 (the run starts at f520; the readout comes 30 frames after the job is done, at the latest f2400). The notebook is open f990-1030. TEST lines: the % every second, each medal, the job done, the notebook line.
local f, O = 0, 520
-- KHY_OPTION_HOLD_RECYCLE=1 (G431, coordinator 14 Dec: the recycle gate alone): nothing is carried or paid until the
-- blasts have the shed 90% down; then 'TEST recycle gate' says whether the job stayed open with under 75% recycled,
-- and the carrying starts.
local holding = khy.option("hold_recycle") == "1"
local S = shared.state
local hut = shared.structures and shared.structures.hut
local medals, done = {}, nil
hook.Add("HouseMedal", "zz_house_medals", function(key, name, gone) medals[#medals + 1] = ("%s %s %.0f%%"):format(key, name, gone * 100) end)
local told, doneAt
hook.Add("JobDone", "zz_house_medals", function(t) done = t; doneAt = doneAt or f end)
local function loose()
  local out = {}
  local lo, hi = shared.economy.bounds()
  for _, pc in ipairs(carry.inside(Vec(-60, -5, -60), Vec(60, 20, 60)) or {}) do
    local inSkip = pc.pos.x >= lo.x and pc.pos.x <= hi.x and pc.pos.z >= lo.z and pc.pos.z <= hi.z and pc.pos.y <= hi.y
    if pc.object == hut.id and not inSkip and (pc.mass or 0) > 0.05 then out[#out + 1] = pc end
  end
  table.sort(out, function(a, b) return (a.volume or 0) > (b.volume or 0) end)
  return out
end
local function sh() for _, h in ipairs(shared.houses and shared.houses.list or {}) do if h.key == "hut" then return h end end return { gone = shared.job and shared.job.gone or 0 } end
hook.Add("Think", "zz_house_medals", function()
  f = f + 1
  if not hut then if f == 5 then print("TEST no hut") end return end
  local o = hut.origin
  if f >= 30 then
    local at = done and (shared.economy.bounds()) or o
    camera.hold(o + Vec(5.5, 4.5, 7.5), o + Vec(-0.5, 2.6, 0), { blend = 0.05 })
  end
  if f == O then print(("TEST start: %s"):format(sh() and ("%.1f%% down"):format(sh().gone * 100) or "no house entry")) end
  -- three blasts through the shed
  if f == O + 30 or f == O + 60 or f == O + 90 then
    local k = (f - O) / 30
    print(("TEST blast %d: %d bonds"):format(k, breakable.blast(o + Vec(-1.2 + k * 0.8, 1.2, 0), 2.5, 200000, 4)))
  end
  -- (G431, BUILD 1bad4bd02: it stopped at 76%, silver: what still stood was bonded, not loose; three blasts were not
  -- enough for the bigger G635 shed.) Every 4 s from O+400 while the job is open: another blast round the shed, its
  -- walls in turn and the roof, so what stands comes loose for the skip.
  if not done and f >= O + 400 and (f - O - 400) % 240 == 0 then
    local k = (f - O - 400) // 240 -- (G431, 18d740028: the old (f - O) % 240 test fired at O+480, k = 1/3: spots[1.33] nil)
    local spots = { Vec(-1.8, 1.0, 1.2), Vec(1.8, 1.0, 1.2), Vec(-1.8, 1.0, -1.2), Vec(1.8, 1.0, -1.2), Vec(0, 2.3, 0), Vec(0, 0.6, 0) }
    local at = o + spots[(k % #spots) + 1]
    print(("TEST blast %d (more): %d bonds at %s"):format(4 + k, breakable.blast(at, 3.0, 300000, 4), tostring(at)))
  end
  -- (G431, BUILD 9f0c6592f: 6 of the shed's 17 uprights never fell, so the run never got past 64.7% down: the rounds
  -- above aim at the walls' middles and the roof, 3 m wide, and a post standing on its own between them takes too little
  -- of a blast that far off. job.lua's upright check was right: the picture shows those posts up. So, as a player does
  -- with the sledgehammer, every 2 s from O+400 each upright still up gets a hit at its foot and one at its middle: a
  -- blast the size of a heavy tool's (0.6 m), from 0.3 m beside it.)
  if not done and f >= O + 400 and (f - O - 400) % 120 == 60 and shared.job and shared.job.uprights then
    local u = shared.job.uprights[hut.id]
    for _, s in ipairs(u and u.standing or {}) do
      local n = 0
      local foot = Vec(s.at.x, s.at.y - s.h * 0.5 + 0.25, s.at.z)
      for _, at in ipairs({ foot, s.at }) do -- its foot (a quarter of a metre up), its middle
        n = n + breakable.blast(at + Vec(s.half + 0.3, 0, 0), 0.6, 300000, 3)
      end
      -- (G431, BUILD dfa439c21: 4 posts took these hits to the end and still read as up: held up in the shed, or a loose
      -- piece standing? The ray job.lua uses, from +x, with breakable.partOf's held.)
      local hit = physics.raycast(s.at + Vec(s.half + 0.6, 0, 0), Vec(-1, 0, 0), 0.65 + s.half)
      local part, held = nil, nil
      if hit and hit.body then part, held = breakable.partOf(hut.id, hit.body, hit.pos) end
      print(("TEST hit an upright still up (part %d, %.1f m, at %s): %d bonds; the ray meets part %s, held %s"):format(s.part, s.h,
        tostring(s.at), n, tostring(part), tostring(held)))
    end
  end
  -- from O+180: a loose piece picked up and put down over the skip every 4 frames (carry.pickUp / carry.place, as
  -- tests/salvage.lua), the skip paid out every 120 frames (a paid piece is gone)
  if f == O + 170 then
    local lo, hi = shared.economy.bounds()
    player.teleport((lo + hi) * 0.5 + Vec(0, 0, -2.6), Vec(0, 0, 1))
  end
  if holding and f >= O + 180 and f % 30 == 0 and shared.job and shared.job.phases then
    local down, rec = shared.job.phases(hut.id)
    if down >= (shared.balance.jobDoneAt or 0.9) - 1e-3 or f >= O + 1500 then
      local open = not done
      print(("TEST recycle gate: f%d %.1f%% down, %.1f%% recycled, job %s: %s"):format(f, down * 100, rec * 100, open and "open" or "done",
        down < (shared.balance.jobDoneAt or 0.9) - 1e-3 and "FAIL never 90% down by the blasts alone"
          or ((open and rec < (shared.balance.jobRecycledAt or 0.75)) and "PASS down but not recycled keeps it open" or "FAIL")))
      holding = false
    end
  end
  if f >= O + 180 and not done and not holding then
    if (f - O) % 4 == 0 then
      local lo, hi = shared.economy.bounds()
      local mid = (lo + hi) * 0.5
      local list = loose()
      local i = ((f - O) / 4) % 9
      local pc = list[1]
      if pc and carry.pickUp(pc.body) then carry.place(mid + Vec((i % 3 - 1) * 0.5, 0.9, (math.floor(i / 3) - 1) * 1.0)) end
    end
    if (f - O) % 120 == 0 then shared.skipPayOut() end
  end
  if f % 60 == 0 and f >= O then
    local h = sh()
    -- (G431, Kees 14 Dec: a job is two phases, the house down, then its debris recycled)
    local down, rec = 0, 0
    if shared.job and shared.job.phases and hut then down, rec = shared.job.phases(hut.id) else down = h.gone or 0 end
    local u = shared.job and shared.job.uprights and hut and shared.job.uprights[hut.id]
    print(("TEST f%d shed %.1f%% down, %.1f%% recycled, medal %s, job %s; uprights standing %s of %s, by volume %.1f%% down"):format(f, down * 100,
      rec * 100, (S.medals or {}).hut or 0, done and "done" or "open", u and u.up or "-", u and u.of or "-", (u and u.byVolume or down) * 100))
  end
  if f == 990 and shared.skills.open then shared.skills.open(true) end -- the notebook: its house line (silver by then)
  if f == 1030 then shared.skills.open(false) end
  -- the readout once the job is done (gold at 90%), or at f2400 if it never is (BUILD e9955afe5: at f1200 it stood at
  -- 75.9%, silver, the job still open: the batches were not over yet)
  if not told and ((done and f >= O + 200 and f >= (doneAt or f) + 30) or f == 2400) then
    told = true
    print("TEST medals: " .. table.concat(medals, ", "))
    print(("TEST job done: %s"):format(done and ("%.0f%% down, %.0f%% recycled, $%.2f"):format((done.down or done.gone) * 100,
      (done.recycled or 0) * 100, done.pay) or "no"))
    local u = shared.job and shared.job.uprights and shared.job.uprights[hut.id]
    print(("TEST uprights (posts and studs) still standing at the end: %s of %s"):format(u and u.up or "-", u and u.of or "-"))
    for _, l in ipairs(shared.houses and shared.houses.lines() or {}) do print(("TEST notebook: %s: %s"):format(l.name, l.text)) end
    local gold = false
    for _, m in ipairs(medals) do if m:lower():find("gold") then gold = true end end
    local both = done and (done.down or 0) >= (shared.balance.jobDoneAt or 0.9) - 1e-3 and (done.recycled or 0) >= (shared.balance.jobRecycledAt or 0.75) - 1e-3
    -- (G770 r2, BUILD 23ff9c932: "gold false" at 91.9% down, the job done.) Since 15 Dec (Kees's tutorial scoring, job.lua
    -- NO_TUTORIAL_MEDALS) the shed is a tutorial house: no medals, its sign says "% destroyed, % thrown away". So the
    -- medals are asked for only with KHY_OPTION_TUTORIAL_MEDALS=1; otherwise PASS is no medal and the job done.
    local tutorial = false
    for _, h in ipairs(shared.houses and shared.houses.list or {}) do if h.key == "hut" and h.tutorial then tutorial = true end end
    if tutorial then
      print(("TEST %s house_medals: a tutorial house (no medals unless KHY_OPTION_TUTORIAL_MEDALS=1), medals %d, job %s, both phases %s"):format(
        #medals == 0 and done and both and "PASS" or "FAIL", #medals, done and "done" or "open", tostring(both == true)))
    else
      print(("TEST %s house_medals: gold %s, job %s, both phases %s"):format(gold and done and both and "PASS" or "FAIL", tostring(gold),
        done and "done" or "open", tostring(both == true)))
    end
  end
end)
