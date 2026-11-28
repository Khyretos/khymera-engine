-- luacheck: read globals carry (the game's own table, src/CarryModule.cpp)
-- job.lua: "Job done" (docs/SPEC.md M9). When 90% of the hut is gone (in the skip, or dust that pays
-- nothing), a summary opens: what the job paid, the XP it gave and the best piece you delivered, then
-- "Next job: coming soon". Close (or E) shuts it and you can keep wrecking what is left.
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
local hutId = hut.id
local doneAt = B.jobDoneAt or 0.9
local SITE_LO, SITE_HI = Vec(-60, -5, -60), Vec(60, 20, 60) -- the whole site: a piece may be thrown far

local job = shared.job or { pay = 0, xpStart = S.xp or 0, best = nil, done = false, gone = 0 }
shared.job = job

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
</style></head>
<body>
  <div id="panel">
    <h1>Congratulations: job done!</h1>
    <div id="close">Close</div>
    <div id="lines"></div>
    <div id="next">Well done! Next: the town, with huts for quick money and brick houses on steel posts. Your computer and skip come with you.</div>
    <div id="town">Continue to town</div>
  </div>
</body></rml>]])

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

local function finish()
  job.done = true
  local xp = math.floor((S.xp or 0) - job.xpStart + 0.5)
  local best = job.best and ("%s, %.1f kg ($%.2f)"):format(job.best.material, job.best.mass, job.best.dollars) or "none delivered"
  ui.rml(doc, "lines", table.concat({
    line("The hut is down", ("%d%% gone"):format(math.floor(job.gone * 100 + 0.5))),
    line("Paid for this job", ("$%.2f"):format(job.pay)),
    line("XP earned", tostring(xp)),
    line("Best piece", best),
  }))
  S.jobsDone = (S.jobsDone or 0) + 1
  setOpen(true)
  print(("job.lua: JOB DONE: %.0f%% of the hut gone, paid $%.2f, %d XP, best piece %s"):format(job.gone * 100, job.pay, xp, best))
  hook.Run("JobDone", { pay = job.pay, xp = xp, best = job.best, gone = job.gone })
end

-- How much of the hut is gone (0..1).
local function measure()
  local standing, total = breakable.standing(hutId)
  if not total or total <= 0 then return 0 end
  local left = standing
  -- A piece in the skip is delivered (Kees 2026-11-28: the pile waits there for "Pay out", skip.lua).
  local lo, hi
  if shared.economy and shared.economy.bounds then lo, hi = shared.economy.bounds() end
  local function inSkip(p)
    return lo and hi and p.x >= lo.x and p.x <= hi.x and p.y >= lo.y and p.y <= hi.y and p.z >= lo.z and p.z <= hi.z
  end
  for _, pc in ipairs(carry.inside(SITE_LO, SITE_HI)) do
    if pc.object == hutId and not inSkip(pc.pos) and (not shared.carryWorth or shared.carryWorth(pc)) then left = left + (pc.volume or 0) end
  end
  return math.max(0, math.min(1, 1 - left / total))
end
job.measure = measure

local clock = 0
hook.Add("Think", "job", function(dt)
  if open and input.pressed("interact") then setOpen(false) return end
  if job.done then return end
  clock = clock + (dt or 0.016)
  if clock < 0.5 then return end
  clock = 0
  job.gone = measure()
  if job.gone >= doneAt then finish() end
end)
print(("job.lua: the job is done when %d%% of the hut is in the skip or dust"):format(math.floor(doneAt * 100 + 0.5)))
