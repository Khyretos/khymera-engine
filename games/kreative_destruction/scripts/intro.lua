-- intro.lua: the first morning on the job (G231, Kees 2026-11-30 02:08 NL: "first day at work: the contractor greets
-- the new guy, you sign (type your name), he stamps it, hands you a hammer and a magnet, says good luck and drives off in his
-- shiny expensive car; a speech cloud 'Hey, new guy, come over here', ... the foreman asks what the contractor said
-- ('he didn't say anything'), then explains: the house was hit by a meteorite (nobody hurt), only the shed survived").
--
-- A new game only (no money yet, the foreman's list not started). The steps (S.intro):
--   greet     the contractor waits on the pavement by his car, a speech cloud over him; walk up and press E
--   contract  the contract: type your name (a pad types on the on-screen keyboard; left empty it is "New guy"),
--             Sign; the HIRED stamp lands on it
--   handover  "I have a welcome gift for you": the box on the ground beside him (there since he greeted you) can
--             be opened now: E opens its flaps, E takes the hammer and the magnet (welcome_box.lua)
--   leave     he walks to his car, gets in, and it drives off down the street
--   call      the foreman: "Hey, new guy! Come over here!" until you are by him
--   talk      what the contractor said, the meteorite, the shed: E (or 4.5 s) moves each line on
--   done      the foreman's work order (foreman.lua) takes over
-- A swing that breaks something before you sign skips it all (you know the job). KHY_OPTION_INTRO=off skips it too.
-- Saved: S.introDone, S.playerName (B.save.keys). Hook "IntroStep" (step) on each step; "IntroDone" at the end.
--
-- What you can edit, and where: everything is B.intro below (00_balance.lua can override any of it): the models,
-- where the car and the contractor stand (from the player start), the lines, how fast the car goes.

local B, S, A = shared.balance, shared.state, shared.assets
local SITE = shared.site or {}

B.intro = B.intro or {
  contractor = "SK_Chr_Boss_Male_01",   -- POLYGON_Office (a yellow-orange post stands in without it)
  car = "SM_Veh_Convertable_01",        -- POLYGON_Town: the shiny expensive car (a box stands in without it)
  contractorFromStart = Vec(1.8, 0, 1.4), -- from the player start (the street is behind it, +Z)
  carFromStart = Vec(5.0, 0, 3.9),      -- on the near lane, nose along +X
  reach = 2.4,                          -- metres you stand within to talk (E)
  foremanReach = 3.2,
  lineSeconds = 4.5,                    -- a foreman line moves on by itself after this
  -- G767 (BUILD 322e12fe7/15ad44dee: during the talk the camera faced a dark wall, the foreman half hidden behind you):
  -- while he talks the camera is held on him: `from` m from his head toward you (at most `share` of the way, so it
  -- stays in front of you), `up` m over his head's height, `side` m to the side, looking at his head (`headY` m over
  -- his feet, seated); `blend` s in and out
  talkCamera = { headY = 1.15, from = 1.4, share = 0.6, up = 0.12, side = 0.3, blend = 0.6 },
  -- Kees 15 Dec 20:43: "you will be able to look around and see the foreman speech bubble": the camera stays yours
  -- while he talks, his line in a speech cloud over him (true: the held camera above, as G767)
  holdCamera = false,
  -- Kees 15 Dec: "when the guy goes into his sports car, he should actually be mounted on the sports car ... and have the
  -- car actually driving": he sits in the driver's seat and rides off in it. The seat in the car's own axes (m): `side`
  -- to its right (driver on the left: negative), `up` from the ground to where his feet go, `back` from the car's middle
  -- toward its tail. His clip: the first of `sitClips` the animation library has. ESTIMATES: tune from the side film.
  seat = { side = -0.38, up = 0.05, back = 0.25 }, sitClips = { "Sitting_Idle_Loop", "Idle_Loop" },
  -- the sounds (the sound library's events; the first one it has plays): signing, the stamp, the car
  sounds = { sign = { "paper.write", "cloth.rustle" }, stamp = { "paper.stamp", "impact.wood" }, stampAfter = 0.7,
             carStart = { "cb.vehicle.start" }, carGo = { "cb.vehicle.rev" } },
  walkSpeed = 1.5, drive = { accel = 3.5, top = 15, seconds = 6.5 },
  defaultName = "New guy",
  lines = {
    greet = "You the new guy? Come here, sign this.",
    contract = "Sign at the bottom. Your name, nice and clear.",
    handover = "Welcome aboard, %s. I have a welcome gift for you: that box. A hammer, and a magnet for the nails. Good luck!",
    -- Kees 15 Dec: "your first mission is to open the box and get the items, and then the foreman will talk to you"
    box = "Open the welcome box and take the hammer and the magnet.",
    boxWho = "Job",
    -- Kees 16 Dec 00:22: the box's label read "JOB"; it says what to do, and the mission is on a card top right
    boxLabel = "Open the welcome box",
    missionBox = "Open the welcome box and take the hammer and the magnet.",
    missionTalk = "Talk to the foreman.",
    call = "Hey, new guy! Come over here!",
    callTag = "Foreman", -- (KHY_OPTION_FOREMAN_CALL=old) over him while the card says the call: where he is, the line only once
    talk = { -- Kees 2026-12-06: the foreman in the base shows the menus, gives you the notebook, sends you to the shed
      { who = "Foreman", line = "So what did the contractor tell you?" },
      { who = "you", line = "He didn't say anything." },
      { who = "Foreman", line = "Course he didn't. Some meteorite hit that house last night. Not our job to ask. Nobody got hurt, but it's a wreck. Only the shed made it." },
      { who = "Foreman", line = "You signed the waiver too? Then the yard is yours: bins, garages, the lot. Any job, any risk." },
      { who = "Foreman", line = "This is the base. That computer is the shop, and what you buy hangs on that wall." },
      { who = "Foreman", line = "And here, your notebook: your skills and what you've learned. Open it with {skills.open}." },
      { who = "Foreman", line = "We're taking the lot down. Start on the shed: knock a plank off with the hammer and bring it to the skip." },
      -- Kees 15 Dec: "the foreman should tell you: start with picking apart the shed, and if you want quick work, pick up the debris"
      { who = "Foreman", line = "Want quick money? Pick up the debris lying round the house and bring it to the skip. Ten dollars buys you a claw hammer for the nails." },
    },
  },
}
local I = B.intro
-- the first of these sound events the library has (audio.event is false for one it has not)
local function sfx(names, opts)
  for _, n in ipairs(names or {}) do
    if audio.event(n, opts or {}) then return n end
  end
  return nil
end

local function introOff()
  if khy and khy.option and khy.option("intro") == "off" then return true end
  -- G654: never in a test, scenario or proof run (khy.proofRun); KHY_OPTION_INTRO=on keeps it for the intro's own tests
  if khy and khy.proofRun and khy.proofRun() and not (khy.option and khy.option("intro") == "on") then return true end
  return S.introDone or (S.money or 0) > 0 or (S.tutorial or 1) > 1
end

local step = introOff() and "done" or "greet"
S.intro = step
if step == "done" then S.introDone = true; if S.yardAccess == nil then S.yardAccess = true end end -- skipped: signed already
shared.intro = { step = function() return step end, running = function() return step ~= "done" end }

-- The speech card at the bottom (who and what they say), and the contract.
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Caveat; color: #3b3a3a; }
  div, h1, p { display: block; }
  #say { display: none; position: absolute; bottom: 120dp; left: 50%; width: 640dp; margin-left: -320dp; padding: 10dp 18dp;
         decorator: image(../ui/paper_note.png cover); box-shadow: #00000070 2dp 4dp 10dp 0dp; pointer-events: none; }
  #who { font-size: 24dp; font-weight: bold; color: #b02a1e; }
  #line { font-size: 26dp; }
  #next { font-size: 18dp; color: #8a8478; text-align: right; }
  #paper { display: none; position: absolute; top: 50%; left: 50%; width: 520dp; height: 560dp; margin-left: -260dp; margin-top: -280dp;
           padding: 26dp 34dp; decorator: image(../ui/paper_card.png cover); box-shadow: #000000a0 3dp 6dp 18dp 0dp; transform: rotate(-1deg); }
  /* the on-screen keyboard is open (a pad player types): the contract moves up and shrinks so its name line and
     Sign button stay above the keyboard (40% of the screen); the speech card hides (BUILD n80: it covered them) */
  #paper.raised { top: 1%; margin-top: -70dp; transform: rotate(-1deg) scale(0.75); }
  #say.raised { visibility: hidden; }
  #paper h1 { font-size: 40dp; font-weight: bold; text-align: center; border-bottom-width: 2dp; border-color: #3b3a3a; }
  #paper p { font-size: 22dp; margin: 8dp 0; }
  #namerow { font-size: 26dp; margin-top: 26dp; }
  input.text { width: 300dp; font-size: 30dp; font-family: Caveat; color: #1d3f8a; border-bottom-width: 2dp; border-color: #3b3a3a;
               padding: 2dp 6dp; }
  #sign { display: block; width: 160dp; margin: 26dp auto 0 auto; padding: 8dp 0; text-align: center; font-size: 30dp; font-weight: bold;
          color: #f4f2ee; background-color: #b5651d; border-radius: 6dp; }
  #sign:hover { background-color: #d07a2a; }
  #hint { font-size: 18dp; color: #8a8478; text-align: center; margin-top: 8dp; }
  /* the mission on a sticky note top right (Kees 16 Dec 00:22), where the foreman's work order goes after the morning */
  /* G395: a HUD note like the work order (02_hud_notes.lua: tap to the front, its ring tucks it away), upright under the
     money note (lower while that sits under the frame-rate readout), sideways by touch clear of the pause band and the
     action buttons (foreman.lua); KHY_OPTION_MISSION_NOTE=old: not tappable, as before */
  #mission_box { position: absolute; top: 20dp; right: 24dp; width: 336dp; }
  .khy-portrait #mission_box { top: 200dp; }
  .khy-portrait #mission_box.underfps { top: 272dp; }
  .khy-landscape.touch #mission_box.note { top: 12vh; right: 18vh; }
  body.oldnote #mission_box { width: 352dp; }
  #mission { display: none; position: relative; left: 0dp; width: 100%; box-sizing: border-box; padding: 12dp 16dp 14dp 16dp; font-size: 26dp;
             decorator: image(../ui/sticky_yellow.png fill); transform: rotate(1.5deg); box-shadow: #00000060 2dp 4dp 8dp 0dp; pointer-events: none; }
  #mission_ring { border-width: 4dp; border-color: #8a5a2a50; }
  body.oldnote #mission_ring { display: none; }
  #mission .tag { display: block; font-size: 20dp; color: #b02a1e; font-weight: bold; }
  /* phone, portrait: the speech card is a flat note centred a little below the middle (Kees 7 Dec 18:49:
     "not in the center ... a little bit down at the center"), just under the player's feet so it never covers him
     (LIST n107: at 34% it hid his legs; on a 720x1600 phone the feet end near 67% down). The tap hint sits on the
     name row, so the note is two lines high; above the skill nudge, the stick and the buttons. 24.5%, not 28.5%: the card
     sits just under the game's view band (game.json hud.portraitView 0.3-0.7), not across its bottom edge (G397, phone
     n117 HUD editor: the band's edge ran through the card). */
  @media (orientation: portrait) {
    body.touch #say { bottom: 24.5%; width: 64%; left: 18%; margin-left: 0; box-sizing: border-box; padding: 6dp 14dp; }
    body.touch #next { position: absolute; right: 14dp; top: 6dp; }
    body.touch #who { font-size: 20dp; }
    body.touch #line { font-size: 22dp; }
    body.touch #next { font-size: 16dp; }
    /* the contract fits the width and sits high, above the touch buttons (phone n109: it ran off the right edge with
       its HIRED stamp, and the Aim button lay on it); with the keyboard open it goes to the top */
    body.touch #paper { top: 9%; left: 4%; width: 92%; height: auto; margin-left: 0; margin-top: 0; box-sizing: border-box;
                        padding: 18dp 22dp 20dp 22dp; }
    body.touch #paper.raised { top: 1%; transform: rotate(-1deg); }
    body.touch #paper h1 { font-size: 32dp; }
    body.touch #paper p { font-size: 19dp; margin: 6dp 0; }
    body.touch #namerow { margin-top: 14dp; }
    body.touch #stamp { right: 16dp; bottom: 40dp; font-size: 44dp; }
  }
  #stamp { display: none; position: absolute; right: 40dp; bottom: 70dp; padding: 6dp 18dp; font-size: 54dp; font-weight: bold;
           color: #b02a1e; border-width: 5dp; border-color: #b02a1e; border-radius: 8dp; transform: rotate(-14deg); opacity: 0; }
</style></head>
<body id="body">
  <div id="say"><div id="who"></div><div id="line"></div><div id="next"></div></div>
  <div id="mission_box" data-hud="mission_yard" data-hud-label="Mission"><div id="mission"><div id="mission_ring"></div><div id="mission_text"></div></div></div>
  <div id="paper">
    <h1>Demolition Crew</h1>
    <p>Employment contract. The undersigned starts today as a labourer on the job at the end of this street, takes
       down what the foreman says, and is paid for what goes in the skip.</p>
    <p>Tools: one hammer and one magnet, supplied. Safety boots: your own.</p>
    <p>Waiver: the undersigned takes any job at any risk, and in return has free run of the recycling yard: its bins,
       garages, computers and tool shed.</p>
    <div id="namerow">Name: <input type="text" id="name" class="text" maxlength="20" value="" data-submit="sign"/></div>
    <div id="sign">Sign</div>
    <div id="hint"></div>
    <div id="stamp">HIRED</div>
  </div>
</body></rml>]])

