-- foreman.lua: the foreman and the first day's steps (docs/SPEC.md M8, D-07, D-33; Kees 2026-11-29 "Tutorial: first
-- day on the job", the KD plan doc).
--
-- The foreman (SK_Chr_Inspector_Male_01, D-07) stands just inside the gate, idling, turned to the
-- street. His line for the step you are on shows on the work order at the top right, with the steps ticked off:
-- (after the first morning, intro.lua: the contractor, the contract, the foreman's talk; the card waits till then)
--   1  pull a nail, recycle it in the skip                next: the toolbelt's nails are paid for at the skip (G231)
--   2  have a look at the shop                            next: the computer's shop opened
--   3  bring a plank to the skip                          next: the skip pays for a wood piece
--   4  buy a sledgehammer on the computer                 next: you own the sledgehammer
--   5  three pieces into the skip with the wheelbarrow    next: 3 pieces that were in it when tipped are paid for
--   6  five pieces in one load                            next: 5 from one tip
--   7  the house's inside walls, with the sledgehammer    next: a sledge hit breaks something off the house
--   8  take the whole shed down                           next: job done (job.lua)
--   9  "Job done! Here's your pay."                       shown 8 s
--  10  "Now that you have some experience, look at this"  opens the skill tree once, shown 8 s; then the card goes
-- A step you did early counts (each step's flag is remembered), so the steps never get stuck. The ladder, the roof's
-- sheets and the power tools come in when they are made (the plan's steps 2 and 6).
-- The step is shared.state.tutorial (M10 saves it; S.tutorialV marks this list, an older save's step starts again).
-- Hook "ForemanStep" (step, line) on each new step.
--
-- What you can edit, and where:   the steps' lines (FOREMAN.steps), the loads (FOREMAN.barrowFirst, barrowFull) below,
-- the sledgehammer's price in scripts/00_balance.lua (B.tools); where he stands: the level's site_spot named "foreman".

local B, S = shared.balance, shared.state
local A = shared.assets

local FOREMAN = {
  model = "SK_Chr_Inspector_Male_01",
  name = "Foreman",
  doneFor = 8, -- seconds "Job done!" stays up
  houseReach = 9, -- m from the house's middle a sledge hit counts as on the house
}
local function sledgePrice()
  for _, t in ipairs(B.tools or {}) do
    if t.id == "sledge" then return t.price or 0 end
  end
  return 0
end
-- The steps (style A, Kees 2026-11-29: the job as a taped note, ticked off in pencil): the task on the list, what he
-- says, and the flag (did[...]) that ticks it.
FOREMAN.barrowFirst, FOREMAN.barrowFull = 3, 5
FOREMAN.steps = {
  -- G231 (Kees 2026-11-30): break a bit of the shed, take a nail, throw it in the container to recycle it: the first
  -- pay; then "check the shop": you can't afford a tool yet, so earn money; then free play.
  { task = "Pull a nail, recycle it in the skip", flag = "nailPaid",
    line = "Pull a nail out of the shed with the claw (right mouse on a nail), pick it up and walk it to the skip. Scrap metal pays." },
  { task = "Have a look at the shop", flag = "shop",
    line = "See the computer by the base? That's the shop. You can't afford much yet, so keep earning." },
  { task = "Bring a plank to the skip", flag = "paidWood",
    line = "Pick the plank up and bring it to the skip. A whole plank pays well." },
  { task = ("Buy a sledgehammer ($%d)"):format(sledgePrice()), flag = "bought",
    line = ("When you have $%d, buy a sledgehammer on the computer at the base."):format(sledgePrice()) },
  { task = ("Barrow %d pieces into the skip"):format(FOREMAN.barrowFirst), flag = "barrowFirst",
    line = ("Smash something to bits, put %d pieces in the wheelbarrow, push it up the ramp and tip them in (hold left mouse). Easy on the turns.")
      :format(FOREMAN.barrowFirst) },
  { task = ("Barrow %d pieces in one load"):format(FOREMAN.barrowFull), flag = "barrowFull",
    line = ("Good. Now %d in one load."):format(FOREMAN.barrowFull) },
  { task = "Knock the house's inside walls down", flag = "house",
    line = "The house next door: the brick outside is hard going, but the inside walls are plasterboard. The sledgehammer takes them right down." },
  { task = "Take the whole shed down", flag = "done",
    line = "Now take the whole shed down. Some jobs want the hammer, some the sledge, and some need power tools to go fast." },
}
FOREMAN.doneLine = "Job done! Here's your pay."
FOREMAN.lookLine = "Now that you have some experience, look at this."
local LAST = #FOREMAN.steps

-- The foreman himself: the Synty inspector with UAL's idle (CB's rival does the same, rival.lua),
-- turned to the gate; a yellow stand-in post when the pack is not on this machine.
-- Placed at Init: game.lua (which sets shared.site) loads after this script.
local spot = Vec(-2.5, 0, 1.5)
local function spawnForeman()
  local SITE = shared.site or {}
  spot = SITE.foreman or spot
  if shared.foreman then shared.foreman.spot = spot end
  local face = (SITE.start or Vec(0, 0, 8)) - spot
  local yaw = math.deg(math.atan(face.x, face.z)) -- 0 = +Z
  local path = A and A.path(FOREMAN.model)
  local model = path and models.load(path)
  local inst
  if model then
    local lo = models.bounds(model)
    inst = models.spawn(model, { pos = Vec(spot.x, spot.y - (lo and lo.y or 0), spot.z), yaw = yaw + (models.front(model) or 0), group = "site" })
    local ual = models.load("assets/animations/UAL1_Standard.fbx")
    if ual and inst then
      local first, n = models.retarget(model, ual, { inPlace = true })
      if first and n and n > 0 then
        local idle = first
        for _, full in ipairs(models.clips(model)) do
          if full:match("[^|]+$") == "Idle_Loop" then idle = full end
        end
        models.play(inst, idle, true)
      end
    end
    physics.box { pos = spot + Vec(0, 0.9, 0), size = Vec(0.5, 1.8, 0.5), static = true, visible = false }
  else
    physics.box { pos = spot + Vec(0, 0.9, 0), size = Vec(0.45, 1.8, 0.45), color = Vec(0.95, 0.75, 0.2), static = true }
    print("foreman.lua: " .. FOREMAN.model .. " is not on this machine: a yellow post stands in")
  end
end

-- The card at the top of the screen.
local doc = ui.open([[
<rml><head><style>
  /* Style A, "site notes" (Kees 2026-11-29): the job is a work order taped up top right, ticked off in pencil. */
  body { width: 100%; height: 100%; font-family: Caveat; color: #3b3a3a; pointer-events: none; }
  div { display: block; }
  #card { display: none; position: absolute; top: 20dp; right: 24dp; width: 300dp; padding: 12dp 18dp 14dp 18dp;
          decorator: image(../ui/paper_order.png cover); transform: rotate(1.2deg); box-shadow: #00000070 2dp 4dp 10dp 0dp; }
  .tape { position: absolute; top: -10dp; width: 64dp; height: 22dp; decorator: image(../ui/tape.png fill); }
  #tl { left: -14dp; transform: rotate(-30deg); } #tr { right: -14dp; transform: rotate(30deg); }
  #who { font-size: 30dp; font-weight: bold; border-bottom-width: 2dp; border-color: #3b3a3a; }
  #line { font-size: 20dp; color: #5a4a30; margin-top: 3dp; }
  #list { margin-top: 4dp; }
  .task { font-size: 23dp; line-height: 25dp; }
  .box { display: inline-block; width: 14dp; height: 14dp; line-height: 14dp; margin-right: 7dp; border-width: 2dp; border-color: #3b3a3a;
         text-align: center; font-size: 22dp; font-weight: bold; }
  .done { color: #8a8478; }
  .done .box { color: #b02a1e; }
  .now { font-weight: bold; }
  #more { font-size: 20dp; color: #b02a1e; margin-top: 3dp; }
</style></head>
<body><div id="card"><div class="tape" id="tl"></div><div class="tape" id="tr"></div>
<div id="who"></div><div id="line"></div><div id="list"></div><div id="more"></div></div></body></rml>]])
ui.show(doc, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "foreman", function(on) ui.show(doc, on) end)
ui.text(doc, "who", "Work order #1")

local did = shared.foremanDid or {}
shared.foremanDid = did
-- An older save (the four-step list before 2026-12-01) starts this list again; one that had finished it stays finished.
-- One on the seven-step list (V2, before G231 put the nail and the shop first) keeps its place, two steps on.
if S.tutorialV == 2 then
  local was = S.tutorial or 1
  S.tutorial = was > 7 and LAST + 3 or (was > 1 and was + 2 or 1)
  S.tutorialV = 3
elseif S.tutorialV ~= 3 then
  if (S.tutorial or 1) > 4 then S.tutorial = LAST + 3 else S.tutorial = 1 end
  S.tutorialV = 3
end
S.tutorial = S.tutorial or 1
local doneClock = 0

local function lineFor(step)
  if FOREMAN.steps[step] then return FOREMAN.steps[step].line end
  if step == LAST + 1 then return FOREMAN.doneLine end
  if step == LAST + 2 then return FOREMAN.lookLine end
end

local cardShown = false
local function show()
  local step = S.tutorial
  local line = lineFor(step)
  if shared.intro and shared.intro.running() then line = nil end -- the first morning (intro.lua) comes first
  cardShown = line ~= nil
  ui.property(doc, "card", "display", line and "block" or "none")
  if not line then return end
  ui.text(doc, "line", FOREMAN.name .. ': "' .. line .. '"')
  local rows = {}
  for i, st in ipairs(FOREMAN.steps) do
    local done = i < step
    rows[#rows + 1] = ('<div class="task%s"><span class="box">%s</span>%s</div>')
      :format(done and " done" or (i == step and " now" or ""), done and "x" or "", st.task)
  end
  ui.rml(doc, "list", table.concat(rows))
  local more = ""
  local flag = FOREMAN.steps[step] and FOREMAN.steps[step].flag
  if flag == "bought" and not S.tools.sledge then
    more = ("You have $%.2f."):format(S.money or 0)
  elseif (flag == "barrowFirst" or flag == "barrowFull") and did.barrowBest then
    more = ("Best load so far: %d."):format(did.barrowBest)
  end
  ui.text(doc, "more", more)
  ui.property(doc, "more", "display", more ~= "" and "block" or "none")
end

-- Moves on past every step already done, then shows the line.
local function advance()
  local was = S.tutorial
  if S.tools.sledge then did.bought = true end
  while S.tutorial <= LAST and did[FOREMAN.steps[S.tutorial].flag] do S.tutorial = S.tutorial + 1 end
  if S.tutorial ~= was then
    if S.tutorial == LAST + 1 then doneClock = 0 end
    print(("foreman.lua: step %d: %s"):format(S.tutorial, lineFor(S.tutorial) or "(done)"))
    hook.Run("ForemanStep", S.tutorial, lineFor(S.tutorial))
  end
  show()
end

-- A load tipped from the wheelbarrow: the pieces that were in it, counted as the skip pays for them.
local load = { bodies = {}, paid = 0 }
hook.Add("CartTipped", "foreman", function(bodies)
  load = { bodies = bodies or {}, paid = 0 }
end)

hook.Add("NailsRecycled", "foreman", function() did.nailPaid = true; advance() end)
hook.Add("ShopOpened", "foreman", function() did.shop = true; advance() end)
hook.Add("Paid", "foreman", function(p, _, mat)
  if shared.materialFamily and shared.materialFamily[mat] then mat = shared.materialFamily[mat] end
  if mat == "wood" then did.paidWood = true end
  if p and p.body and load.bodies[p.body] then
    load.bodies[p.body] = nil
    load.paid = load.paid + 1
    did.barrowBest = math.max(did.barrowBest or 0, load.paid)
    if load.paid >= FOREMAN.barrowFirst then did.barrowFirst = true end
    if load.paid >= FOREMAN.barrowFull then did.barrowFull = true end
  end
  advance()
end)
hook.Add("ToolBought", "foreman", function(id) if id == "sledge" then did.bought = true; advance() end end)
hook.Add("ToolHit", "foreman", function(t, hit, broken)
  local house = shared.meteorHouse
  if not (t and t.id == "sledge" and (broken or 0) > 0 and hit and hit.pos and house and house.pos) then return end
  local d = hit.pos - house.pos
  if Vec(d.x, 0, d.z):length() < FOREMAN.houseReach then did.house = true; advance() end
end)
hook.Add("JobDone", "foreman", function() did.done = true; advance() end)
-- The first morning (intro.lua, loaded after this) holds the card back: shown again when it ends.
local introWas
hook.Add("Think", "foreman.intro", function()
  local on = shared.intro and shared.intro.running() or false
  if on ~= introWas then introWas = on; show() end
end)
-- In the town the tutorial is over: his lines go (he stays at the yard).
hook.Add("TownEntered", "foreman", function()
  S.tutorial = LAST + 3
  show()
end)

local clock = 0
hook.Add("Think", "foreman", function(dt)
  dt = dt or 0.016
  if S.tutorial == LAST + 1 then
    doneClock = doneClock + dt
    if doneClock >= FOREMAN.doneFor then
      -- "Now that you have some experience, look at this": the skill tree opens, once; the line stays doneFor s.
      S.tutorial = LAST + 2
      doneClock = 0
      if shared.skills and shared.skills.open then shared.skills.open(true) end
      hook.Run("ForemanStep", S.tutorial, FOREMAN.lookLine)
      show()
    end
  elseif S.tutorial == LAST + 2 then
    doneClock = doneClock + dt
    if doneClock >= FOREMAN.doneFor then
      S.tutorial = LAST + 3
      show()
    end
  end
  clock = clock + dt
  if clock >= 0.5 and FOREMAN.steps[S.tutorial] and FOREMAN.steps[S.tutorial].flag == "bought" then -- the money line counts up
    clock = 0
    show()
  end
end)

hook.Add("Init", "foreman.spawn", spawnForeman)
shared.foreman = { steps = FOREMAN.steps, spot = spot, step = function() return S.tutorial end, did = did, show = show, cardShown = function() return cardShown end }
advance()
print(("foreman.lua: the foreman stands at (%.1f, %.1f); step %d"):format(spot.x, spot.z, S.tutorial))
