-- home.lua: the first morning starts at home (G426, Kees 8 Dec: "wake up in bed, first person, walk to the closet
-- (customization later, G429), walk out of the house, start the first job: 'hey, the new guy on the job'").
-- A new game only, before intro.lua's contractor (who waits at the street as before). The steps (S.home):
--   wake   the alarm: a shot from the pillow up at the ceiling, then sitting up looking into the room (you can't move)
--   dress  first person, standing by the bed; E at the wardrobe puts the work clothes on (the looks to pick: G429)
--   out    E at the door: the screen goes dark, you come out on the street by the contractor; the view is as before
--   done   intro.lua's greet takes over
-- The room is built far from the town (B.home.at, its own floor, walls and ceiling, a lamp): the bed and wardrobe are
-- POLYGON_Town's (boxes stand in without them). Saved: S.homeDone. Hooks "HomeStep" (step) and "HomeDone".
-- What you can edit: B.home (00_balance.lua): where the room is, its size, the models, the lines, the shot's seconds.
-- KHY_OPTION_HOME=off (or KHY_OPTION_INTRO=off) skips it, and so does any test, scenario or proof run (khy.proofRun,
-- G654) unless KHY_OPTION_HOME=on. It starts only when the player picks Play in the main menu
-- (hook "PlayMode": the tutorial, or New game): a run straight into the game (KHY_MAIN_MENU=0: tools/check_game, every
-- tests/run.sh scenario and film) never sees it. tests/home.lua plays it with hook.Run("PlayMode", "tutorial").

local B, S, A = shared.balance, shared.state, shared.assets
local SITE = shared.site or {}
local H = B.home or {}
local function introOff()
  if khy.option("intro") == "off" or khy.option("home") == "off" then return true end
  -- G654: never in a test, scenario or proof run (khy.proofRun); KHY_OPTION_HOME=on keeps it for tests/home.lua
  if khy.proofRun and khy.proofRun() and khy.option("home") ~= "on" then return true end
  return S.homeDone or S.introDone or (S.money or 0) > 0 or (S.tutorial or 1) > 1
end

local step = "done" -- "wake" once Play is picked (hook "PlayMode")
shared.home = { step = function() return step end, running = function() return step ~= "done" end }
local poked = {} -- tests: shared.home.press(key)
shared.home.press = function(key) poked[key] = true end

-- the line at the bottom and the dark for going out the door
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; }
  div { display: block; }
  #fade { position: absolute; left: 0; top: 0; width: 100%; height: 100%; background-color: #000000; opacity: 0; }
  #line { position: absolute; left: 20%; width: 60%; bottom: 14%; text-align: center; font-size: 24dp; color: #fff6e0;
          font-effect: outline(2dp #1c1424); }
  #hint { position: absolute; left: 20%; width: 60%; bottom: 9%; text-align: center; font-size: 18dp; color: #ffd84a;
          font-effect: outline(2dp #1c1424); }
  /* G395 r3 (phone11 portrait: "at the wardrobe" lay over Interact): upright with the touch controls (engine class
     khy-touch), the line and its hint stand above the buttons. KHY_OPTION_HOME_LINE=old: down among them (before). */
  .khy-portrait.khy-touch.clear #line { bottom: 36%; }
  .khy-portrait.khy-touch.clear #hint { bottom: 32%; }
  /* the mission on a sticky note, pencil hand (Kees 15 Dec 21:44: the paper style everywhere). G395 (phone ad20ba057: it
     lay top left under the money note, and a finger on it was the touch controls' look): top right where the work order
     goes, 24dp from the edge; upright under the money note (and lower while that sits under the frame-rate readout);
     sideways with the touch controls clear of the pause band and the action buttons, as the work order (foreman.lua).
     It is a HUD note (02_hud_notes.lua): a tap brings it to the front, its coffee ring tucks it away. */
  #mission_box { position: absolute; top: 20dp; right: 24dp; width: 336dp; }
  .khy-portrait #mission_box { top: 200dp; }
  .khy-portrait #mission_box.underfps { top: 272dp; }
  .khy-landscape.touch #mission_box { top: 12vh; right: 18vh; }
  /* KHY_OPTION_MISSION_NOTE=old: top left, not tappable (as before G395) */
  body.oldnote #mission_box { top: 6%; left: 3%; right: auto; width: 380dp; }
  #mission { display: none; position: relative; left: 0dp; width: 100%; box-sizing: border-box; padding: 12dp 16dp 14dp 16dp;
             font-family: Caveat; font-size: 28dp; color: #3b3a3a; decorator: image(../ui/sticky_yellow.png fill); transform: rotate(-1.5deg);
             box-shadow: #00000060 2dp 4dp 8dp 0dp; }
  #mission_ring { border-width: 4dp; border-color: #8a5a2a50; } /* a coffee ring on the sticky (it has none printed) */
  body.oldnote #mission_ring { display: none; }
  #mission .tag { display: block; font-size: 22dp; color: #b02a1e; font-weight: bold; }
</style></head><body id="homebody"><div id="fade"></div><div id="line"></div><div id="hint"></div>
<div id="mission_box" data-hud="mission" data-hud-label="Mission"><div id="mission"><div id="mission_ring"></div><div id="mission_text"></div></div></div></body></rml>]])
local function line(text, hint)
  ui.text(doc, "line", text or "")
  ui.rml(doc, "hint", hint or "") -- (RML: input.promptText draws the button)
