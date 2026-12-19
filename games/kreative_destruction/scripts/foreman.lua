-- foreman.lua: the foreman and the first day's steps (docs/SPEC.md M8, D-07, D-33; Kees 2026-11-29 "Tutorial: first
-- day on the job", the KD plan doc).
--
-- The foreman (SK_Chr_Inspector_Male_01, D-07) stands just inside the gate, idling, turned to the
-- street. His line for the step you are on shows on the work order at the top right, with the steps ticked off:
-- (after the first morning, intro.lua: the contractor, the contract, the foreman's talk; the card waits till then)
--   1  bring a plank to the skip                          next: the skip pays for a wood piece
--   2  buy a claw hammer ($10) on the computer            next: you own the claw (Kees 2026-12-06: the first buy)
--   3  pull a nail, recycle it in the skip                next: the magnet's nails are paid for at the skip (G231)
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
-- the sledgehammer's price in scripts/00_balance.lua (B.tools); where he stands: in the base (FOREMAN.inBase below),
-- else the level's site_spot named "foreman".

local B, S = shared.balance, shared.state
local A = shared.assets

local FOREMAN = {
  -- Kees 2026-12-06 12:57: "inside is a construction worker, with the construction worker outfit ... your boss";
  -- POLYGON_Construction's builder (helmet, work clothes). The suited inspector who stood in the middle is gone.
  model = "SK_Chr_Builder_Male_01",
  -- what he does while you aren't talking to him ("sipping on his coffee, or scrolling through his phone"): the first
  -- of these clips the animation library has (UAL1), else the plain idle
  -- (Kees 13:04: "he will just remain sitting"; UAL1 has Sitting_Idle_Loop and Sitting_Talking_Loop, no phone or cup)
  idleClips = { "Sitting_Idle_Loop", "Idle_Phone_Loop", "Idle_Drink_Loop", "Idle_Loop" },
  talkClips = { "Sitting_Talking_Loop", "Idle_Talking_Loop" },
  -- what he wears (Kees 12:56: "the base guy should have a helmet and grey beard"): POLYGON_Construction attachments,
  -- kept on his head bone each frame (the engine has no bone attach yet: placed by bone position and his yaw)
  wear = { { model = "SM_Chr_Attach_Helmet_01", bone = "head" }, { model = "SM_Chr_Attach_Beard_Grey_01", bone = "head" } },
  -- the chair under him, m behind his feet: the first of these the packs have (G767, be78b53e6: "reads as standing, no
  -- chair": SM_Prop_DiningChair_01 is in no pack this project has (assets/MANIFEST.md), so no chair was ever placed)
  chair = { "SM_Prop_Chair_Folding_01", "SM_Prop_Chair_Metal_01", "SM_Prop_Chair_Plastic_01" }, chairBack = 0.12,
  -- When the tutorial is done (Kees 13:04): he calls you over, says goodbye, walks to his truck and drives off; you never
  -- see him again (S.foremanGone).
  farewell = {
    call = "Hey, come over here, please.",
    bye = "That's it. I've nothing left to show you, nothing left to teach you. You're on your own.",
    last = "And remember, kid, wisdom is not for sale. So you're gonna need to figure things out.",
    walk = 1.4, drive = { accel = 3.0, top = 14, seconds = 9, turn = 2.5 }, -- m/s walking; the truck: m/s2, m/s, s, s turning
    callFrom = 3.2,   -- m: he says goodbye once you are this near
    byeFor = 4.5, standFor = 1.6, lastFor = 3.0, -- s: the goodbye line, getting up, the wisdom line before the engine
    -- his way out, in the base's own space (site_base.lua: the door is in the +x wall at z 0.9..1.84), then the truck's door
    path = { Vec(1.0, 0, 1.37), Vec(2.4, -1, 1.37) }, -- y: 0 = the base's floor, -1 = the ground
    doorSide = Vec(-1.1, 0, 0.4),                       -- m from the truck's middle, in its own space (driver's side)
  },
  reach = 2.6, -- m you stand within to talk to him (E; Kees 2026-12-06 n89: 1.6 was "far too close"; who E goes to
               -- when the computer is in reach too is whichever you look at, 02_interact.lua)
  -- what you can ask him (E by him opens the list; 1-4 or a click picks one)
  questions = {
    { q = "How does the skip work?", a = "Anything you break, carry it to the skip and drop it in, or throw it. It pays by weight and by what it's made of: steel pays best, dust pays nothing. Nails go on your magnet; empty it standing by the skip." },
    { q = "How does the wheelbarrow work?", a = "Put pieces in it, grab the handles and push. Up the ramp to the skip, then hold {fire} to tip it. Easy on the turns or the load falls out." },
    { q = "How does the computer work?", a = "That's the shop. Click a tool to read what it does, Buy, then Confirm. What you buy hangs on the wall here." },
    { q = "What should I do next?", a = nil }, -- (his line for the step you are on)
  },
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
local function clawPrice()
  for _, t in ipairs(B.tools or {}) do
    if t.id == "claw" then return t.price or 0 end
  end
  return 0
end
-- The steps (style A, Kees 2026-11-29: the job as a taped note, ticked off in pencil): the task on the list, what he
-- says, and the flag (did[...]) that ticks it.
FOREMAN.barrowFirst, FOREMAN.barrowFull = 3, 5
FOREMAN.rubble = 3 -- G343: pieces of the wrecked house to the skip before the shed
FOREMAN.steps = {
  -- G231 (Kees 2026-11-30): break a bit of the shed, recycle a nail, check the shop. Kees 2026-12-06 12:20: you start
  -- with a basic hammer that can't pull nails; the claw hammer is the first buy, $10. So: a plank first (the money),
  -- the claw on the computer (the shop), then a nail: the magnet on your belt catches it, the skip pays for it.
  -- G343 (Kees n89 2026-12-06 23:47): the game opens on the wrecked house; the rubble first, then the little shed that
  -- "miraculously survived" with the hammer. FOREMAN.rubble pieces of the house brought to the skip tick it.
  { task = ("Clear the rubble: %d pieces of the house to the skip"):format(FOREMAN.rubble or 3), flag = "rubble",
    line = "Well, a rock fell on it. Our job's the same as always: bring it all to the ground. Start with the rubble, carry it to the skip." },
  { task = "Bring a plank to the skip", flag = "paidWood",
    line = "That little shed next door miraculously survived. Not for long: knock a plank off it with the hammer and bring it to the skip." },
  { task = ("Buy a claw hammer ($%d)"):format(clawPrice()), flag = "claw",
    line = ("See the computer in the base? That's the shop. A claw hammer is $%d: it pulls the nails your hammer can't."):format(clawPrice()) },
  { task = "Pull a nail, recycle it in the skip", flag = "nailPaid",
    line = "Take the claw off the tool wall here ({interact}), then pull a nail with it ({aim} on a nail). The magnet on your belt catches it; empty it at the skip. Scrap metal pays." },
  { task = ("Buy a sledgehammer ($%d)"):format(sledgePrice()), flag = "bought",
    line = ("When you have $%d, buy a sledgehammer on the computer at the base. It hangs on the tool wall: take it, it rides on your back."):format(sledgePrice()) },
  { task = ("Barrow %d pieces into the skip"):format(FOREMAN.barrowFirst), flag = "barrowFirst",
    line = ("Smash something to bits, put %d pieces in the wheelbarrow, push it up the ramp and tip them in (hold {fire}). Easy on the turns.")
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
-- The goodbye's numbers in the editor (00_tuning.lua lists B.foremanBye under Game settings): 00_balance.lua can override.
B.foremanBye = B.foremanBye or FOREMAN.farewell
FOREMAN.farewell = B.foremanBye

-- The foreman himself: the Synty inspector with UAL's idle (CB's rival does the same, rival.lua),
-- turned to the gate; a yellow stand-in post when the pack is not on this machine.
-- Placed at Init: game.lua (which sets shared.site) loads after this script.
local spot = Vec(-2.5, 0, 1.5)
-- Kees 2026-12-06: the foreman waits in the base (the break container, site_base.lua), at FOREMAN.inBase (the office's
-- own space, m: x across, z along; on its floor), turned to its door. Without the base: the level's spot.
FOREMAN.inBase = FOREMAN.inBase or { at = Vec(-0.4, 0, -0.9), lookAt = Vec(1.5, 0, 1.4) }
local man = {} -- { inst, model, clips = {short = full}, body, chair } the foreman as placed
local ute = {}  -- his truck: { inst, lift, front, pos, yaw, box }
local function clipNamed(short) return man.clips and man.clips[short] end
local function playFirst(list, loop)
  for _, want in ipairs(list) do
    local full = clipNamed(want)
    if full and man.inst then
      models.play(man.inst, full, loop ~= false)
      if shared.foreman then shared.foreman.clip = want end -- tests: what he plays (G767: seated or not)
      return want
    end
  end
  if shared.foreman then shared.foreman.clip = "none of " .. table.concat(list, ", ") end
end
local function spawnForeman()
  if S.foremanGone then return end -- (he left after the tutorial: Kees 2026-12-06, "you will never see him again")
  local SITE = shared.site or {}
  spot = SITE.foreman or spot
  local base = shared.base
  local face = (SITE.start or Vec(0, 0, 8)) - spot
  if base and base.toWorld and FOREMAN.inBase then
    local floor = (shared.balance.base and shared.balance.base.floor) or 0
    spot = base.toWorld(Vec(FOREMAN.inBase.at.x, floor, FOREMAN.inBase.at.z))
    face = base.toWorld(Vec(FOREMAN.inBase.lookAt.x, floor, FOREMAN.inBase.lookAt.z)) - spot
  end
  if shared.foreman then
    shared.foreman.spot = spot
    -- where you stand to talk to him: in front of him, the way he looks (tests; G767)
    local fl = Vec(face.x, 0, face.z)
    shared.foreman.front = fl:length() > 0.01 and spot + fl * (1.6 / fl:length()) or spot + Vec(0, 0, 2)
  end
  print(("foreman.lua: the foreman sits at (%.1f, %.1f)"):format(spot.x, spot.z))
  local yaw = math.deg(math.atan(face.x, face.z)) -- 0 = +Z
  man.yaw = yaw
  -- his chair (Kees: "already sitting in the little base ... he will just remain sitting"), static: not for breaking
  local cm, cname
  for _, name in ipairs(type(FOREMAN.chair) == "table" and FOREMAN.chair or { FOREMAN.chair }) do
    local cpath = A and A.path(name)
    cm = cpath and models.load(cpath)
    if cm then cname = name; break end
  end
  print(("foreman.lua: his chair %s"):format(cname or "missing: none of the chairs is in the packs"))
  if cm then
    local clo = models.bounds(cm)
    man.chair = models.spawn(cm, { pos = Vec(spot.x, spot.y - (clo and clo.y or 0), spot.z) - Vec(math.sin(math.rad(yaw)), 0, math.cos(math.rad(yaw))) * FOREMAN.chairBack,
      yaw = yaw + (models.front(cm) or 0), group = "base/foreman" }) -- its back behind him
  end
  local path = A and A.path(FOREMAN.model)
  local model = path and models.load(path)
  if model then
    local lo = models.bounds(model)
    man.lift = -(lo and lo.y or 0)
    man.front = models.front(model) or 0
    man.inst = models.spawn(model, { pos = Vec(spot.x, spot.y + man.lift, spot.z), yaw = yaw + man.front, group = "base/foreman" })
    -- his helmet and beard: where the head bone is in the bind pose (before a clip plays) relative to his feet
    man.wear = {}
    -- Kees 15 Dec ("the beard and hat are not socketed on the head ... the head moves and the beard doesn't"): each is
    -- put in a slot on the head bone (slots.add + slots.attach), so it turns and nods with the head, not only follows
    -- its position. The slot's place and turn in the bone's space come from the bone's frame in the bind pose, measured
    -- with slots.where. KHY_OPTION_FOREMAN_WEAR=old: placed by the head's position each frame (before).
    local function socket(item, bone, origin, itemYaw, key)
      if khy.option("foreman_wear") == "old" or not (slots and slots.add and slots.where and slots.attach) then return false end
      local base = "kd_wear_" .. key
      local probes = { o = Vec(0, 0, 0), x = Vec(1, 0, 0), y = Vec(0, 1, 0), z = Vec(0, 0, 1) }
      local at = {}
      for k, v in pairs(probes) do
        if not slots.add(man.inst, { name = base .. "_" .. k, bone = bone, pos = v }) then return false end
        at[k] = slots.where(man.inst, base .. "_" .. k)
        slots.remove(man.inst, base .. "_" .. k)
        if not at[k] then return false end
      end
      local ax, ay, az = at.x - at.o, at.y - at.o, at.z - at.o -- the bone's axes in the world, with any scale
      local lx, ly, lz = ax:length(), ay:length(), az:length()
      if lx < 1e-6 or ly < 1e-6 or lz < 1e-6 then return false end
      local X, Y, Z = ax * (1 / lx), ay * (1 / ly), az * (1 / lz)
      local d = origin - at.o
      local pos = Vec(d:dot(ax) / (lx * lx), d:dot(ay) / (ly * ly), d:dot(az) / (lz * lz))
      local r = math.rad(itemYaw)
      local ix, iy, iz = Vec(math.cos(r), 0, -math.sin(r)), Vec(0, 1, 0), Vec(math.sin(r), 0, math.cos(r))
      local fx, fy, fz = Vec(X:dot(ix), Y:dot(ix), Z:dot(ix)), Vec(X:dot(iy), Y:dot(iy), Z:dot(iy)), Vec(X:dot(iz), Y:dot(iz), Z:dot(iz))
      -- the turn as Shape::local makes it (yaw, then pitch, then roll; Interactions.cpp turnOfFrame)
      local rot = Vec(math.deg(math.asin(math.max(-1, math.min(1, -fz.y)))), math.deg(math.atan(fz.x, fz.z)), math.deg(math.atan(fx.y, fy.y)))
      if not slots.add(man.inst, { name = base, bone = bone, pos = pos, rot = rot }) then return false end
      local ok, why = slots.attach(man.inst, base, item)
      print(("foreman.lua: %s socketed on the %s bone: %s (bone scale %.3f %.3f %.3f)"):format(key, bone, ok and "yes" or tostring(why), lx, ly, lz))
      return ok
    end
    for _, w in ipairs(FOREMAN.wear or {}) do
      local wp = A and A.path(w.model)
      local wm = wp and models.load(wp)
      local rest = models.bonePosition(man.inst, w.bone)
      if wm and rest then
        local wlo, whi = models.bounds(wm)
        local inChar = ((wlo.y + whi.y) / 2) > 1.0 -- authored where it sits on a standing character (else around the bone)
        man.wear[#man.wear + 1] = { inst = models.spawn(wm, { pos = rest, yaw = yaw + man.front, group = "base/foreman" }), bone = w.bone,
          rest = rest - Vec(spot.x, spot.y, spot.z), yaw0 = yaw, inChar = inChar, front = models.front(wm) or 0 }
        local wr = man.wear[#man.wear]
        wr.socketed = socket(wr.inst, w.bone, inChar and Vec(spot.x, spot.y, spot.z) or rest, yaw + man.front, tostring(#man.wear))
        print(("foreman.lua: he wears %s (%s, bounds y %.2f..%.2f, head bone at %.2f)"):format(w.model, inChar and "on the character" or "round the bone", wlo.y, whi.y, rest.y - spot.y))
      end
    end
    local ual = models.load("assets/animations/UAL1_Standard.fbx")
    if ual and man.inst then
      local first, n = models.retarget(model, ual, { inPlace = true })
      if first and n and n > 0 then
        man.clips = {}
        for _, full in ipairs(models.clips(model)) do man.clips[full:match("[^|]+$")] = full end
        local got = playFirst(FOREMAN.idleClips) or (models.play(man.inst, first, true) and "first clip")
        print(("foreman.lua: the foreman idles with %s"):format(tostring(got)))
      end
    end
    man.body = physics.box { pos = spot + Vec(0, 0.9, 0), size = Vec(0.5, 1.8, 0.5), static = true, visible = false }
  else
    man.body = physics.box { pos = spot + Vec(0, 0.9, 0), size = Vec(0.45, 1.8, 0.45), color = Vec(0.95, 0.75, 0.2), static = true }
    print("foreman.lua: " .. FOREMAN.model .. " is not on this machine: a yellow post stands in")
  end
end

-- The card at the top of the screen.
local doc = ui.open([[
<rml><head><style>
  /* Style A, "site notes" (Kees 2026-11-29): the job is a work order taped up top right, ticked off in pencil. */
  body { width: 100%; height: 100%; font-family: Caveat; color: #3b3a3a; pointer-events: none; }
  div { display: block; }
  #order_note { position: absolute; top: 20dp; right: 24dp; width: 336dp; } /* the box the HUD layout moves (data-hud) */
  /* upright: under the money note (about 190dp tall up top; it hid this note's title: PC n106, 7 Dec) and so also under
     the engine's pause button (top right), whose spot would cover the coffee ring that tucks it away */
  .khy-portrait #order_note { top: 200dp; }
  /* and lower again while the money note sits under the frame-rate readout (hud.lua: about 70dp more on a 720x1600
     phone; n108 cloud shot: the readout pushed the money note over this note's title) */
  .khy-portrait #order_note.underfps { top: 272dp; }
  /* landscape with the touch controls (G395, the Xiaomi: a finger on the note did nothing, a mouse did): up top right
     the engine puts its pause and small buttons (a band about 0.11 of the screen's height) and down the right side
     the action buttons (about 0.17 of the height in from the edge); a touch control under the finger wins over the
     page, and at 2.75 px a dp the note lay under them, its coffee ring right in the band. So it sits clear of both. */
  .khy-landscape.touch #order_note { top: 12vh; right: 18vh; }
  #card { display: none; position: relative; left: 0dp; width: 300dp; padding: 12dp 18dp 14dp 18dp;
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
  /* upright: only the task at hand and how far along, so the note ends above the game's view band (game.json
     hud.portraitView starts at 30%; the whole list reached 45% down: n108 HUD editor shot). Kees 7 Dec 15:49: on a
     phone the HUD keeps to the edges and never covers the view. */
  #count { display: none; position: absolute; right: 84dp; top: 20dp; font-size: 20dp; color: #5a4a30; } /* on the title row */
  .khy-portrait #line { display: none; }
  .khy-portrait .task { display: none; }
  .khy-portrait .task.now { display: block; }
  .khy-portrait #count { display: block; }
  /* the paper's printed coffee ring (82%, 18% of paper_order.png) tucks the note away (02_hud_notes.lua). Sideways the
     note is tall and the paper fills its height: the ring is 18% down. Upright it is short: the paper is pinned by its
     top (cover, top) so the ring stays on the note, 70/512 of its 336dp width down = 46dp. */
  #card_ring { top: 18%; }
  .khy-portrait #card { decorator: image(../ui/paper_order.png cover center top); }
  .khy-portrait #card_ring { top: 46dp; }
</style></head>
<body id="orderbody"><div id="order_note" data-hud="order" data-hud-label="Work order"><div id="card"><div id="card_ring"></div><div class="tape" id="tl"></div><div class="tape" id="tr"></div>
<div id="who"></div><div id="line"></div><div id="count"></div><div id="list"></div><div id="more"></div></div></div></body></rml>]])
ui.show(doc, shared.hudShown()) -- steps aside under a menu or a screen (01_state.lua)
hook.Add("HudShown", "foreman", function(on) ui.show(doc, on) end)
hook.Add("MoneyNoteUnderFps", "foreman", function(under) ui.class(doc, "order_note", "underfps", under) end)
shared.hudNote(doc, "card", "order") -- tap: to the front; its coffee ring: tucked away (02_hud_notes.lua)
ui.text(doc, "who", "Work order #1")

local did = shared.foremanDid or {}
shared.foremanDid = did
-- An older save (the four-step list before 2026-12-01) starts this list again; one that had finished it stays finished.
-- One on the seven-step list (V2, before G231 put the nail and the shop first) keeps its place, two steps on.
-- One on V3 (before the claw became the first buy, 2026-12-06) keeps its place past the first three, else starts again.
if S.tutorialV == 2 then
  local was = S.tutorial or 1
  S.tutorial = was > 7 and LAST + 3 or (was > 1 and was + 2 or 1)
  S.tutorialV = 3
elseif S.tutorialV ~= 3 and S.tutorialV ~= 4 and S.tutorialV ~= 5 then
  if (S.tutorial or 1) > 4 then S.tutorial = LAST + 3 else S.tutorial = 1 end
  S.tutorialV = 3
end
if S.tutorialV == 3 then
  if (S.tutorial or 1) <= 3 then S.tutorial = 1 end
  S.tutorialV = 4
end
if S.tutorialV == 4 then -- V5 (G343): the rubble step came first; a save past the start keeps its place, one on
  if (S.tutorial or 1) > 1 then S.tutorial = S.tutorial + 1 end
  S.tutorialV = 5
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
  -- Kees 16 Dec 00:22 ("K" on a pad): the lines name actions as {action}, drawn as this device's button
  ui.rml(doc, "line", input.promptText(FOREMAN.name .. ': "' .. line .. '"'))
  local rows = {}
  for i, st in ipairs(FOREMAN.steps) do
    local done = i < step
    rows[#rows + 1] = ('<div class="task%s"><span class="box">%s</span>%s</div>')
      :format(done and " done" or (i == step and " now" or ""), done and "x" or "", st.task)
  end
  ui.rml(doc, "list", table.concat(rows))
  ui.text(doc, "count", step <= #FOREMAN.steps and ("%d of %d"):format(step, #FOREMAN.steps) or "All done")
  local more = ""
  local flag = FOREMAN.steps[step] and FOREMAN.steps[step].flag
  if (flag == "bought" and not S.owned.sledge) or (flag == "claw" and not S.owned.claw) then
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
  if S.owned.sledge then did.bought = true end
  if S.owned.claw then did.claw = true end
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
  -- a piece of the wrecked house (the meteor house, meteor_house.lua) counts toward the rubble step (G343)
  local h = shared.meteorHouse
  if p and p.body and h and h.id and breakable.partOf and breakable.partOf(h.id, p.body) then
    did.rubblePaid = (did.rubblePaid or 0) + 1
    if did.rubblePaid >= (FOREMAN.rubble or 3) then did.rubble = true end
  elseif mat == "wood" then did.paidWood = true end
  if p and p.body and load.bodies[p.body] then
    load.bodies[p.body] = nil
    load.paid = load.paid + 1
    did.barrowBest = math.max(did.barrowBest or 0, load.paid)
    if load.paid >= FOREMAN.barrowFirst then did.barrowFirst = true end
    if load.paid >= FOREMAN.barrowFull then did.barrowFull = true end
  end
  advance()
end)
hook.Add("ToolBought", "foreman", function(id)
  if id == "sledge" then did.bought = true end
  if id == "claw" then did.claw = true end
  advance()
end)
hook.Add("ToolHit", "foreman", function(t, hit, broken)
  local house = shared.meteorHouse
  if not (t and t.id == "sledge" and (broken or 0) > 0 and hit and hit.pos and house and house.pos) then return end
  local d = hit.pos - house.pos
  if Vec(d.x, 0, d.z):length() < FOREMAN.houseReach then did.house = true; advance() end
end)
hook.Add("JobDone", "foreman", function() did.done = true; advance() end)
-- The first morning (intro.lua, loaded after this) holds the card back: shown again when it ends.
local introWas
-- (G395) the note clear of the touch controls while the player plays by touch; KHY_OPTION_ORDER_NOTE_TOUCH=old: as before
local function touchClass(style) ui.class(doc, "orderbody", "touch", style == "touch" and khy.option("order_note_touch") ~= "old") end
if input.style then touchClass(input.style()) end
hook.Add("InputStyle", "foreman.card", function(style)
  touchClass(style)
  if cardShown then show() end -- the buttons in his line follow the device
end)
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

-- Talking to him (Kees 2026-12-06: "talking to you, where you can just ask him questions ... how the skip works, how
-- the wheelbarrow works, how the computer works"): E by him opens the questions; 1-4 or a click asks one; his answer
-- shows on the card; E or walking away closes it.
local qDoc = ui.open([[
<rml><head><style>
  /* paper style (Kees 15 Dec 21:44): his talk on a clipboard sheet in pencil, the picked question circled in red */
  body { width: 100%; height: 100%; font-family: Caveat; color: #3b3a3a; }
  #ask { display: none; position: absolute; left: 28%; bottom: 12%; width: 44%; padding: 14dp 20dp 16dp 20dp;
         decorator: image(../ui/paper_order.png cover); transform: rotate(0.8deg); box-shadow: #00000070 3dp 5dp 12dp 0dp; }
  .who { font-size: 32dp; font-weight: bold; border-bottom-width: 2dp; border-color: #3b3a3a; margin-bottom: 4dp; }
  .q { display: block; font-size: 25dp; padding: 1dp 8dp; margin-top: 3dp; border-width: 2dp; border-color: #00000000; cursor: pointer; }
  .q:hover { border-color: #3b3a3a40; }
  .q.on { border-color: #b02a1e; color: #b02a1e; font-weight: bold; }
  .keys { display: block; font-size: 20dp; color: #5a4a30; margin-top: 8dp; }
  .a { font-size: 25dp; color: #5a4a30; margin: 6dp 0; }
  #tipF { position: absolute; font-family: Noto Sans; font-size: 15dp; color: #f4f2ee; padding: 3dp 8dp; border-radius: 4dp; background-color: #14141aaa; display: none; }
</style></head><body><div id="tipF"></div><div id="ask"></div></body></rml>]])
local asking, answer = false, nil
-- Kees 15 Dec ("navigate it with your controller ... up, down ... select with A, B to stop"): a picked row (sel), moved
-- with ui.up / ui.down (D-pad, left stick, arrow keys), asked with ui.accept (A, Enter), the talk ended with ui.back (B, Esc)
-- or the last row "That's all". Mouse clicks and 1-4 still work.
local sel = 1
local function lineNow()
  local st = FOREMAN.steps[S.tutorial]
  return st and st.line or "You know the job. Take the place down, and buy what makes it easier."
end
local pokedAsk = nil -- tests: "open", a question's number, or "close"; the "That's all" row's click: "close"
local function drawAsk()
  local rows = {}
  local n = #FOREMAN.questions
  for i, q in ipairs(FOREMAN.questions) do rows[#rows + 1] = ('<div class="q%s" id="q%d">%s</div>'):format(sel == i and " on" or "", i, q.q) end
  rows[#rows + 1] = ('<div class="q%s" id="q%d">%s</div>'):format(sel == n + 1 and " on" or "", n + 1, FOREMAN.byeLine or "That's all, thanks.")
  local keys = '<div class="keys"><prompt action="ui.up" label=""/><prompt action="ui.down" label="Choose"/> &nbsp; ' ..
    '<prompt action="ui.accept" label="Ask"/> &nbsp; <prompt action="ui.back" label="End the talk"/></div>'
  ui.rml(qDoc, "ask", ('<div class="who">Foreman</div>%s%s%s'):format(answer and ('<div class="a">' .. input.promptText(answer) .. '</div>') or "", table.concat(rows), keys))
  for i in ipairs(FOREMAN.questions) do ui.onClick(qDoc, "q" .. i, function() sel = i; answer = FOREMAN.questions[i].a or lineNow(); drawAsk() end) end
  ui.onClick(qDoc, "q" .. (n + 1), function() pokedAsk = "close" end)
end
local function setAsking(on)
  asking = on
  answer = on and "Need something?" or nil
  sel = 1
  ui.property(qDoc, "ask", "display", on and "block" or "none")
  shared.setPanel(on)
  if player.captureMouse then player.captureMouse(not on) end
  if on then drawAsk(); hook.Run("ForemanAsked") end
end
hook.Add("Think", "foreman.talk", function()
  local p = player.position and player.position()
  if not p then return end
  local near = not man.leaving and not S.foremanGone and Vec(p.x - spot.x, 0, p.z - spot.z):length() <= FOREMAN.reach and math.abs(p.y - spot.y) < 1.2
  local introBusy = shared.intro and shared.intro.running and shared.intro.running()
  -- one E for everything (02_interact.lua): he offers himself while you're near; E talks only when he is the one looked at
  if near and shared.interact then shared.interact.offer("foreman", spot + Vec(0, 1.3, 0), FOREMAN.reach, "Talk to the foreman") end
  local useE = shared.interact and shared.interact.pressed("foreman") or (not shared.interact and input.pressed("interact"))
  local pressed = pokedAsk == "open" or (asking and input.pressed("interact")) or (not asking and useE)
  if asking then
    local pick = type(pokedAsk) == "number" and pokedAsk or nil
    for i = 1, #FOREMAN.questions do if input.pressed("tool." .. i) then pick = i end end
    local n = #FOREMAN.questions
    if input.pressed("ui.up") then sel = (sel - 2) % (n + 1) + 1; drawAsk() end
    if input.pressed("ui.down") then sel = sel % (n + 1) + 1; drawAsk() end
    local close = pokedAsk == "close" or input.pressed("ui.back")
    if input.pressed("ui.accept") then
      if sel <= n then pick = sel else close = true end
    end
    if pick and FOREMAN.questions[pick] then sel = pick; answer = FOREMAN.questions[pick].a or lineNow(); drawAsk() end
    if close or (pressed and pokedAsk ~= "open") or not near then setAsking(false) end
  elseif near and not introBusy and not shared.panelOpen and pressed and not (shared.carrying and shared.carrying()) then
    setAsking(true)
  end
  pokedAsk = nil
  -- the prompt over his head
  local x, y
  if near and not asking and not introBusy and (not shared.interact or shared.interact.mine("foreman")) then x, y = camera.toScreen(spot + Vec(0, 2.0, 0)) end
  if x then
    ui.rml(qDoc, "tipF", '<prompt action="interact" label=""/> Talk to the foreman')
    ui.property(qDoc, "tipF", "left", ("%.1f%%"):format(x * 100 - 8))
    ui.property(qDoc, "tipF", "top", ("%.1f%%"):format(y * 100))
  end
  ui.property(qDoc, "tipF", "display", x and "block" or "none")
end)


-- His truck, parked by the base (the level's prop with "driver": "foreman", game.lua). Static: nothing breaks it.
local function spawnUte()
  local u = shared.uteSpot
  if not u or ute.made then return end
  ute.made = true
  local up = A and A.path(u.model)
  local um = up and models.load(up)
  ute.pos, ute.yaw, ute.front = u.pos, u.yaw or 0, 0
  local mid = Vec(0, 0.9, 0)
  if um then
    local lo, hi = models.bounds(um)
    ute.lift, ute.front, ute.size = -(lo and lo.y or 0), models.front(um) or 0, hi - lo
    mid = (lo + hi) * 0.5 + Vec(0, ute.lift, 0)
    ute.inst = models.spawn(um, { pos = u.pos + Vec(0, ute.lift, 0), yaw = ute.yaw, group = "base/foreman" })
  else
    ute.lift, ute.size = 0, u.stand or Vec(2, 1.8, 5.2)
  end
  local r = math.rad(ute.yaw)
  ute.turn = function(v) return Vec(v.x * math.cos(r) + v.z * math.sin(r), v.y, -v.x * math.sin(r) + v.z * math.cos(r)) end
  ute.box = physics.box { pos = u.pos + ute.turn(Vec(mid.x, 0, mid.z)) + Vec(0, mid.y, 0), size = ute.size, yaw = ute.yaw, static = true,
    color = u.color or Vec(0.8, 0.2, 0.15), visible = um == nil }
  print(("foreman.lua: his truck (%s) is parked at (%.1f, %.1f)"):format(tostring(u.model), u.pos.x, u.pos.z))
end

-- The goodbye (Kees 13:04): "Hey, come over here, please" ... "you're on your own" ... he walks to the truck, gets in,
-- "wisdom is not for sale", and drives off. Saved: S.foremanGone (he, his chair stays, and the truck are not there again).
local bye = { step = nil, t = 0 } -- step: call, bye, stand, walk, last, drive
local byeCloud
local function cloudOver(pos, text)
  if byeCloud then sign.remove(byeCloud); byeCloud = nil end
  if pos and text then byeCloud = sign.add { pos = pos + Vec(0, 2.25, 0), title = text, reach = 40 } end
  if text then print('foreman.lua: the foreman says "' .. text .. '"') end
end
local function byeGo(step) bye.step, bye.t = step, 0; man.leaving = true; hook.Run("ForemanBye", step) end
local function wayPoints()
  local base, F = shared.base, FOREMAN.farewell
  local floor = (shared.balance.base and shared.balance.base.floor) or 0
  local pts = {}
  for _, v in ipairs(F.path) do
    pts[#pts + 1] = base and base.toWorld(Vec(v.x, v.y < 0 and -floor or 0, v.z) + Vec(0, floor, 0)) or nil
  end
  if ute.pos then pts[#pts + 1] = ute.pos + ute.turn(F.doorSide) end
  return pts
end
local function farewell(dt)
  local F = FOREMAN.farewell
  bye.t = bye.t + dt
  local p = player.position()
  if bye.step == nil then
    if S.tutorial < LAST + 3 or S.foremanGone or not man.body then return end
    if shared.intro and shared.intro.running and shared.intro.running() then return end
    cloudOver(spot, F.call); byeGo("call")
  elseif bye.step == "call" then
    if Vec(p.x - spot.x, 0, p.z - spot.z):length() <= F.callFrom then
      cloudOver(spot, F.bye); playFirst(FOREMAN.talkClips); byeGo("bye")
    end
  elseif bye.step == "bye" then
    if bye.t >= F.byeFor then playFirst({ "Sitting_Exit" }, false); byeGo("stand") end
  elseif bye.step == "stand" then
    if bye.t >= F.standFor then
      cloudOver(nil)
      if man.body then physics.remove(man.body); man.body = nil end
      bye.pts, bye.i, bye.pos = wayPoints(), 1, Vec(spot.x, spot.y, spot.z)
      playFirst({ "Walk_Loop", "Walk_Formal_Loop" })
      byeGo("walk")
    end
  elseif bye.step == "walk" then
    local to = bye.pts[bye.i]
    if to then
      local d = to - bye.pos
      local len = d:length()
      local stepLen = F.walk * dt
      if len <= stepLen then bye.pos = to; bye.i = bye.i + 1
      else
        bye.pos = bye.pos + d * (stepLen / len)
        local flat = Vec(d.x, 0, d.z)
        if flat:length() > 1e-3 then man.yaw = math.deg(math.atan(flat.x, flat.z)) end
      end
      if man.inst then models.move(man.inst, bye.pos + Vec(0, man.lift or 0, 0), man.yaw + (man.front or 0)) end
    end
    if not to or bye.t > 25 then
      if man.inst then models.remove(man.inst); man.inst = nil end
      audio.event("impact.metal", { pos = ute.pos or bye.pos, intensity = 0.5 }) -- the door shuts (no car sounds in the library yet)
      cloudOver(ute.pos or bye.pos, F.last)
      byeGo("last")
    end
  elseif bye.step == "last" then
    if bye.t >= F.lastFor then
      cloudOver(nil)
      if ute.box then physics.remove(ute.box); ute.box = nil end
      ute.speed, ute.head = 0, ute.yaw - (ute.front or 0) -- heading: where the truck's nose points
      byeGo("drive")
    end
  elseif bye.step == "drive" then
    -- away from the base along the truck spot's route (the level entity's props "route": points "x y z; x y z", G341
    -- Kees n89: "it can't drive out"): out through the fence's gate, then onto the street (+X, as the contractor's car
    -- goes). Without a route: straight round to +X as before.
    local D = F.drive
    ute.speed = math.min(D.top, ute.speed + D.accel * dt)
    local k = math.min(1, bye.t / D.turn)
    local want = 90
    local route = shared.uteSpot and shared.uteSpot.route
    if route then
      ute.leg = ute.leg or 1
      local to = route[ute.leg]
      while to and Vec(to.x - ute.pos.x, 0, to.z - ute.pos.z):length() < 1.5 do ute.leg = ute.leg + 1; to = route[ute.leg] end
      if to then want = math.deg(math.atan(to.x - ute.pos.x, to.z - ute.pos.z)); k = 1 end
    end
    local diff = ((want - ute.head + 180) % 360) - 180
    ute.head = ute.head + diff * math.min(1, k * dt * 3)
    local r = math.rad(ute.head)
    ute.pos = ute.pos + Vec(math.sin(r), 0, math.cos(r)) * (ute.speed * dt)
    if ute.inst then models.move(ute.inst, ute.pos + Vec(0, ute.lift or 0, 0), ute.head + (ute.front or 0)) end
    if bye.t >= D.seconds then
      if ute.inst then models.remove(ute.inst); ute.inst = nil end
      S.foremanGone = true
      if shared.save and shared.save.now then shared.save.now() end
      print("foreman.lua: the foreman has gone; you are on your own")
      byeGo("gone")
    end
  end
end

local function turnY(v, deg)
  local r = math.rad(deg)
  return Vec(v.x * math.cos(r) + v.z * math.sin(r), v.y, -v.x * math.sin(r) + v.z * math.cos(r))
end
local function keepWear()
  for _, w in ipairs(man.wear or {}) do
    if not man.inst then if w.inst then models.remove(w.inst); w.inst = nil end
    elseif w.inst and not w.socketed then
      local head = models.bonePosition(man.inst, w.bone)
      if head then
        local at = w.inChar and (head - turnY(w.rest, man.yaw - w.yaw0)) or head
        models.move(w.inst, at, man.yaw + man.front)
      end
    end
  end
end

local spawned = false
hook.Add("Think", "foreman.spawn", function(dt)
  -- after every script's Init: site_base.lua's base and game.lua's truck spot are there by now
  if not spawned then spawned = true; spawnForeman() end
  if not S.foremanGone or bye.step then spawnUte() end
  if man.inst or man.body or bye.step then farewell(dt or 0.016) end
  keepWear()
end)
shared.foreman = { steps = FOREMAN.steps, spot = spot, where = function() return spot end, step = function() return S.tutorial end, did = did, show = show, cardShown = function() return cardShown end,
  -- tests: talk to him, ask question i (each done in this script's next Think)
  talk = function() pokedAsk = "open" end, ask = function(i) pokedAsk = i end,
  truck = function() return ute.pos, ute.head, bye.step end, -- tests (truck_out.lua)
  asking = function() return asking, answer end, questions = FOREMAN.questions,
  bye = function() return bye.step, bye.t end, ute = function() return ute.pos, ute.inst ~= nil end,
  man = function() return man.inst ~= nil, man.yaw end, farewell = FOREMAN.farewell }
advance()
print(("foreman.lua: tutorial step %d (he is placed on the first update, in the base)"):format(S.tutorial))