-- On a phone (input.style() "touch") the body gets the class "touch": the portrait rules above step out of the stick
-- and the buttons (engine TouchControls, the bottom third of a portrait screen; Kees 2026-12-07 phone).
local function touchLayout(style) ui.class(doc, "body", "touch", style == "touch") end
-- G395: the mission sticky is a HUD note (tap: to the front; its ring: tucked away); KHY_OPTION_MISSION_NOTE=old: as before
if khy.option("mission_note") == "old" then
  ui.class(doc, "body", "oldnote", true)
else
  shared.hudNote(doc, "mission", "mission_yard")
  ui.class(doc, "mission_box", "note", true)
  hook.Add("MoneyNoteUnderFps", "intro", function(under) ui.class(doc, "mission_box", "underfps", under) end)
end
hook.Add("InputStyle", "intro.touch", touchLayout)
if input.style then touchLayout(input.style()) end
ui.show(doc, shared.hudShown())
hook.Add("HudShown", "intro", function(on) ui.show(doc, on or (step == "contract")) end)

-- Kees 16 Dec 00:22: the box mission and the foreman's call as a mission card top right, the box labelled by what to do,
-- the foreman calling only over his head and talking only on the card once you are by him (KHY_OPTION_FOREMAN_CALL=old:
-- before: "JOB" over the box, the call on the speech card, his talk lines in a cloud over him too)
local function newCall() return not (khy and khy.option and khy.option("foreman_call") == "old") end
local function mission(text)
  ui.property(doc, "mission", "display", text and "block" or "none")
  if text then ui.rml(doc, "mission_text", ('<span class="tag">MISSION</span>%s'):format(text)) end