end
-- Kees 15 Dec ("no little missions ... no interaction menu that you can see for the closet and the door"): the step's
-- mission top left the whole time, and a callout (dot, line, button, label) on the wardrobe or the door
local function mission(text)
  ui.property(doc, "mission", "display", text and "block" or "none")
  if text then ui.rml(doc, "mission_text", ('<span class="tag">MISSION</span>%s'):format(text)) end
end
-- G395: the sticky is a HUD note (tap: to the front; its ring: tucked away) top right, clear of the touch controls;
-- KHY_OPTION_MISSION_NOTE=old: top left and not tappable, as before
if khy.option("home_line") ~= "old" then ui.class(doc, "homebody", "clear", true) end
if khy.option("mission_note") == "old" then
  ui.class(doc, "homebody", "oldnote", true)
else
  shared.hudNote(doc, "mission", "mission")
  hook.Add("MoneyNoteUnderFps", "home", function(under) ui.class(doc, "mission_box", "underfps", under) end)
  local function touchClass(style) ui.class(doc, "homebody", "touch", style == "touch") end
  if input.style then touchClass(input.style()) end
  hook.Add("InputStyle", "home.touch", touchClass)
end
-- Kees 15 Dec 21:44: until the wardrobe you see no body of your own (a headless body stood up in front of you in the
-- wake-up shot); from the wardrobe on it is drawn, first person with your body, then third person out of the door
local bodyHidden = false
local function showBody(on)
  if player.setBodyVisible then player.setBodyVisible(on and true or false) end
  bodyHidden = not on
end
local function mark(key, at, name, label)
  if not (callout and callout.show) then return end
  if at then callout.show("home", { pos = at, name = name, label = label, input = "interact" })
  elseif callout.hide then callout.hide("home") end
end
ui.show(doc, step ~= "done")
mission(nil)

local room = {} -- world spots: bed, pillow, wardrobe, door, stand
local KHY_HOME_STAND = khy.option("home_stand") == "old" and 1.35 or 1.65 -- m from the bed's middle; KHY_OPTION_HOME_STAND=old: 1.35
local function W(l) return (H.at or Vec(-300, 40, -300)) + l end
local function place(name, at, yaw, box, colour)
  local path = name and A and A.path(name, H.pack or "POLYGON_Town")
  local m = path and models.load(path)
  if m then
    local lo = models.bounds(m)
    models.spawn(m, { pos = at + Vec(0, -(lo and lo.y or 0), 0), yaw = yaw + (models.front(m) or 0), group = "home" })
    -- (something to bump into: the model has no body)
    physics.box { pos = at + Vec(0, box.y / 2, 0), size = box, static = true, visible = false } -- (box: world-aligned)
  else
    physics.box { pos = at + Vec(0, box.y / 2, 0), size = box, static = true, color = colour }
    print(("home.lua: %s is not on this machine: a box stands in"):format(tostring(name)))
  end
