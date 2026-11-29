-- foreman.lua: the foreman and the first day's steps (docs/SPEC.md M8, D-07, D-33).
--
-- The foreman (SK_Chr_Inspector_Male_01, D-07) stands just inside the gate, idling, turned to the
-- street. His line for the step you are on shows in a card at the top of the screen:
--   1  "First day on the job? Knock a hole in that wall."              next: a hit breaks something off the hut
--   2  "Pick up that plank, bring it to the skip."                     next: the skip pays for a piece
--   3  "When you have $150, buy a sledgehammer on the computer."        next: you own the sledgehammer
--   4  "Now take the whole hut down."                                  next: job done (job.lua)
--   5  "Job done! Here's your pay."                                    shown 8 s, then the card goes
-- A step you did early counts: hit, paid and bought are remembered, so the steps never get stuck.
-- The step is shared.state.tutorial (M10 saves it). Hook "ForemanStep" (step, line) on each new step.
--
-- What you can edit, and where:   the lines and the sledgehammer's price, below (FOREMAN.lines) and
-- scripts/00_balance.lua (B.tools); where he stands: the level's site_spot named "foreman".

local B, S = shared.balance, shared.state
local A = shared.assets

local FOREMAN = {
  model = "SK_Chr_Inspector_Male_01",
  name = "Foreman",
  doneFor = 8, -- seconds "Job done!" stays up
}
local function sledgePrice()
  for _, t in ipairs(B.tools or {}) do
    if t.id == "sledge" then return t.price or 0 end
  end
  return 0
end
-- The work order's list (style A, Kees 2026-11-29: the job as a taped note, ticked off in pencil): one per step.
FOREMAN.tasks = {
  "Knock a hole in the wall",
  "Bring a plank to the skip",
  ("Buy a sledgehammer ($%d)"):format(sledgePrice()),
  "Take the whole hut down",
}
FOREMAN.lines = {
  "First day on the job? Knock a hole in that wall.",
  "Pick up that plank, bring it to the skip.",
  ("When you have $%d, buy a sledgehammer on the computer at the base."):format(sledgePrice()),
  "Now take the whole hut down.",
  "Job done! Here's your pay.",
}

-- The foreman himself: the Synty inspector with UAL's idle (CB's rival does the same, rival.lua),
-- turned to the gate; a yellow stand-in post when the pack is not on this machine.
-- Placed at Init: game.lua (which sets shared.site) loads after this script.
local spot = Vec(-2.5, 0, 1.5)
local function spawnForeman()
  local SITE = shared.site or {}
  spot = SITE.foreman or spot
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

local did = shared.foremanDid or { hit = false, paid = false, bought = false, done = false }
shared.foremanDid = did
S.tutorial = S.tutorial or 1
local doneClock = 0

local function show()
  local step = S.tutorial
  local line = FOREMAN.lines[step]
  ui.property(doc, "card", "display", line and "block" or "none")
  if not line then return end
  ui.text(doc, "line", FOREMAN.name .. ': "' .. line .. '"')
  local rows = {}
  for i, task in ipairs(FOREMAN.tasks) do
    local done = i < step
    rows[#rows + 1] = ('<div class="task%s"><span class="box">%s</span>%s</div>')
      :format(done and " done" or (i == step and " now" or ""), done and "x" or "", task)
  end
  ui.rml(doc, "list", table.concat(rows))
  local more = ""
  if step == 3 and not S.tools.sledge then
    more = ("You have $%.2f."):format(S.money or 0)
  end
  ui.text(doc, "more", more)
  ui.property(doc, "more", "display", more ~= "" and "block" or "none")
end

-- Moves on past every step already done, then shows the line.
local function advance()
  local was = S.tutorial
  local met = { did.hit, did.paid, did.bought or S.tools.sledge, did.done }
  while S.tutorial <= 4 and met[S.tutorial] do S.tutorial = S.tutorial + 1 end
  if S.tutorial ~= was then
    if S.tutorial == 5 then doneClock = 0 end
    print(("foreman.lua: step %d: %s"):format(S.tutorial, FOREMAN.lines[S.tutorial] or "(done)"))
    hook.Run("ForemanStep", S.tutorial, FOREMAN.lines[S.tutorial])
  end
  show()
end

hook.Add("ToolHit", "foreman", function(_, _, broken)
  if (broken or 0) > 0 then did.hit = true; advance() end
end)
hook.Add("HutBroke", "foreman", function() did.hit = true; advance() end)
hook.Add("Paid", "foreman", function() did.paid = true; advance() end)
hook.Add("ToolBought", "foreman", function(id) if id == "sledge" then did.bought = true; advance() end end)
hook.Add("JobDone", "foreman", function() did.done = true; advance() end)
-- In the town the tutorial is over: his lines go (he stays at the yard).
hook.Add("TownEntered", "foreman", function()
  S.tutorial = 6
  show()
end)

local clock = 0
hook.Add("Think", "foreman", function(dt)
  dt = dt or 0.016
  if S.tutorial == 5 then
    doneClock = doneClock + dt
    if doneClock >= FOREMAN.doneFor then
      S.tutorial = 6
      show()
    end
  end
  clock = clock + dt
  if clock >= 0.5 and S.tutorial == 3 then -- the money line counts up
    clock = 0
    show()
  end
end)

hook.Add("Init", "foreman.spawn", spawnForeman)
shared.foreman = { lines = FOREMAN.lines, spot = spot, step = function() return S.tutorial end }
advance()
print(("foreman.lua: the foreman stands at (%.1f, %.1f); step %d"):format(spot.x, spot.z, S.tutorial))
