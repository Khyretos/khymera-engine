-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- job.lua: "Job done" (docs/SPEC.md M9). A job is two phases (Kees 2026-12-14: "for a job to be done the house needs
-- to be destroyed which is the first requirement and you need to have recycled/processed the debris as well because
-- the idea is destroying and recycling"): 1. DOWN: B.jobDoneAt (90%) of the house no longer standing (breakable.standing,
-- by volume); 2. RECYCLED: B.jobRecycledAt (75%) of it processed, paid out at the skip or the yard's bins, or swept up
-- as dust. Then a summary opens: what the job paid, the XP it gave and the best piece you delivered. The medals
-- (bronze/silver/gold) go with phase 1; "done" waits for both. Close (or E) shuts it.
--
-- How "gone" is measured: by volume, as the engine counts a building (breakable.standing). What is
-- left = the hut's pieces still standing + its loose pieces lying anywhere that would still pay
-- something at the skip (carry.lua's shared.carryWorth). Pieces in the skip are taken out when they
-- pay, so they no longer count. Checked twice a second.
--
-- What you can edit, and where:   B.jobDoneAt in scripts/00_balance.lua (0.9 = 90% gone).
-- Runs hook "JobDone" (summary table) once; shared.job holds the numbers for other scripts and tests.

local B, S = shared.balance, shared.state
local hut = shared.structures and shared.structures.hut
if not hut or not breakable or not breakable.standing or not carry then
  print("job.lua: no hut (or no breakable.standing / carry) in this build: no job done")
  return
end
local doneAt = B.jobDoneAt or 0.9
local recycledAt = B.jobRecycledAt or 0.75 -- phase 2: this share of the house processed (paid out or swept as dust)
local SITE_LO, SITE_HI = Vec(-60, -5, -60), Vec(60, 20, 60) -- the whole site: a piece may be thrown far

local job = shared.job or { pay = 0, xpStart = S.xp or 0, best = nil, done = false, gone = 0, down = 0, recycled = 0 }
shared.job = job

-- Phase 2: what of each house (by its breakable id) has been processed, m3: a piece paid out at the skip or a yard
-- bin (hook Paid), or a bit too small to pay swept away with the pile (hook Swept, skip.lua).
local processed = {}
local function addProcessed(p)
  if p and p.object and (p.volume or 0) > 0 then processed[p.object] = (processed[p.object] or 0) + p.volume end
end
hook.Add("Paid", "job.processed", function(p) addProcessed(p) end)
hook.Add("Swept", "job.processed", function(p) addProcessed(p) end)
-- (G431, BUILD 5d4b9a34d: the shed closed at 91% down with its steel and wood posts still up: by volume the posts
-- are a few percent of a shed. "Down" is also the share of its uprights (posts and studs: parts at least 1.5 m tall
-- and four times taller than wide) no longer standing where they stood, and the lower of the two counts: a shed with
-- a quarter of its posts up is at most 75% down.)
local uprights = {} -- by breakable id: { {part, at (world middle), h, half} ... }
local function uprightsOf(id)
  if uprights[id] then return uprights[id] end
  local list = {}
  for _, st in pairs(shared.structures or {}) do
    if st.id == id and st.parts then
      for i, p in ipairs(st.parts) do
        -- its size in the world's axes: a part's size is along its own right/up (building_shed.lua's posts stand along
        -- their local z: right = X, up = Z)
        local r, u = p.right or Vec(1, 0, 0), p.up or Vec(0, 1, 0)
        local fw = Vec(r.y * u.z - r.z * u.y, r.z * u.x - r.x * u.z, r.x * u.y - r.y * u.x)
        local sz = p.size
        local function ext(axis) return math.abs(r[axis]) * sz.x + math.abs(u[axis]) * sz.y + math.abs(fw[axis]) * sz.z end
        local h, wide = sz and ext("y") or 0, sz and math.max(ext("x"), ext("z")) or 0
        if sz and p.pos and h >= 1.5 and h >= 4 * wide then
          list[#list + 1] = { part = i, at = (st.origin or Vec(0, 0, 0)) + p.pos, h = h, half = wide / 2 }
        end
      end
    end
  end
  uprights[id] = list
  return list
end
-- standing: rays from 0.6 m out, from four sides, at half and 85% of its height, meet that part first (breakable.partOf)
local SIDES = { Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }
local function upStanding(id, u)
  local both = true
  for _, k in ipairs({ 0.0, 0.35 }) do -- the middle, and 85% up
    local c, hit1 = u.at + Vec(0, k * u.h, 0), false
    for _, d in ipairs(SIDES) do
      local from = c + d * (u.half + 0.6)
      local hit = physics.raycast(from, d * -1, 0.65 + u.half)
      -- (G431, BUILD 1b71ea8cb: posts whose bonds were all gone, 0 bonds to break, still read as standing: a loose post
      -- stood on its foot. Standing is held up in the house, as breakable.standing counts it: not a loose piece.)
      -- (G431, BUILD dfa439c21: 4 of 17 still read as up at 93.9% down by volume, though hits broke 65 bonds round
      -- them: carry.piece is nil for a piece too heavy to pick up. breakable.partOf's second value says whether the body
      -- is held up in the structure; engines without it give nil there, and the old check stands.)
      local part, held = nil, nil
      if hit and hit.body then part, held = breakable.partOf(id, hit.body, hit.pos) end
      if part == u.part and held ~= false and not (held == nil and carry.piece and carry.piece(hit.body)) then
        hit1 = true
        break
      end
    end
    both = both and hit1
  end
  return both
end
local function uprightsDown(id)
  local list = uprightsOf(id)
  if #list == 0 or not (physics.raycast and breakable.partOf) then return 1, 0, 0 end
  local up, standing = 0, {}
  for _, u in ipairs(list) do if upStanding(id, u) then up = up + 1; standing[#standing + 1] = u end end
  return 1 - up / #list, up, #list, standing
end
-- Phase 1: the share of a house no longer standing; phase 2: the share of it processed. With `start` ({vol, up}: its
-- share down by volume and its uprights up when the job started, G795) both count from there: 0 at the start, 1 when
-- all that stood then is down. Third: the share down by volume from the house as built.
local function phases(id, start)
  local standing, total = breakable.standing(id)
  if not total or total <= 0 then return 0, 0, 0 end
  local byVolume = math.max(0, math.min(1, 1 - standing / total))
  local s0 = start and start.vol or 0
  local volFrom = s0 >= 0.999 and 1 or math.max(0, math.min(1, (byVolume - s0) / (1 - s0)))
  -- (rays only for a house half down or more: below that the volume is the lower count anyway; town 1's 20 houses with
  -- their studs would be thousands of rays twice a second)
  -- (G795, BUILD 1b71ea8cb: the meteor house stayed at 0% after a blast that broke 145 bonds: its wreck's start was
  -- taken by volume alone, then the uprights' share, counted from the house as built, came in at half down by volume
  -- and stayed under it. Now the uprights count from those that stood at the start too.)
  local byUprights, up, n, standing = 1, 0, 0, {}
  if volFrom >= 0.5 then
    local _
    _, up, n, standing = uprightsDown(id)
    local up0 = start and start.up or n
    byUprights = up0 > 0 and math.max(0, math.min(1, 1 - up / up0)) or 1
  end
  job.uprights = job.uprights or {}
  -- standing: the uprights still up, { part, at (world middle), h, half } each (tests and the HUD can point at them)
  job.uprights[id] = { up = up, of = n, byVolume = byVolume, standing = standing }
  return math.min(volFrom, byUprights), math.max(0, math.min(1, (processed[id] or 0) / total)), byVolume
end
job.phases = phases

hook.Add("Paid", "job.pay", function(p, dollars, mat, mass)
  if job.done then return end
  job.pay = job.pay + dollars
  if not job.best or dollars > job.best.dollars then
    job.best = { dollars = dollars, material = mat, mass = mass }
  end
end)

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  div { display: block; }
  #panel { position: absolute; left: 30%; top: 18%; width: 40%; padding: 16dp 20dp; border-radius: 10dp;
           background-color: #141a26f0; border-width: 2dp; border-color: #ffd84a80; }
  h1 { display: block; font-size: 26dp; font-weight: bold; color: #ffd84a; margin-bottom: 10dp; }
  .line { position: relative; height: 28dp; font-size: 17dp; }
  .line .v { position: absolute; left: 55%; top: 0dp; font-weight: bold; }
  #next { margin-top: 14dp; font-size: 15dp; color: #a8a49c; }
  #close { position: absolute; right: 16dp; top: 16dp; width: 80dp; height: 26dp; line-height: 26dp; text-align: center;
           border-radius: 5dp; background-color: #ffffff22; cursor: pointer; }
  #close:hover { background-color: #ffffff44; }
  #town { margin-top: 12dp; height: 32dp; line-height: 32dp; text-align: center; font-size: 17dp; font-weight: bold;
          border-radius: 6dp; background-color: #3f9b4f; color: #ffffff; cursor: pointer; }
  #town:hover { background-color: #52c266; }
  #medal { position: absolute; left: 35%; top: 9%; width: 30%; padding: 8dp 12dp; border-radius: 8dp; text-align: center;
           background-color: #141a26e0; border-width: 2dp; border-color: #ffd84a; display: none; }
  #medal .m { display: block; font-size: 24dp; font-weight: bold; }
  #medal .d { display: block; font-size: 15dp; color: #d8d4cc; }
</style></head>
<body>
  <div id="medal"></div>
  <div id="panel">
    <h1>Congratulations: job done!</h1>
    <div id="close">Close</div>
    <div id="lines"></div>
    <div id="next">Well done! Next: the town, with huts for quick money and brick houses on steel posts. Your computer and skip come with you.</div>
    <div id="town">Continue to town</div>
  </div>
</body></rml>]])

-- The medal banner on a phone (coordinator 14 Dec, phone 5d4b9a34d: "Bronze medal!" sat partly behind the money card).
-- The money note (hud.lua) is top left, 272 dp wide, lower still under the frame-rate readout; on a phone's screen 35%
-- from the left is inside it. There the banner goes right of the middle, clear of the money note and of the pause
-- button in the top right corner (TouchControls: 6% in, 9% big).
-- (BUILD a06b61f67, MEDALPHONE: at left 48%, 36% wide its right end slid under the work order note: foreman.lua
-- #order_note is top right, 24 dp in, 336 dp wide; hud.lua #money_note is top left, 20 dp in, 272 dp wide. Both are
-- sized in dp, so the banner is too: from 20 dp past the money note to 12 dp short of the work order, that gap wide.)
if ui.profile and ui.profile() == "phone" then
  ui.property(doc, "medal", "left", "312dp")
  ui.property(doc, "medal", "right", "372dp")
  ui.property(doc, "medal", "width", "auto")
  print("job.lua: phone: the medal banner sits between the money note and the work order (left 312dp, right 372dp)")
end

local open = false
local function setOpen(on)
  open = on
  shared.setPanel(on)
  ui.show(doc, true)
  ui.property(doc, "panel", "display", on and "block" or "none")
  if player.captureMouse then player.captureMouse(not on) end
end
ui.onClick(doc, "close", function() setOpen(false) end)
ui.onClick(doc, "town", function()
  setOpen(false)
  hook.Run("TownRequested")
end)
setOpen(false)

local function line(label, value)
  return ('<div class="line">%s<div class="v">%s</div></div>'):format(label, value)
end

local H = B.houses or {}
local MEDALS = H.medals or {}
S.medals = S.medals or {}
local function medalOf(gone)
  local m, n = nil, 0
  for i, md in ipairs(MEDALS) do if gone >= md.at - 1e-4 then m, n = md, i end end
  return m, n
end

-- (G795, 9f0c6592f: the job opened with "Bronze medal! The house is 71% down" before you had done a thing: the meteor's
-- wreck counted.) % down and the medals count from where a house stood when the job started: its share down then is
-- its start (taken once the meteor's wreck has settled, MeteorDown, for the house it strikes; at its first measure for
-- the others), and what is down now counts as the share of what was still up then: 0% at the start, 100% when all of it is down.
local startDown = {} -- by house key (the hut's job: "hut") -> { vol = its share down by volume, up = its uprights up } at the job's start
local struck = false -- the meteor's wreck has settled (or no meteor comes)
hook.Add("MeteorDown", "job.start", function() struck = true end)
-- G990 (Windows 02bad8adb, KHY_OPTION_BAKED=off: the strike ran behind the cover): the shed's start was taken before the
-- strike (log "starts the job 0% down") and its sign read 73% after it; the meteor house's at MeteorDown, while its wreck
-- still settled for about 1000 frames (39% at the start, its sign 49% with nothing done). Every house's start now waits
-- for the meteor and then for its own held volume to stay still START_SETTLE s (KHY_OPTION_START_SETTLE, default 3).
local function meteorComing()
  local mh = shared.meteorHouse
  return mh and not mh.smashed and not struck and khy.option("meteor") ~= "off"
end
local START_SETTLE = tonumber(khy.option("start_settle") or "") or (B.houses and B.houses.startSettle) or 3
local settling = {} -- by house key: { vol = the held share down last time, since = khy.time() it has stayed there }
-- G990 r2 (phone 5acc4d5ed, BAKED=off: the house's sign 0% at f500, 47% from f1000 with nothing done): the strike's wreck
-- is held asleep for its hold, so it reads still and the start was taken, then it woke and its roof came down. Where a
-- meteor came, a house's start now follows its own further fall (the most down it reads) until the player first comes
-- within START_NEAR m of it (KHY_OPTION_START_NEAR, balance houses.startNear, default 15): what falls by itself before
-- anyone is there is the meteor's, not the player's.
local START_NEAR = tonumber(khy.option("start_near") or "") or (B.houses and B.houses.startNear) or 15
local reached = {} -- by house key: the player has been within START_NEAR m
-- phases() of house `id` counted from the job's start (its first measure, or the meteor's settled wreck): down, recycled;
-- nil while the house waits for the meteor (nothing counts before it has fallen)
local function fromStart(key, name, id, at)
  if meteorComing() then return nil end
  local s = startDown[key]
  local follows = s and at and not reached[key] and shared.meteorHouse and khy.option("meteor") ~= "off"
  local alone = false -- G990 r3: nobody has come near yet, so nothing down is the player's
  if follows then
    local me = player and player.position and player.position()
    if me and (Vec(me.x, 0, me.z) - Vec(at.x, 0, at.z)):length() <= START_NEAR then
      reached[key] = true
    else
      alone = true
      -- (G990 r3, phone b6f744455 BAKED=off: the sign read 1% from f1500 with nothing done: a fall under the old 0.005
      -- slack was left out of the start and counted. Every further fall is followed now.)
      local _, _, vol = phases(id)
      if vol > s.vol then
        if vol - s.vol >= 0.05 then
          print(("job.lua: %s fell further by itself before anyone came (%d%% -> %d%% down): the job starts from there (G990)")
            :format(name, math.floor(s.vol * 100 + 0.5), math.floor(vol * 100 + 0.5)))
        end
        s.vol = vol
        if vol > 0.01 then
          local _
          _, s.up, _, s.standing = uprightsDown(id)
        end
      end
    end
  end
  if not s then
    local _, _, vol = phases(id)
    local wait = settling[key]
    local now = khy.time()
    -- (only where a meteor came: without one the first measure is the start, as before, so a test's first blows count)
    local waits = shared.meteorHouse and khy.option("meteor") ~= "off" and START_SETTLE > 0
    if waits and (not wait or math.abs(vol - wait.vol) > 0.005) then
      settling[key] = { vol = vol, since = now }
      return nil
    elseif waits and now - wait.since < START_SETTLE then
      return nil
    end
    local up, standing = nil, nil
    if vol > 0.01 then
      local _
      _, up, _, standing = uprightsDown(id)
    end
    -- standing: the uprights up at the start ({ part, at, h, half } each; tests hit them as a player's first blows)
    s = { vol = vol, up = up, standing = standing, best = 0 }
    startDown[key] = s
    local standingVol, totalVol = breakable.standing(id)
    print(("job.lua: %s starts the job %d%% down already%s%s: %% down and medals count from there (G795; held %.3f of %.3f m3, settled %.1f s)")
      :format(name, math.floor(vol * 100 + 0.5), key == "meteorHouse" and " (the meteor's wreck)" or "",
      up and (", %d uprights still up"):format(up) or "", standingVol or 0, totalVol or 0, START_SETTLE))
  end
  -- (G431, BUILD dfa439c21: the shed's sign went from 35.3% down back to 23.5%: the uprights are seen by rays, and two
  -- posts behind loose planks counted again once the planks were carried off. What is down stays down on the sign and
  -- for the medals: the most it has read.)
  local down, rec = phases(id, s)
  if alone then
    -- (G990 r3: what the sign held from before stays out too; it counts from the first blow after the player came)
    s.best = 0
    return 0, rec
  end
  s.best = math.max(s.best or 0, down)
  return s.best, rec
end
job.startDown = startDown

local function finish()
  job.done = true
  local xp = math.floor((S.xp or 0) - job.xpStart + 0.5)
  local best = job.best and ("%s, %.1f kg ($%.2f)"):format(job.best.material, job.best.mass, job.best.dollars) or "none delivered"
  ui.rml(doc, "lines", table.concat({
    line("The shed is down", ("%d%% down%s"):format(math.floor(job.down * 100 + 0.5),
      medalOf(job.down) and (": " .. medalOf(job.down).name .. " medal") or "")),
    line("Its debris recycled", ("%d%%"):format(math.floor(job.recycled * 100 + 0.5))),
    line("Paid for this job", ("$%.2f"):format(job.pay)),
    line("XP earned", tostring(xp)),
    line("Best piece", best),
  }))
  S.jobsDone = (S.jobsDone or 0) + 1
  setOpen(true)
  print(("job.lua: JOB DONE: %.0f%% of the hut down, %.0f%% recycled, paid $%.2f, %d XP, best piece %s"):format(job.down * 100,
    job.recycled * 100, job.pay, xp, best))
  hook.Run("JobDone", { pay = job.pay, xp = xp, best = job.best, gone = job.gone, down = job.down, recycled = job.recycled })
end

-- How much of a house is gone (0..1); the hut when no id is given.
-- around: the box its loose pieces are looked for in (lo, hi); the site's when not given.
local function measure(id, aroundLo, aroundHi)
  id = id or hut.id -- (read each time: the editor may hand the hut over to a scene copy, G906)
  local standing, total = breakable.standing(id)
  if not total or total <= 0 then return 0 end
  local left = standing
  -- A piece in the skip is delivered (Kees 2026-11-28: the pile waits there for "Pay out", skip.lua).
  local lo, hi
  if shared.economy and shared.economy.bounds then lo, hi = shared.economy.bounds() end
  local function inSkip(p)
    return lo and hi and p.x >= lo.x and p.x <= hi.x and p.y >= lo.y and p.y <= hi.y and p.z >= lo.z and p.z <= hi.z
  end
  for _, pc in ipairs(carry.inside(aroundLo or SITE_LO, aroundHi or SITE_HI)) do
    if pc.object == id and not inSkip(pc.pos) and (not shared.carryWorth or shared.carryWorth(pc)) then left = left + (pc.volume or 0) end
  end
  return math.max(0, math.min(1, 1 - left / total))
end
job.measure = measure

-- G431: every house's % down on a sign over it, and its medal (B.houses: bronze 50%, silver 75%, gold 90% = done),
-- kept per house in S.medals. shared.houses.lines() is the notebook's list (skills.lua).
local houses, seen = {}, {}
local bannerLeft = 0 -- seconds the medal banner stays up
local NO_TUTORIAL_MEDALS = khy.option("tutorial_medals") ~= "1" -- KHY_OPTION_TUTORIAL_MEDALS=1: medals on the tutorial houses (before)
local function findHouses() -- a house's script may load after this one (meteor_house.lua): looked for until found
  for _, h in ipairs(H.list or {}) do
    local st = not seen[h.key] and shared.structures and shared.structures[h.key]
    if st and (st.id or st.sleeping) then
      seen[h.key] = true
      local at = (st.origin or Vec(0, 0, 0)) + Vec(0, h.signUp or 4, 0)
      houses[#houses + 1] = { key = h.key, name = h.name or h.key, id = st.id, gone = 0, at = at, tutorial = h.tutorial and NO_TUTORIAL_MEDALS,
                              sign = sign and sign.add and sign.add { pos = at, title = h.name or h.key, text = "", reach = 30 } }
    end
  end
end
local function houseText(h)
  if h.tutorial then -- the tutorial's houses: no medals, only what is destroyed and thrown away
    return ("%d%% destroyed, %d%% thrown away"):format(math.floor(h.gone * 100 + 0.5), math.floor((h.recycled or 0) * 100 + 0.5))
  end
  local m = medalOf(h.gone)
  local nextM
  for _, md in ipairs(MEDALS) do if h.gone < md.at - 1e-4 then nextM = md; break end end
  local rec = (" %d%% recycled"):format(math.floor((h.recycled or 0) * 100 + 0.5))
  local tail = nextM and (" (%s at %d%%)"):format(nextM.name, math.floor(nextM.at * 100 + 0.5))
    or ((h.recycled or 0) >= recycledAt and ": done" or (": recycle %d%% to finish"):format(math.floor(recycledAt * 100 + 0.5)))
  return ("%d%% down,%s%s%s"):format(math.floor(h.gone * 100 + 0.5), rec, m and (": " .. m.name) or "", tail)
end
local function measureHouses()
  if #houses < #(H.list or {}) then findHouses() end
  for _, h in ipairs(houses) do
    local st = shared.structures and shared.structures[h.key]
    if st and st.id then h.id = st.id end -- a dormant house (town1.lua, G430) is built again under a new id
    -- (G770, BUILD 15ad44dee: Villa 1 went 60% then 75% down while the pickup only drove past on the road: every loose
    -- piece of a town house outside the site's box counted as gone. Now phase 1 counts only what no longer stands and
    -- phase 2 only what was processed: a pane lying where it fell is neither.)
    if st and st.sleeping then h.gone, h.recycled = 0, 0 else -- asleep means untouched (town1.lua: a touched house never sleeps): nothing of it is down
      local gone, rec = fromStart(h.key, h.name, h.id, h.at)
      -- G990: a sign that jumps 10 points or more in one measure says so, with what breakable.standing reads
      if gone and gone - (h.gone or 0) >= 0.1 then
        local st0, tot0 = breakable.standing(h.id)
        print(("job.lua: %s's sign %d%% -> %d%% down in one measure (held %.3f of %.3f m3)"):format(h.name,
          math.floor((h.gone or 0) * 100 + 0.5), math.floor(gone * 100 + 0.5), st0 or 0, tot0 or 0))
      end
      h.gone, h.recycled = gone or 0, rec or 0
    end
    local _, n = medalOf(h.gone)
    local had = S.medals[h.key] or 0
    if h.tutorial then n = had end -- (no medal, no banner)
    if n > had then
      S.medals[h.key] = n
      local md = MEDALS[n]
      print(("job.lua: %s is %d%% down: %s medal"):format(h.name, math.floor(h.gone * 100 + 0.5), md.name))
      -- a banner up top for a few seconds (H.bannerSeconds), in the medal's colour
      ui.rml(doc, "medal", ('<span class="m" style="color: %s;">%s medal!</span><span class="d">%s is %d%% down%s</span>')
        :format(md.color or "#ffd84a", md.name, h.name, math.floor(h.gone * 100 + 0.5),
          n == #MEDALS and ((h.recycled or 0) >= recycledAt and ": done" or ": now recycle its debris") or ""))
      ui.property(doc, "medal", "border-color", md.color or "#ffd84a")
      ui.property(doc, "medal", "display", "block")
      bannerLeft = H.bannerSeconds or 3.5
      hook.Run("HouseMedal", h.key, md.name, h.gone)
    end
    if h.sign then sign.text(h.sign, h.name, houseText(h)) end
  end
end
shared.houses = {
  list = houses,
  medalOf = medalOf,
  lines = function() -- for the notebook: one line per house, its % and medal
    local out = {}
    for _, h in ipairs(houses) do
      local _, best = medalOf(h.gone)
      local md = MEDALS[math.max(best, S.medals[h.key] or 0)]
      out[#out + 1] = { name = h.name, text = houseText(h), color = md and md.color or "#a8a49c" }
    end
    return out
  end,
}

local clock = 0
hook.Add("Think", "job", function(dt)
  if bannerLeft > 0 then
    bannerLeft = bannerLeft - (dt or 0.016)
    -- up while it lasts, but not behind another panel (the notebook: LIST saw it through the Skills panel)
    local covered = shared.panelOpen and not open
    ui.property(doc, "medal", "display", (bannerLeft > 0 and not covered) and "block" or "none")
  end
  if open and input.pressed("interact") then setOpen(false) return end
  clock = clock + (dt or 0.016)
  if clock < 0.5 then return end
  clock = 0
  measureHouses()
  if job.done then return end
  local down, rec = fromStart("hut", "The shed", hut.id, shared.hut and (shared.hut.centre or shared.hut.pos)) -- (G795) from where the shed stood when the job started
  job.down, job.recycled = down or 0, rec or 0
  job.gone = job.down
  if job.down >= doneAt and job.recycled >= recycledAt then finish() end
end)
print(("job.lua: the job is done when %d%% of the hut is down and %d%% of it recycled"):format(math.floor(doneAt * 100 + 0.5),
  math.floor(recycledAt * 100 + 0.5)))