end

local function say(who, line, next)
  ui.property(doc, "say", "display", line and "block" or "none")
  if not line then return end
  ui.text(doc, "who", who or "")
  -- (Kees 16 Dec 00:22: "K" on a pad: {action} in a line is drawn as this device's button)
  ui.rml(doc, "line", input.promptText(line))
  ui.rml(doc, "next", next or "")
end

-- The two people and the car. Placed at Init (game.lua's level is read by then; models load once).
local contractor, car, carModel = {}, {}, nil
local function spawnPerson(name, at, faceTo, color)
  local path = A and A.path(name)
  local model = path and models.load(path)
  local yaw = math.deg(math.atan(faceTo.x - at.x, faceTo.z - at.z))
  local p = { pos = at, yaw = yaw }
  if model then
    local lo = models.bounds(model)
    p.lift, p.front, p.model = -(lo and lo.y or 0), models.front(model) or 0, model
    p.inst = models.spawn(model, { pos = at + Vec(0, p.lift, 0), yaw = yaw + p.front, group = "intro" })
    local ual = models.load("assets/animations/UAL1_Standard.fbx")
    if ual and p.inst then
      local first, n = models.retarget(model, ual, { inPlace = true })
      if first and n and n > 0 then
        for _, full in ipairs(models.clips(model)) do
          local short = full:match("[^|]+$")
          if short == "Idle_Loop" then p.idle = full elseif short == "Walk_Loop" then p.walk = full end
          p.clips = p.clips or {}
          p.clips[short] = full
        end
        if p.idle then models.play(p.inst, p.idle, true) end
      end
    end
  else
    p.box = physics.box { pos = at + Vec(0, 0.9, 0), size = Vec(0.45, 1.8, 0.45), color = color, static = true }
    print("intro.lua: " .. name .. " is not on this machine: a post stands in")
  end
  return p
end
local function place(p, at, yaw)
  p.pos, p.yaw = at, yaw or p.yaw
  if p.inst then models.move(p.inst, at + Vec(0, p.lift or 0, 0), p.yaw + (p.front or 0)) end
end
local function gone(p)
  if p.inst then models.remove(p.inst); p.inst = nil end
  if p.box then physics.remove(p.box); p.box = nil end
end

local speech -- the speech cloud: a sign over whoever talks
local function cloud(over, text, lift)
  if speech then sign.remove(speech); speech = nil end
  if over and text then speech = sign.add { pos = over + Vec(0, lift or 2.25, 0), title = text, reach = 30 } end
end
-- G395 phone10 (e948589f5, landscape: the untucked mission note covered "Open the welcome box"): the box's label sits
-- I.boxLabelLift m over the box (2.25 m is a person's speech, over his head), low on the screen, under the notes.
-- KHY_OPTION_BOX_LABEL=old: 2.25 m (before).
local BOX_LIFT = khy.option("box_label") == "old" and 2.25 or (I.boxLabelLift or 1.0)

local start = SITE.start or Vec(0, 0, 11)
local function spawnAll()
  if step == "done" then return end
  local at = start + I.contractorFromStart
  contractor = spawnPerson(I.contractor, at, start, Vec(0.9, 0.45, 0.15))
  local path = A and A.path(I.car)
  carModel = path and models.load(path)
  car = { pos = start + I.carFromStart, speed = 0, t = 0 }
  if carModel then
    local lo = models.bounds(carModel)
    car.lift, car.front = -(lo and lo.y or 0), models.front(carModel) or 0
    car.inst = models.spawn(carModel, { pos = car.pos + Vec(0, car.lift, 0), yaw = 90 + car.front, group = "intro" })
  else
    car.box = physics.box { pos = car.pos + Vec(0, 0.7, 0), size = Vec(4.2, 1.4, 1.9), color = Vec(0.75, 0.05, 0.08), static = true }
    print("intro.lua: " .. I.car .. " is not on this machine: a red box stands in")
  end
  cloud(contractor.pos, I.lines.greet)
  if player.stow then player.stow(true) end -- hands free to take the hammer
  -- the welcome gift stands on the ground beside him (welcome_box.lua), shut until he hands it over
  hook.Run("IntroGiftReady", at, start)
  print("intro.lua: the contractor waits by his car at the street")
end

local poked = false -- a test's press of E (shared.intro.press)
local function interact()
  if poked then poked = false; return true end
  return input.pressed("interact")
end
local clock, talkAt = 0, 1
local held = false -- the talk's camera is on the foreman (G767)
local STILL_TALK = khy.option("talk_still") ~= "0"
local TALK_FIRST = khy.option("talk_view") ~= "third"
local talkView = nil -- the view you had before the talk (back after it)
local bodyHid = false -- your body hidden for the talk
local restoreAfter = false -- the talk is over: the view and your body come back RESTORE_M from the foreman
local RESTORE_M = 3.5
hook.Add("Think", "intro.talkRestore", function()
  if not restoreAfter then return end
  local f = shared.foreman and shared.foreman.spot
  local me = player.position and player.position()
  if f and me and (Vec(me.x - f.x, 0, me.z - f.z)):length() < RESTORE_M then return end
  restoreAfter = false
  if talkView and player.view then player.view(talkView); talkView = nil end
  if bodyHid and player.setBodyVisible then pcall(player.setBodyVisible, true); bodyHid = false end
end)
local function talkCamera(on)
  local C = I.talkCamera
  if not (C and camera and camera.hold) then return end
  if not on then
    if held and camera.release then camera.release(C.blend or 0.6) end
    if held and STILL_TALK and player.still then player.still(false) end
    held = false
    return
  end
  local f = shared.foreman and shared.foreman.spot
  if not f then return end
  local head = f + Vec(0, C.headY or 1.15, 0)
  local me = player.position()
  local d = Vec(me.x - f.x, 0, me.z - f.z)
  local len = d:length()
  if len < 0.05 then d, len = Vec(0, 0, 1), 1 end
  local dir = d * (1 / len)
  local side = Vec(dir.z, 0, -dir.x)
  local eye = head + dir * math.min(C.from or 1.4, (C.share or 0.6) * len) + side * (C.side or 0) + Vec(0, C.up or 0, 0)
  -- kept out of the base's walls (his own box is a body too: start the ray 0.4 m out of his head)
  local away = eye - head
  local dist = away:length()
  if dist > 0.5 and physics and physics.raycast then
    local n = away * (1 / dist)
    local hit = physics.raycast(head + n * 0.4, n, dist - 0.4)
    if hit then eye = head + n * math.max(0.6, 0.4 + hit.distance - 0.15) end
  end
  camera.hold(eye, head, { blend = C.blend or 0.6 })
  -- you stand still for the talk: walking on, you came past the camera, between him and you, and your body filled half
  -- the picture (BUILD r2 16 Dec, f1100-1700). KHY_OPTION_TALK_STILL=0: you may walk during the talk (before).
  if STILL_TALK and player.still then player.still(true) end
  held = true
  print(("intro.lua: the camera is on the foreman for the talk (from %s at his head %s)"):format(tostring(eye), tostring(head)))
end
local function go(to)
  step, clock = to, 0
  S.intro = to
  print("intro.lua: " .. to)
  hook.Run("IntroStep", to)
end

local function finish(skipped)
  talkCamera(false)
  -- (the view and your body come back once you are out of the office, not here: back in the third person in the
  -- office the camera sat up against you again, BUILD r4 f1700; hook below)
  if talkView or bodyHid then restoreAfter = true end
  cloud(nil)
  say(nil)
  mission(nil)
  ui.property(doc, "paper", "display", "none")
  if step == "contract" then shared.setPanel(false); if player.captureMouse then player.captureMouse(true) end end
  if skipped then gone(contractor); if car.inst then models.remove(car.inst) end; if car.box then physics.remove(car.box) end end
  S.introDone = true
  go("done")
  hook.Run("IntroDone", skipped and true or false)
end

local function openContract()
  go("contract")
  cloud(nil)
  say("Contractor", I.lines.contract)
  ui.value(doc, "name", S.playerName or "")
  ui.property(doc, "paper", "display", "block")
  ui.property(doc, "stamp", "display", "none")
  -- Enter (a pad: Start on the on-screen keyboard) signs straight from the name field (UiModule: data-submit="sign");
  -- with the keyboard closed, Interact (E / Y) signs
  ui.rml(doc, "hint", input.promptText("Type your name, then Enter to sign (or {interact})"))
  shared.setPanel(true)
  ui.show(doc, true)
  if player.captureMouse then player.captureMouse(false) end
  -- The name field takes the keys at once: the keyboard types into it, and a pad gets the engine's on-screen keyboard
  -- (VirtualInputModule: A types, B deletes, Back closes it; then E / the pad's pick-up button signs).
  if ui.focus then ui.focus(doc, "name") end
end

local stampAt
local function signIt()
  if step ~= "contract" or stampAt then return end
  local name = (ui.value(doc, "name") or ""):gsub("^%s+", ""):gsub("%s+$", "")
  if name == "" then name = I.defaultName; ui.value(doc, "name", name) end
  S.playerName = name
  -- G315 (Kees 2026-12-06 15:43): the waiver in the contract gives you free run of the yard (the yard's gates, bins,
  -- garages and computers check S.yardAccess)
  S.yardAccess = true
  hook.Run("WaiverSigned", name)
  -- Kees 15 Dec: "a sign sound, that you're signing, and a stamp sound of the stamp, not a thump": the pen first, then
  -- (stampAfter s later) the HIRED stamp comes down with its own sound
  local wrote = sfx((I.sounds or {}).sign, { intensity = 0.7 })
  stampAt = -((I.sounds or {}).stampAfter or 0.7)
  print(("intro.lua: signed by %s (sound %s)"):format(name, tostring(wrote)))
end
local function stampIt()
  ui.property(doc, "stamp", "display", "block")
  ui.property(doc, "stamp", "transform", "rotate(-14deg) scale(2.4)")
  ui.animate(doc, "stamp", "opacity", "1", 0.12, "cubic-out")
  ui.animate(doc, "stamp", "transform", "rotate(-14deg) scale(1)", 0.16, "cubic-in")
  print(("intro.lua: stamped (sound %s)"):format(tostring(sfx((I.sounds or {}).stamp, { intensity = 0.6 }))))
end
ui.onClick(doc, "sign", signIt)

hook.Add("ToolHit", "intro.skip", function(_, _, broken)
  if (step == "greet" or step == "contract") and (broken or 0) > 0 then
    print("intro.lua: something broke before the contract was signed: the intro is skipped")
    finish(true)
  end
end)

local function near(p, r)
  if not (p and p.pos) then return false end
  local me = player.position()
  local d = Vec(me.x - p.pos.x, 0, me.z - p.pos.z)
  return d:length() < r
end

-- The contractor walks to the car's driver door, then the car drives off along the street.
local function walkTo(p, to, dt)
  local d = Vec(to.x - p.pos.x, 0, to.z - p.pos.z)
  local len = d:length()
  if len < 0.1 then return true end
  local stepLen = math.min(len, I.walkSpeed * dt)
  place(p, p.pos + d * (stepLen / len), math.deg(math.atan(d.x, d.z)))
  return false
end

local raised = false -- the contract moved up over the on-screen keyboard
local boxShown = false -- the box mission is on the card
local shownLine = nil -- the talk's line now in the cloud over the foreman
hook.Add("Think", "intro", function(dt)
  if step == "done" then return end
  dt = dt or 0.016
  clock = clock + dt
  if step == "greet" then
    if near(contractor, I.reach) and not (shared.carrying and shared.carrying()) then
      -- the card says his line, so the cloud over his head goes (LIST n107: the line showed twice)
      if speech then cloud(nil) end
      say("Contractor", I.lines.greet, input.promptText("{interact} talk"))
      if interact() then openContract() end
    else
      if not speech then cloud(contractor.pos, I.lines.greet) end
      say(nil)
    end
  elseif step == "contract" then
    local kb = vkeyboard and vkeyboard.shown and vkeyboard.shown() or false
    if kb ~= raised then
      raised = kb
      ui.class(doc, "paper", "raised", kb)
      ui.class(doc, "say", "raised", kb)
    end
    if not stampAt and interact() then signIt() end
    if stampAt then
      local was = stampAt
      stampAt = stampAt + dt
      if was < 0 and stampAt >= 0 then stampIt() end
      if stampAt > 1.4 then
        stampAt = nil
        ui.property(doc, "paper", "display", "none")
        shared.setPanel(false)
        if player.captureMouse then player.captureMouse(true) end
        go("handover")
        local line = I.lines.handover:format(((S.playerName or I.defaultName):gsub("{", "{{")))
        say("Contractor", line)
        cloud(contractor.pos, "Good luck!")
        -- the welcome box goes down in front of you, the hammer and the magnet in it (welcome_box.lua, on IntroStep)
        if not shared.welcomeBox and shared.tools and shared.tools.equip then shared.tools.equip("hammer") end
        audio.event("ui.toggle_on", {})
      end
    end
  elseif step == "handover" then
    if clock > 3.5 then
      say(nil); cloud(nil)
      if contractor.walk and contractor.inst then models.play(contractor.inst, contractor.walk, true) end
      go("leave")
    end
  elseif step == "leave" then
    local door = car.pos + Vec(0.6, 0, -1.3)
    if not car.seated and (contractor.inst or contractor.box) then
      if walkTo(contractor, door, dt) or clock > 6 then
        audio.event("impact.metal", { pos = car.pos, intensity = 0.5 }) -- the car door shuts
        car.t = 0
        car.seated = true
        if contractor.inst and car.inst then
          -- in the driver's seat, facing along the car (+X), sitting; he rides with it from here (models.setParent)
          local St = I.seat or {}
          -- (Kees 15 Dec 23:16: "he starts sitting in the right seat instead of the left": the side went in with its sign
          -- flipped, +0.38 m, the passenger's side; the door he walks to is at -z, the driver's. KHY_OPTION_SEAT_SIDE=old: before.)
          local sideZ = khy.option("seat_side") == "old" and -(St.side or -0.38) or (St.side or -0.38)
          local seat = car.pos + Vec(-(St.back or 0.25), St.up or 0.05, sideZ)
          place(contractor, seat, 90)
          local sit
          for _, c in ipairs(I.sitClips or {}) do
            sit = contractor.clips and contractor.clips[c]
            if sit then break end
          end
          if sit then models.play(contractor.inst, sit, true) end
          local ok = models.setParent and models.setParent(contractor.inst, car.inst)
          print(("intro.lua: the contractor sits in the car at (%.2f, %.2f, %.2f), clip %s, riding with it %s"):format(seat.x, seat.y, seat.z,
            tostring(sit), tostring(ok)))
        else
          gone(contractor) -- a post or a box car: he can't sit in it
        end
        sfx((I.sounds or {}).carStart, { pos = car.pos })
      end
    else
      car.t = car.t + dt
      if car.t > 0.8 then -- engine on, then away along +X
        if car.speed == 0 then sfx((I.sounds or {}).carGo, { pos = car.pos }) end
        car.speed = math.min(I.drive.top, car.speed + I.drive.accel * dt)
        car.pos = car.pos + Vec(car.speed * dt, 0, 0)
        if car.inst then models.move(car.inst, car.pos + Vec(0, car.lift or 0, 0), 90 + (car.front or 0)) end
        if car.box then physics.remove(car.box); car.box = physics.box { pos = car.pos + Vec(0, 0.7, 0), size = Vec(4.2, 1.4, 1.9), color = Vec(0.75, 0.05, 0.08), static = true } end
      end
      if car.t > I.drive.seconds then
        gone(contractor) -- he rode off in it
        if car.inst then models.remove(car.inst); car.inst = nil end
        if car.box then physics.remove(car.box); car.box = nil end
        go("box")
      end
    end
  elseif step == "box" then
    -- Kees 15 Dec: the first mission is the box: open it and take what is in it; only then does the foreman call you
    local W = shared.welcomeBox and shared.welcomeBox.state and shared.welcomeBox.state()
    if W and (not W.open or (W.items or 0) > 0) then
      if not boxShown then
        boxShown = true
        if newCall() then
          mission(I.lines.missionBox or I.lines.box)
          cloud(W.pos, I.lines.boxLabel or "Open the welcome box", BOX_LIFT)
        else
          say(I.lines.boxWho or "Job", I.lines.box, input.promptText("{interact} at the box"))
          cloud(W.pos, I.lines.boxWho or "Job")
        end
      end
    else
      boxShown = false
      local f = shared.foreman and shared.foreman.spot
      -- the card says his line; over him only his name marks where he is (phone n108: the line showed twice)
      if newCall() then
        say(nil)
        cloud(f, I.lines.call)
        mission(I.lines.missionTalk or "Talk to the foreman.")
      else
        cloud(f, I.lines.callTag)
        say("Foreman", I.lines.call)
      end
      go("call")
    end
  elseif step == "call" then
    local f = shared.foreman and shared.foreman.spot
    if not f or near({ pos = f }, I.foremanReach) then
      talkAt = 1
      go("talk")
      cloud(nil)
      mission(nil)
      if I.holdCamera then talkCamera(true)
      elseif TALK_FIRST and player.view then
        -- the camera stays yours (Kees 15 Dec 20:43) but in first person for the talk: in the base's office the third
        -- person camera was pushed up against you and your body filled half the picture (BUILD 16 Dec f1100/f1700).
        -- KHY_OPTION_TALK_VIEW=third: as before.
        talkView = player.view()
        player.view("first")
        -- and your own body out of the picture while he talks (BUILD r3: in first person your shoulders still filled the
        -- bottom left looking down at him in his chair); player.setBodyVisible is BUILD's personal-1215 call
        if player.setBodyVisible then bodyHid = pcall(player.setBodyVisible, false) end
      end
    end
  elseif step == "talk" then
    local t = I.lines.talk[talkAt]
    if not t then finish(false) return end
    local who = t.who == "you" and (S.playerName or I.defaultName) or t.who
    say(who, t.line, input.promptText("{interact} next"))
    -- his line in a cloud over him too, while you look round (Kees 15 Dec); yours: none
    if shownLine ~= talkAt and not newCall() then
      shownLine = talkAt
      cloud(t.who ~= "you" and shared.foreman and shared.foreman.spot or nil, t.who ~= "you" and t.line or nil)
    end
    if interact() or clock > I.lineSeconds then
      talkAt = talkAt + 1
      clock = 0
    end
  end
end)

shared.intro.car = function() return car.pos end -- tests
shared.intro.press = function() poked = true end -- tests: E, once
shared.intro.cameraHeld = function() return held end -- tests (G767): the talk's camera is on the foreman
shared.intro.contractorSeated = function() return car.seated == true end -- tests (15 Dec): he sits in the car
hook.Add("Init", "intro.spawn", spawnAll)
hook.Add("TutorialSkipped", "intro", function() if step ~= "done" then finish(true) end end) -- G322 (save.lua)
hook.Add("NewGame", "intro", function()
  if khy and khy.option and khy.option("intro") == "off" then return end
  S.introDone = nil
  if step == "done" then go("greet"); spawnAll() end
end)
print("intro.lua: " .. (step == "done" and "done before (or off)" or "a new game: the contractor is waiting"))