end
local built = false
local function build()
  if built then return end
  built = true
  local sz = H.size or Vec(5.5, 2.6, 4.5)
  local wall, wc = 0.15, Vec(0.86, 0.83, 0.76)
  physics.box { pos = W(Vec(0, -0.1, 0)), size = Vec(sz.x, 0.2, sz.z), static = true, color = Vec(0.55, 0.42, 0.3) }
  physics.box { pos = W(Vec(0, sz.y + 0.1, 0)), size = Vec(sz.x, 0.2, sz.z), static = true, color = Vec(0.92, 0.92, 0.9) }
  physics.box { pos = W(Vec(-sz.x / 2, sz.y / 2, 0)), size = Vec(wall, sz.y, sz.z), static = true, color = wc }
  physics.box { pos = W(Vec(sz.x / 2, sz.y / 2, 0)), size = Vec(wall, sz.y, sz.z), static = true, color = wc }
  physics.box { pos = W(Vec(0, sz.y / 2, -sz.z / 2)), size = Vec(sz.x, sz.y, wall), static = true, color = wc }
  -- the front wall, the door in it (shut: E goes out)
  local dx, dw = H.doorX or 1.4, 1.0
  local leftW = (dx - dw / 2) + sz.x / 2
  local rightW = sz.x / 2 - (dx + dw / 2)
  physics.box { pos = W(Vec(-sz.x / 2 + leftW / 2, sz.y / 2, sz.z / 2)), size = Vec(leftW, sz.y, wall), static = true, color = wc }
  physics.box { pos = W(Vec(sz.x / 2 - rightW / 2, sz.y / 2, sz.z / 2)), size = Vec(rightW, sz.y, wall), static = true, color = wc }
  physics.box { pos = W(Vec(dx, 2.1 + (sz.y - 2.1) / 2, sz.z / 2)), size = Vec(dw, sz.y - 2.1, wall), static = true, color = wc }
  physics.box { pos = W(Vec(dx, 1.05, sz.z / 2)), size = Vec(dw, 2.1, 0.06), static = true, color = Vec(0.45, 0.3, 0.18) }
  physics.box { pos = W(Vec(dx + 0.35, 1.0, sz.z / 2 - 0.06)), size = Vec(0.12, 0.04, 0.06), static = true, color = Vec(0.8, 0.75, 0.5) }
  room.door = W(Vec(dx, 1.1, sz.z / 2 - 0.4))
  -- the bed along the back wall, the wardrobe on the right
  -- (POLYGON_Town's single bed is 1.7 x 2.7 m, its head at -z)
  local bed = W(Vec(-sz.x / 2 + 0.95, 0, -sz.z / 2 + 1.45))
  place(H.bed or "SM_Prop_Bed_Single_01", bed, 0, Vec(1.7, 0.6, 2.7), Vec(0.35, 0.45, 0.7))
  room.pillow = bed + Vec(0, 0.95, -1.0)
  room.stand = bed + Vec(KHY_HOME_STAND, 0, 0.6) -- (BUILD r3: 83 spawn guard lines by the bed at 1.35)
  local ward = W(Vec(sz.x / 2 - 0.45, 0, -sz.z / 2 + 0.9))
  place(H.wardrobe or "SM_Prop_Wardrobe_01", ward, -90, Vec(0.6, 2.0, 1.2), Vec(0.5, 0.36, 0.22))
  room.wardrobe = ward + Vec(-0.6, 1.1, 0)
  if light and light.point then
    light.point { pos = W(Vec(0, sz.y - 0.25, 0)), color = Vec(1.0, 0.88, 0.7), intensity = H.lamp or 4, range = 7 }
  end
end

local clock = 0
local picking = false -- the colour picker is open at the wardrobe
local function go(to)
  step, clock = to, 0
  S.home = to
  print("home.lua: " .. to)
  hook.Run("HomeStep", to)
end
-- G395 phone10 (e948589f5: on the phone Interact at the wardrobe did nothing): where you stand up, the wardrobe's spot is
-- 2.18 m away and the door's further, past the 2 m an offer reaches, so Interact only worked after a step towards it
-- (a keyboard player walks; the phone tester tapped where they stood). B.home.reach (m) for both;
-- KHY_OPTION_HOME_REACH=old: 2 m (before).
local REACH = khy.option("home_reach") == "old" and 2.0 or (H.reach or 2.6)
local function pressed(key)
  if poked[key] then poked[key] = nil; return true end
  return shared.interact and shared.interact.pressed(key)
end
local function start()
  if step == "done" then return end
  build()
  local L = H.lines or {}
  local tw = Vec(room.wardrobe.x - room.stand.x, 0, room.wardrobe.z - room.stand.z)
  room.toWardrobe = tw:length() > 0.01 and tw * (1 / tw:length()) or Vec(1, 0, 0)
  -- placed facing the door, the room's long way (BUILD r2 16 Dec: facing the wardrobe 0.9 m off was "bad spawn ... faces a
  -- wall"); the camera holds on the wardrobe all the same. KHY_OPTION_HOME_FACE=wardrobe: as before.
  -- (chunk E faced the door: 1.9 m off, still under the guard's 2 m. Now the way with the most room, of 16, by a ray
  -- at chest height: the room's long diagonal)
  local face = room.toWardrobe
  if khy.option("home_face") ~= "wardrobe" and physics and physics.raycast then
    local best = -1
    for k = 0, 15 do
      local a = k * math.pi / 8
      local d = Vec(math.sin(a), 0, math.cos(a))
      local hit = physics.raycast(room.stand + Vec(0, 1.2, 0) + d * 0.35, d, 8)
      local free = hit and hit.distance or 8
      if free > best then best, face = free, d end
    end
  end
  player.teleport(room.stand, face)
  if player.view then player.view("first", -8) end
  if player.viewCycle then player.viewCycle({ { view = "first" } }) end -- V and the wheel stay in first person at home
  showBody(false)
  if player.still then player.still(true) end
  if camera and camera.hold then
    -- waking: looking up and across the room, the wardrobe in sight (BUILD r4 f60: straight up, a bare wall and ceiling);
    -- KHY_OPTION_WAKE_LOOK=up: as before
    local look = khy.option("wake_look") == "up" and room.pillow + Vec(0, 2, 0.2) or room.pillow + Vec(2.2, 0.9, 1.6)
    camera.hold(room.pillow, look, { blend = 0 })
  end
  line(L.wake or "07:00. Your first day on the new job.")
  go("wake")
end
-- (from the menu's Play, not at Init: the level puts you at its start after the scripts load)
local frames = 0
hook.Add("Think", "home.start", function() frames = frames + 1 end)
local function begin()
  if step ~= "done" or introOff() then return end
  step = "wake"
  ui.show(doc, true)
  start()
end
hook.Add("LookPickerCall", "home", function(fn, ...) fn(...) end) -- (the picker hands its done callback back: it draws on this script's ui)
hook.Add("PlayMode", "home", function(mode)
  if mode == "tutorial" or mode == "" then begin() end -- (New game: hook "NewGame" below, after save.lua's reset)
end)

local fadeT, fadeDir = 0, 0
hook.Add("Think", "home", function(dt)
  dt = dt or 0.016
  if fadeDir ~= 0 then
    fadeT = math.max(0, math.min(1, fadeT + fadeDir * dt / (H.fade or 0.6)))
    ui.property(doc, "fade", "opacity", ("%.2f"):format(fadeT))
    if fadeDir < 0 and fadeT <= 0 then fadeDir = 0; ui.show(doc, false) end
  end
  if step == "done" then return end
  clock = clock + dt
  -- at home it stays first person (the wheel zoomed out of the room: "a floating square"), except in the character
  -- screen and while the wake-up shot holds the camera
  if (step == "dress" or step == "out") and not picking and player.view and player.view() ~= "first" then player.view("first") end
  if bodyHidden and not picking then showBody(false) end
  local L = H.lines or {}
  local T = H.seconds or {}
  if step == "wake" and frames >= (H.startFrame or 3) then
    -- the ceiling, then sitting up: the room
    -- Kees 15 Dec 21:24 ("you see yourself getting out of bed, your camera looks to the left, and you just stand up,
    -- basically your camera moving up"): the ceiling, the head turns left to the room, then the eye rises to standing
    -- height looking at the wardrobe; then you have the first person view there
    local t1, t2 = T.ceiling or 2.0, (T.ceiling or 2.0) + (T.look or 1.0)
    if clock > t1 and clock - dt <= t1 and camera and camera.hold then
      camera.hold(room.pillow + Vec(0.1, 0.05, 0.1), room.pillow + Vec(2.5, -0.2, 1.2), { blend = T.look or 1.0 })
    end
    if clock > t2 and clock - dt <= t2 and camera and camera.hold then
      camera.hold(room.stand + Vec(0, H.eye or 1.62, 0), room.wardrobe, { blend = T.sitUp or 1.2 })
    end
    if clock > (T.ceiling or 2.0) + (T.sitUp or 1.2) + (T.look or 1.0) then
      if player.view then player.view("first", -8) end
      if camera and camera.release then camera.release(0.25) end
      if player.still then player.still(false) end
      line(L.dress or "Work clothes first.", input.promptText and input.promptText("{interact} at the wardrobe") or "The wardrobe")
      mission(L.missionDress or "Get your work clothes from the wardrobe.")
      go("dress")
    end
  elseif step == "dress" then
    if shared.interact then shared.interact.offer("home.wardrobe", room.wardrobe, REACH, L.wardrobe or "Get dressed") end
    if not picking then mark("home", room.wardrobe, "Wardrobe", L.wardrobe or "Get dressed") end
    local function dressed()
      showBody(true)
      hook.Run("HomeDressed")
      line(L.dressed or "Overalls on. Boots on.", input.promptText and input.promptText("{interact} at the door") or "The door: off to work")
      mission(L.missionOut or "Go out the front door to work.")
      go("out")
    end
    if picking then -- the colour picker is open (look_picker.lua): it calls dressed when you are done
    elseif pressed("home.wardrobe") then
      mark("home", nil)
      if shared.lookPicker and shared.lookPicker.open then
        picking = true
        line(nil); mission(L.missionLook or "Pick your work clothes' colours.")
        if player.viewCycle then player.viewCycle({}) end
        if player.view then player.view("third") end -- (first person draws no body to colour)
        showBody(true)
        local here = player.position()
        local td = Vec(room.door.x - here.x, 0, room.door.z - here.z)
        shared.lookPicker.open(function(kept)
          picking = false
          showBody(true) -- dressed: your body in first person from now on
          if player.view then player.view("first", -8) end
          if player.viewCycle then player.viewCycle({ { view = "first" } }) end
          dressed()
        end, { pos = here, facing = td:length() > 0.01 and td * (1 / td:length()) or Vec(0, 0, 1) })
      else dressed() end
    end
  elseif step == "out" then
    if shared.interact then shared.interact.offer("home.door", room.door, REACH, L.door or "Go to work") end
    mark("home", fadeDir == 0 and room.door or nil, "Front door", L.door or "Go to work")
    if pressed("home.door") and fadeDir == 0 then fadeDir, clock = 1, 0 end
    if fadeDir > 0 and fadeT >= 1 then
      local at = SITE.start or Vec(0, 0, 11)
      player.teleport(at, SITE.startFacing or Vec(0, 0, -1))
      if player.viewCycle then player.viewCycle({}) end
      if player.view then player.view("third") end -- out of the door: the third person game starts
      line(nil)
      mission(nil); mark("home", nil)
      showBody(true)
      fadeDir = -1
      S.homeDone = true
      go("done")
      hook.Run("HomeDone")
    end
  end
end)
hook.Add("NewGame", "home", function()
  if khy.option("intro") == "off" or khy.option("home") == "off" then return end
  S.homeDone = nil
  begin()
end)
hook.Add("TutorialSkipped", "home", function()
  if step ~= "done" then
    if shared.lookPicker and shared.lookPicker.isOpen() then shared.lookPicker.close(true) end
    picking = false
    if camera and camera.release then camera.release() end
    if player.viewCycle then player.viewCycle({}) end
    if player.still then player.still(false) end
    line(nil); mission(nil); mark("home", nil); ui.show(doc, false)
    showBody(true)
    S.homeDone = true
    go("done")
  end
end)
print("home.lua: " .. (introOff() and "done before (or off)" or "a new game: you wake up at home when Play is picked"))
