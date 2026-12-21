-- sparring.lua: a sparring partner in the dungeon hall (task 175, docs/COMBAT.md "Movesets").
--
-- The combat core with the mannequin: you and a sparring partner, each with a weapon from
-- assets/combat (combat.*). Weight means intention, not slowness: every swing winds up (you can
-- feint it), lands (committed) and recovers short when you chain the next one. Light x3, heavy x2
-- and mixes (light light heavy = the finisher); every swing comes from a side you pick, and a
-- guard held to the wrong side lets it through. Raise the guard just before a blow lands and
-- you parry it: 1.5 times its force goes back at the swinger.
--
-- Off unless asked (developer builds, KHY_OPTION_<NAME>):
--   SPAR=1          you fight the sparring partner in the hall (all the lights lit)
--   SPAR=auto       a fight that plays by itself, the same every run: your combos, a feint, a block,
--                   a parry, the partner's answers. For the PC video; the log says each move
--   WEAPON=<name>   yours: sword_shield (default), greatsword, hammer, dual_blades, bow
--   FOE=<name>      the partner's weapon (default sword_shield)
--   BUILD=light|medium|heavy   your body (default medium); FOE_BUILD the partner's (default heavy)
--   HAND=left       you are left-handed: every swing mirrored
--   SPAR_CAM=follow the usual camera behind you in SPAR=auto (default: from the side, both bodies in view)
--   SPAR_CAM=close  the side camera nearer, both fighters head to toe, standing back when one lies (a close look at a hit or a get-up; tasks 196b, 196c)
--   SPAR_TRACE=1    the partner's ragdoll state, lean and balance in the log four times a second (196b)
--   SPAR_FALL=facedown  every knockdown of the partner (a connected one, and SPAR=auto's finisher) throws it
--                   forward onto its chest, so it gets up face down on its hands and knees; SPAR_FALL=faceup
--                   onto its back. Default: the blow decides (from the front: mostly on its back)
--   SPAR_SKIN=1     every screen (G811/G1013): blows land on the partner's own skin; a joined screen claims the hits
--                   it sees and the host judges them on the partner's pose at that moment (log: "spar: limb claim
--                   from ...: taken, seenOff N mm"); bruises stay where blows met the skin, on every screen
--   SPAR_BOT=1      joined online (task 181): you close in on the host's partner and swing by yourself
--                   (a light every 1.6 s, from a side that changes), for tests and the two-window video
--   BLADE=0         a sphere in front of the swinger hits, as in 175 (default since 175b: the blade is
--                   what hits, on the body's own hurt boxes: head, torso, arms, hands, legs)
--
-- Controls (the shared demo layout): main action (left click / R2) light, second action
-- (F / X) heavy, aim (right mouse / L2) guard, interact (E / Y) feint, crouch (C / B) dodge,
-- item before/after (Z, X / d-pad) or 1-4 the side you swing from and guard: left, right,
-- top, thrust.
--
-- Online (task 181, Online.h): the partner is the host's. The host runs its mind and its fight; a
-- friend's swings are pressed on the host (sp.press) by a fighter of theirs there (a "ghost" on
-- their body), so the host decides every hit, and every hit, swing and fall goes out (sp.hit,
-- sp.swing): a joiner's screen shows the partner reel only when the host said it was hit. For lag
-- the host keeps where the partner stood over the last second (hit history): a friend's swing is
-- tested against the partner where their screen showed it, not where it has walked since.
--
-- Task 196 (combat round 3): the partner's body is a powered ragdoll (ragdoll.*): a blow lands on the
-- part it touches and the balance decides: a light hit moves only that part (a thigh hit moves the
-- thigh), a harder one makes the legs step to catch the body, one stronger than balance and guard can
-- take drops it loose (with muscle tone: soft knees, curled fingers), and it gets up by itself. A
-- braced block leans into the blow and slides back. Every weapon strikes with its edge, face or point
-- (assets/combat/*.combo.json "strike"): the hand rolls it so that side leads, a flat lands softer, and
-- a blade stops at the skin of what it hits. Health bars (RmlUi) over both fighters and on the HUD.
--   SPAR_KERB=<cm>      a raised floor in front of the partner (hand IK of a face-down get-up, with FALL=facedown)
--   RAGDOLL=0       the 175b clip falls instead of the ragdoll (the before)
--   SPAR_WOUNDS=1   the partner's limbs come off (a stump is drawn), a thrust into its neck kills, its body stops a
--                   blade that carries too little, cut limbs bleed (tasks 186, 177). A parry's thrown-back swing and a
--                   blade stopped in you push the partner's arm (its ragdoll) either way.
--
-- Not yet: the cut-off piece falling as its own body (models.keepBones makes its copy), your own body as a ragdoll.

local rawOpt = khy.option or function() return nil end
local WORLD_KEYS = { spar = true, foe = true, foe_build = true } -- online: the host's (dungeon.lua's opt)
local function opt(k)
  if WORLD_KEYS[k] and online then
    local has, v = online.option(k)
    if has then return v end
  end
  return rawOpt(k)
end
local mode = opt("spar")
if not mode or mode == "0" then return end
-- Task 181: joined online, this screen shows the host's partner and asks the host for every swing.
local client = online and (online.state()) == "client"
local auto = mode == "auto" and not client
local function myId() return online and online.playerId(0) or 0 end
local function v3(p) return { p.x, p.y, p.z } end
local function fromV3(t) return type(t) == "table" and Vec(tonumber(t[1]) or 0, tonumber(t[2]) or 0, tonumber(t[3]) or 0) or nil end
local function hosting() return online and (online.state()) == "host" end
local function send(name, data) if net and net.send then net.send(name, data) end end
local blade = opt("blade") ~= "0"
local useRagdoll = opt("ragdoll") ~= "0" and ragdoll ~= nil
-- The blow at the struck part, x the push combat gives the whole body (a part is lighter than the
-- body, so it moves more): tuned so a light swing makes a flinch, a combo's last swing or a heavy a
-- stagger, a heavy finisher or a hammer on an open guard a fall (assets/ragdoll/humanoid.ragdoll.json
-- holds the balance's numbers).
local PART_PUSH = 1.5
-- Task 177: a parry's thrown-back swing and a blade stopped in a body push the attacker's arm (the arm and its weapon
-- weigh about this much, kg): the ragdoll's own rules decide flinch or stagger.
local ARM_KG = 8
-- Tasks 186/177, SPAR_WOUNDS=1: the partner's limbs can be cut off (drawn as a stump), a thrust into its neck kills,
-- its parts resist the blade and cut limbs bleed. Off by default.
local wounds = opt("spar_wounds") == "1"
-- G811/G1013, SPAR_SKIN=1 (set it on every screen): blows on the partner land on its own skin (combat.body {skin},
-- one piece per bone), and a joined screen claims each hit it sees (combat.skinTouch, sp.claim). The host judges the
-- claim on the partner as it stood at the moment that screen showed (combat.skinRecord, combat.skinJudge) and logs how
-- far apart the two poses put the point ("spar: limb claim from ...: seenOff N mm"). A bruise stays on the skin where
-- each blow met it, on every screen (combat.skinPoint each frame). Off by default.
local skinHits = opt("spar_skin") == "1"
local bruises = {}          -- {piece, rest, decal}: the oldest goes past BRUISES
local BRUISES = 12
local claimedSwing = false  -- joined: this swing has claimed its hit
local claims = { n = 0, taken = 0, sum = 0, max = 0 } -- host: the friends' claims so far and their seenOff (m)
local BUILD_MASS = { light = 60, medium = 75, heavy = 95 }

local SIDES = { "left", "right", "top", "thrust" }
local mine = { weapon = opt("weapon") or "sword_shield", build = opt("build") or "medium", hand = opt("hand") == "left" and "left" or "right" }
local theirs = { weapon = opt("foe") or "sword_shield", build = opt("foe_build") or "heavy" }

-- ------------------------------------------------------------------ the weapons' models
local weaponInfo = {}
for _, w in ipairs(combat.weapons()) do weaponInfo[w.name] = w end
-- How far apart to stand so the blade reaches the other's chest (task 175b, measured in the cloud
-- run: at 1.4 m the sword's tip passed 0.5 m short of the body): the swinging hand comes about
-- 0.35 m forward of the feet, the blade's outer two thirds sweep the body.
local function spacing(weaponName)
  local w = weaponInfo[weaponName]
  return 0.35 + 0.7 * ((w and w.length and w.length > 0) and w.length or 0.85)
end
local function firstModel(list)
  for name in string.gmatch(list or "", "[^|]+") do
    local id = models.load(name)
    if id then return id, name end
  end
  -- Without the packs: the demo's plain stick (models/torch.obj), so a swing still shows.
  return models.load("torch"), "torch"
end

-- ------------------------------------------------------------------ the partner's body
local man = models.load("assets/animations/UAL1_Standard.fbx")
-- Its face's yaw (task 175b, Kees: "why is the opponent not facing the attacker"): UAL's mannequin
-- faces -Z in its file, so a heading's yaw alone turned its back to you.
local FRONT = man and models.front(man) or 0
local clipSet = {}
local function addClips()
  clipSet = {}
  for _, n in ipairs(models.clips(man) or {}) do clipSet[n] = true end
end
if man then
  -- UAL 2's sword swings when the pack is there (assets/animations/UAL2.fbx on the PC).
  local ual2 = models.load("assets/animations/UAL2.fbx")
  if ual2 then models.retarget(man, ual2) end
  addClips()
  -- Every swing also from the other side.
  local names = {}
  for n in pairs(clipSet) do
    if (n:find("Sword_") or n:find("Punch_") or n:find("Spell_Simple_Shoot")) and not n:find("_Mirrored") then names[#names + 1] = n end
  end
  table.sort(names)
  for _, n in ipairs(names) do models.mirror(man, n, n .. "_Mirrored") end
  addClips()
end
-- The first of a move's clips this body has ("Armature|Sword_Attack" counts for "Sword_Attack").
local function clipFor(list, mirror)
  for _, c in ipairs(list or {}) do
    local want = mirror and (c .. "_Mirrored") or c
    for n in pairs(clipSet) do
      if n == want or n:sub(-(#want + 1)) == "|" .. want then return n end
    end
  end
  return nil
end
local function hasClip(name) return clipFor({ name }, false) ~= nil end

-- ------------------------------------------------------------------ the fighters
local started = false
local me, foe, body, foeWeapon
local foePos, foeVel, foeYaw = Vec(0, 0, 0), Vec(0, 0, 0), 0
local foeDir, foeStep = Vec(0, 0, 1), 0 -- where it faces and how fast it steps (online: sent to the others)
local side = mine.hand == "left" and "left" or "right"
local foeSide, foeGuard = "right", "right"
local plan, planAt, planWait = nil, 0, 1.0
local t0 = nil   -- when the fight began (khy.time)
local bodyLoop = nil
local guardOn = false -- the arms' own sword guard (UAL's Sword_Idle on the upper-body layer) is playing
-- Task 175b (the 175 PC run: after a knockdown the partner sat on the floor for good): the fall
-- plays while it is down; the moment combat has it up again (knockdownTime, about 2 s) it gets up
-- with a clip (UAL 2's LayToIdle or KipUp; UAL 1 alone: a crouch) and only then walks again.
local foeDown, upUntil = false, 0
local foeLook = nil -- where the partner faces now (eases toward you; task 196)
local foeRag = "animated" -- the ragdoll's state last frame
local trace, traceAt, beatAt = opt("spar_trace") == "1", nil, nil
-- SPAR_FALL=facedown|faceup: a knockdown the same way every time, for a look at each get-up. A blow that only just
-- puts the body down (a push under its balance's 4.5 m/s) crumples it whichever way its pose leans, so the way it
-- lands is luck; this one is the push the physics tests use (JoltRagdoll.AFaceDownBodyGetsUpOnHandsAndKneesThenStands:
-- 6 m/s at the torso, from behind), along the partner's own front (or back), whatever side the blow came from.
local fallWay = opt("spar_fall")
if fallWay ~= "facedown" and fallWay ~= "faceup" then fallWay = nil end
local FORCED_FALL_PUSH = 6.0
-- The blow a forced knockdown lands instead: at the torso, along the front (face down) or the back (face up), and
-- the attacker on the other side. Nil when SPAR_FALL is not set.
local function forcedFallBlow()
  if not fallWay then return nil end
  local front = Vec(foeDir.x, 0, foeDir.z)
  front = front:length() > 0.01 and front:normalized() or Vec(0, 0, 1)
  local along = fallWay == "facedown" and front or front * -1
  return foePos + Vec(0, 1.3, 0), along * FORCED_FALL_PUSH, foePos - along * 1.5
end
local foeFallsSaid = 0 -- falls already in the log (task 196b: a fall from leaning too far is never silent)
-- Turns `from` toward `to` (flat unit vectors) at most 300 degrees a second: a person's quick turn.
local function turnToward(from, to, dt)
  local a, b = math.atan(from.x, from.z), math.atan(to.x, to.z)
  local d = (b - a + math.pi) % (2 * math.pi) - math.pi
  local maxStep = math.rad(300) * dt
  if d > maxStep then d = maxStep elseif d < -maxStep then d = -maxStep end
  local y = a + d
  return Vec(math.sin(y), 0, math.cos(y))
end
local GET_UP = { "LayToIdle", "KipUp" }
local log = {}
local function say(text)
  khy.log("spar: " .. text)
  log[#log + 1] = text
  if #log > 4 then table.remove(log, 1) end
end
local function stateOf(id) return combat.info(id) end

-- Task 196c: the finisher ought to knock the partner down, but whether a swing connects (and with how much poise left) depends on
-- where the bodies stand when it lands, which differs with the frame rate: the PC run (2026-11-21) never saw a fall in the fight, the
-- fixed-step cloud run did. So the fight does not leave it to luck: if no fall has happened by now, the finisher's blow is what
-- puts it down, through the same ragdoll.hit a connected knockdown makes. One real fall and get-up per fight, at any frame rate.
local function finisherFall(from)
  if client or not useRagdoll or not body then return end
  if foeFallsSaid > 0 or foeDown then return end
  local along = Vec(foePos.x - from.x, 0, foePos.z - from.z)
  along = along:length() > 0.01 and along:normalized() or Vec(0, 0, 1)
  local point, push, by = forcedFallBlow()
  local r = ragdoll.hit(body, point or (foePos + Vec(0, 1.2, 0)), push or (along * 1.5 * PART_PUSH), { fall = true, from = by or from })
  say(string.format("the partner's %s: %s (the finisher's blow: SPAR=auto always has one fall)", r.part or "body", r.reaction))
  foeFallsSaid = ragdoll.info(body).falls
  foeDown, bodyLoop = true, nil
end

local function playFoe(clipList, opts)
  if not body then return false end
  guardOn = false
  local c = clipFor(clipList, opts and opts.mirror)
  if not c then return false end
  local speed = opts.rate or 1
  -- Task 175b (Kees: the blade didn't touch the body it hit): a swing's fastest moment of the sword
  -- hand lands in the middle of combat's active window, so the blade is in you while the hit counts.
  if opts.hitAt then
    local peak = anim.strikeAt(body, c, "hand_r", "pelvis")
    if peak then speed = math.max(0.4, math.min(3, peak / opts.hitAt)) end
  end
  anim.play(body, c, { layer = opts.layer or 1, fade = opts.fade or 0.06, mode = "fromStart", loop = false, speed = speed })
  return true
end

-- Kees, b64 dungeon film: the partner's blade lay across its hip with its hand empty-looking. At rest it holds a guard: its arms play
-- Sword_Idle (hand up in front, blade up) on the upper-body layer, between swings and until it is hit or down; the blade then follows
-- the fist (combat.wield turns it only a wrist's worth).
local function raiseFoeGuard(now)
  if not body or foeDown or guardOn or now < upUntil then return end
  local info = combat.info(foe)
  if info and info.state ~= "idle" then return end
  local c = clipFor({ "Sword_Idle" }, false)
  if not c then return end
  anim.play(body, c, { layer = 1, fade = 0.25, loop = true })
  guardOn = true
end

local function begin()
  started = true
  planAt = khy.time() + 2.5   -- a breath before the partner's first swing
  local pos, facing = player.position(), player.facing()
  me = combat.add({ team = 0, weapon = mine.weapon, build = mine.build, hand = mine.hand, pos = pos, facing = facing })
  foePos = pos + facing * (spacing(mine.weapon) + 0.2)
  foeYaw = math.deg(math.atan(-facing.x, -facing.z)) + FRONT
  foeDir = facing * -1
  -- (Joined online the partner here only holds its sword and shows where it stands: on your own team,
  -- so this screen decides no hit; the host does.)
  foe = combat.add({ team = client and 0 or 1, weapon = theirs.weapon, build = theirs.build, pos = foePos, facing = facing * -1, health = 160 })
  -- Your weapon in your hand.
  local w = weaponInfo[mine.weapon]
  local wid, wn = nil, nil
  if w then wid, wn = firstModel(w.model) end
  -- In the hand you fight with (HAND=left: the left one, task 175b), the blade out past the thumb.
  -- Task 202b: at its grab point when the editor gave it one (interactions.json), else by the handle
  -- found from its shape (the cross guard's side: a Polytope sword stands on its point in the file).
  if wid then player.hold(wid, { grip = 0.12, hand = mine.hand, grab = true }) end
  -- Task 175b (Kees: the blade didn't touch the body it hit; the duel's exact hitboxes weren't used):
  -- your body's hurt boxes ride its bones, and the blade in your hand is what hits.
  local myBody = player.body and player.body()
  if myBody then combat.body(me, myBody) end
  local item = player.heldItem and player.heldItem()
  if blade and myBody and item and w then
    combat.wield(me, myBody, item, { bone = mine.hand == "left" and "hand_l" or "hand_r", placed = true, grip = 0.12, length = w.length })
  end
  if w and wn == "torch" then khy.log("spar: no model for " .. mine.weapon .. " (" .. tostring(w.model) .. "): the plain stick stands in")
  elseif wn then say("your " .. mine.weapon .. ": " .. wn) end
  -- KERB=<cm> (films the face-down get-up's hand IK, with SPAR_FALL=facedown): a raised floor in front of the partner, where a face-down
  -- fall puts its hands (its edge 0.5 m ahead of the partner, 1.5 m deep, 2.4 m wide). Off by default.
  local kerbCm = tonumber(opt("spar_kerb") or "") or 0
  if kerbCm > 0 and physics and physics.box then
    local toMe = Vec(pos.x - foePos.x, 0, pos.z - foePos.z)
    if toMe:length() > 0.01 then
      toMe = toMe:normalized()
      local h = kerbCm / 100
      local c = foePos + toMe * (0.5 + 0.75)
      local side = math.abs(toMe.x) > math.abs(toMe.z)
      physics.box { pos = Vec(c.x, h / 2, c.z), size = side and Vec(1.5, h, 2.4) or Vec(2.4, h, 1.5), static = true, color = Vec(0.55, 0.52, 0.5) }
      say(string.format("a %.0f cm kerb ahead of the partner", kerbCm))
    end
  end
  -- The partner, with its weapon.
  if man then
    body = models.spawn(man, { pos = foePos, yaw = foeYaw, tint = Vec(0.35, 0.45, 0.85) })
    anim.layer(body, 1, { mask = { "spine_01" } })
    -- Idle_Loop, not Sword_Idle (UAL's sword stance stands side-on); the partner faces you through
    -- FRONT above (Kees, 175 video: it had its back to you). Its hurt boxes ride its bones (combat.body).
    anim.play(body, "Idle_Loop", 0.2)
    combat.body(foe, body, { wounds = wounds, skin = skinHits })
    -- Task 196: a powered ragdoll under the clips (Jolt), from the first blow on.
    if useRagdoll then
      local ok, why = ragdoll.add(body, { mass = BUILD_MASS[theirs.build] or 75, tuning = "humanoid" })
      if not ok then useRagdoll = false khy.log("spar: no ragdoll for the partner: " .. tostring(why)) end
    end
    local fw = weaponInfo[theirs.weapon]
    local fid, fn = nil, nil
    if fw then fid, fn = firstModel(fw.model) end
    if fn and fn ~= "torch" then say("the partner's " .. theirs.weapon .. ": " .. fn) end
    if fid then
      foeWeapon = models.spawn(fid, { pos = foePos })
      -- Held by its handle in the palm, the blade out past the thumb; never through the floor (175b).
      local how = combat.wield(foe, body, foeWeapon, { bone = "hand_r", grip = 0.12, length = blade and fw.length or 0 })
      say("the partner holds its " .. theirs.weapon .. " by its " .. tostring(how))
    end
  else
    khy.log("spar: assets/animations/UAL1_Standard.fbx not found: the partner has no body")
  end
  say(string.format("you: %s, %s build, %s hand; partner: %s, %s build", mine.weapon, mine.build, mine.hand, theirs.weapon, theirs.build))
end

-- ------------------------------------------------------------------ the ring's lamp and, in auto, the side camera
-- A lamp over the two of you (the hall's wall torches leave its middle dark), and in SPAR=auto the
-- camera stands to the side at 3.6 m so both bodies show (behind you, yours hides the partner).
-- SPAR_CAM=follow keeps the usual camera.
local ringLamp, ringTried = nil, false
local sideCam = auto and opt("spar_cam") ~= "follow"
-- SPAR_CAM=close (task 196b): the side camera nearer, for a close look at a hit and a get-up. Task 196c: at 2 m the view was 1.5 m
-- tall and cut the partner's head off, and the first fix (3 m) still cut the feet of the nearer one and a partner thrown back off the
-- side. Now the distance follows the fighters: at fov 42 on 16:9 the view is 1.27 x the distance wide, so it stands back far enough
-- for both plus 2.8 m (a body lying out), and never nearer than 3.4 m (2.6 m tall there: a 1.95 m partner head to toe, and the
-- nearer fighter's feet, with room), looking at their middle (0.95 m up), the camera at 1.0 m.
local camDist, camFov, camUp, camLook = 3.6, 50, 1.5, 1.0
local closeCam = opt("spar_cam") == "close"
if closeCam then camDist, camFov, camUp, camLook = 3.4, 42, 1.0, 0.95 end
local function ring(pos)
  -- Task 196c: a partner on the floor lies stretched out away from you, its feet at its fight position and its head 1.8 m on (the
  -- ragdoll's root is the feet, so it can't say): the camera frames the middle of the body, not the feet.
  local foeSpot = foePos
  if sideCam and foeDown then
    local away = Vec(foePos.x - pos.x, 0, foePos.z - pos.z)
    if away:length() > 0.01 then foeSpot = foePos + away:normalized() * 1.1 end
  end
  local mid = (pos + foeSpot) * 0.5
  if not ringTried then
    ringTried = true
    ringLamp = light.point { pos = mid + Vec(0, 2.6, 0), color = Vec(1.0, 0.72, 0.45), intensity = 9, range = 7, shadows = false, inverseSquare = true }
  elseif ringLamp then
    light.move(ringLamp, mid + Vec(0, 2.6, 0))
  end
  if sideCam then
    local along = Vec(foePos.x - pos.x, 0, foePos.z - pos.z)
    along = along:length() > 0.01 and along:normalized() or Vec(0, 0, 1)
    local side_ = Vec(-along.z, 0, along.x)
    if closeCam then camDist = math.max(3.4, (Vec(foeSpot.x - pos.x, 0, foeSpot.z - pos.z):length() + 2.8) / 1.27) end
    camera.hold(mid + side_ * camDist + Vec(0, camUp, 0), mid + Vec(0, camLook, 0), { fov = camFov, blend = 0 })
  end
end

-- ------------------------------------------------------------------ SPAR=auto: a fight that plays by itself
-- {time, what, side}: light, heavy, feint, block on/off, dodge. Times in seconds from the start.
local SCRIPT = {
  { 1.0, "light", "right" }, { 1.25, "light", "left" }, { 1.5, "light", "top" },        -- light x3, right -> left -> overhead
  { 3.2, "heavy", "top" }, { 3.6, "heavy", "right" },                                  -- heavy x2
  { 5.6, "light", "left" }, { 5.85, "light", "right" }, { 6.1, "heavy", "top" },        -- light light heavy: the finisher
  { 7.0, "knockdown" },                                                                  -- ...which must put the partner down once a fight (task 196c)
  { 8.2, "heavy", "right" }, { 8.3, "feint" }, { 8.45, "light", "left" },              -- a heavy feinted into a quick light
  { 10.0, "guard", "right" }, { 12.5, "guard" },                                        -- hold the guard while the partner swings
  { 13.5, "parry" },                                                                    -- raise it just before its blow: a parry
  { 15.5, "dodge" },
  { 16.5, "light", "thrust" }, { 16.75, "heavy", "top" },                               -- the riposte
}
local scriptAt = 1
local parryArmed = false
-- The partner's part in it: it waits while you show your combos, then swings into your guard
-- (two from its left land on your guarded right, one from its right finds the open side), a heavy
-- you parry, and a light you roll under.
local FOE_SCRIPT = {
  { 3.0, "guard", "top" }, { 4.7, "guard" },   -- your overhead heavy is blocked, the next from your right finds its open left
  { 10.4, "light", "left" }, { 10.75, "light", "left" }, { 11.6, "light", "right" },
  { 13.6, "heavy", "top" },
  { 15.35, "light", "right" },
}
local foeAt = 1

-- ------------------------------------------------------------------ the partner's mind (a stand-in: 185 is real AI)
local PATTERNS = { { "light", "light", "light" }, { "heavy", "heavy" }, { "light", "light", "heavy" }, { "heavy", "light" } }
local foeRand = 175
local function rnd()
  foeRand = (foeRand * 1103515245 + 12345) % 2147483648
  return foeRand / 2147483648
end

local function partner(dt, now, pos, target)
  local f, m = stateOf(foe), stateOf(target or me)
  if not f.alive then return end
  -- Walk up to sword reach, face you.
  local to = Vec(pos.x - foePos.x, 0, pos.z - foePos.z)
  local dist = to:length()
  local dir = dist > 0.01 and to * (1 / dist) or Vec(0, 0, 1)
  local free = f.state == "idle" and not f.blocking and not foeDown and now >= upUntil
  local step = 0
  -- Its blade's reach, now that the blade itself hits (175b, spacing above). Never into you: it backs
  -- off when closer than that by a quarter metre.
  local near = spacing(theirs.weapon)
  if free and dist > near + 0.1 then step = 1.4 * f.speed elseif dist < near - 0.25 then step = -1.0 end
  if f.state == "knockdown" or foeDown or now < upUntil then step = 0 end -- a body on the floor doesn't slide
  foeVel = foeVel * math.max(0, 1 - dt * 6)
  -- Task 196: while the ragdoll has the body (reeling, stepping, down, getting up) its feet are the
  -- partner's place, and it turns back toward you at a person's speed, never in one frame.
  local r = useRagdoll and body and ragdoll.info(body) or nil
  -- SPAR_TRACE=1 (task 196b): the ragdoll's state four times a second while it has the body.
  if trace and r and r.physical and now >= (traceAt or 0) then
    traceAt = now + 0.25
    khy.log(string.format("spar: trace %.2f %s tilt %.0f balance %.2f steps %d", now - (t0 or now), r.state, r.tilt or 0, r.balance, r.steps))
  end
  if r and r.physical then
    foePos, step, foeVel = r.feet, 0, Vec(0, 0, 0)
    foeLook = r.facing
  else
    foePos = foePos + (dir * step + foeVel) * dt
    foeLook = turnToward(foeLook or dir, dir, dt)
  end
  foeYaw = math.deg(math.atan(foeLook.x, foeLook.z)) + FRONT
  foeDir, foeStep = foeLook, step
  combat.place(foe, foePos, foeLook)
  if body and not (r and r.physical) then
    models.move(body, foePos, foeYaw)
    -- On the ground or getting up, its own clip plays (not the walk or the stance).
    local want = step ~= 0 and "Walk_Loop" or "Idle_Loop"
    if not foeDown and now >= upUntil and want ~= bodyLoop then anim.play(body, want, 0.2) bodyLoop = want end
    raiseFoeGuard(now)
  end
  -- Your swing coming: guard toward where it lands (on its left when you swing from your right).
  if auto then
    -- (SPAR=auto: the guard is in FOE_SCRIPT, so the combos you show aren't parried at random.)
  elseif m.state == "windup" and f.state == "idle" then
    local land = m.from == "right" and "left" or (m.from == "left" and "right" or "top")
    if not f.blocking and m.windupLeft < 0.25 and rnd() < 0.55 then
      foeGuard = land
      combat.block(foe, true, land)
    end
  elseif f.blocking and m.state ~= "windup" and m.state ~= "active" then
    combat.block(foe, false)
  end
  -- SPAR=auto: its part of the fixed fight, nothing else.
  if auto then
    local s = FOE_SCRIPT[foeAt]
    -- (not from the floor: a fallen partner swings once it is up)
    while s and now - (t0 or now) >= s[1] and not foeDown and now >= upUntil do
      if s[2] == "guard" then combat.block(foe, s[3] ~= nil, s[3]) else combat.press(foe, s[2], s[3]) end
      foeAt = foeAt + 1
      s = FOE_SCRIPT[foeAt]
    end
    return
  end
  -- Its own strings of swings, with a breath between them.
  if not plan and now >= planAt and dist < 2.0 and free then
    plan = {}
    for _, what in ipairs(PATTERNS[math.floor(rnd() * #PATTERNS) + 1]) do plan[#plan + 1] = what end
    planWait = 0
  end
  if plan then
    planWait = planWait - dt
    if planWait <= 0 and (f.canAttack or f.state == "idle") then
      local what = table.remove(plan, 1)
      foeSide = SIDES[math.floor(rnd() * 3) + 1]
      combat.press(foe, what, foeSide)
      planWait = what == "heavy" and 0.45 or 0.28
      if #plan == 0 then plan, planAt = nil, now + 0.9 + rnd() * 0.8 end
    end
  end
end

-- ------------------------------------------------------------------ what landed
local NOISE = { hit = "weapon.hit", blocked = "weapon.clash", ["guard broken"] = "weapon.clash", parried = "weapon.clash", knockdown = "weapon.hit", killed = "weapon.hit" }
local function feel(e)
  local heavy = e.hitStop >= 0.12
  local sound = NOISE[e.outcome] or "weapon.hit"
  local guardW = weaponInfo[e.target == me and mine.weapon or theirs.weapon]
  if e.outcome == "blocked" and guardW and guardW.shield then sound = "weapon.shield" end
  if not audio.event(sound, { pos = e.point, volume = heavy and 1.0 or 0.8, intensity = heavy and 1 or 0.4 }) then
    audio.event(sound == "weapon.shield" and "impact.wood" or "impact.metal", { pos = e.point, volume = 0.7 })
  end
  fx.play("sparks", e.point, { normal = Vec(0, 1, 0) })
  if not e.far then -- a friend's fight across the hall doesn't shake your camera
    camera.shake(e.outcome == "parried" and 0.35 or (heavy and 0.25 or 0.12), 0.25)
    input.rumble(heavy and 0.7 or 0.4, 0.3, 0.15)
  end
  local who = e.attacker == me and "you" or (e.attacker == foe and "partner" or (e.who or "a friend"))
  say(string.format("%s %s from %s: %s%s, %.0f damage%s%s", who, e.attack, e.from, e.outcome, (e.zone or "") ~= "" and (" on the " .. e.zone) or "", e.damage,
    e.wrongGuard and " (guard on the wrong side)" or "", e.outcome == "parried" and string.format(", %.0f kg m/s back", e.returned:length()) or ""))
  if e.target == foe then
    if useRagdoll and body then
      -- Task 196: the blow goes into the part it touched; the balance decides the rest.
      local fall = e.outcome == "killed" or e.outcome == "knockdown"
      local brace = (e.outcome == "blocked" or e.outcome == "guard broken") and 1 or 0
      local away = Vec(e.push.x, e.push.y, e.push.z)
      local point, push, by = e.point, away * PART_PUSH, player.position()
      if fall then -- SPAR_FALL: the knockdown lands one way every time
        local fp, fpush, fby = forcedFallBlow()
        if fp then point, push, by = fp, fpush, fby end
      end
      local r = ragdoll.hit(body, point, push, { brace = brace, fall = fall, from = by })
      if r.reaction ~= "none" then say(string.format("the partner's %s: %s", r.part or "body", r.reaction)) end
      if r.reaction == "fall" then foeFallsSaid = ragdoll.info(body).falls end
      if fall then foeDown, bodyLoop = true, nil end
    else
      -- The blow moves it (heavier bodies less: push already says how much).
      foeVel = foeVel + Vec(e.push.x, 0, e.push.z)
      if e.outcome == "killed" or e.outcome == "knockdown" then
        playFoe({ "Hit_Knockback", "Death01" }, { layer = 0, fade = 0.1 })
        foeDown, bodyLoop = true, nil
      elseif e.outcome == "hit" then
        playFoe({ "Hit_Chest", "Hit_Head" }, { fade = 0.04 })
      end
    end
  elseif e.target == me then
    player.endStrike()
    if e.outcome == "parried" then say("your swing is thrown back: you are open") end
  end
  if e.attacker == foe and e.outcome == "parried" then playFoe({ "Hit_Head", "Hit_Chest" }, { fade = 0.04 }) end
  -- Task 177: the force goes back into the partner's arm (the part nearest where the blades met).
  if e.attacker == foe and useRagdoll and body and not foeDown then
    local back = e.outcome == "parried" and e.returned or (e.stuck and e.bladeBack) or nil
    if back and back:length() > 0.01 then ragdoll.hit(body, e.point, back * (1 / ARM_KG), { brace = 0, from = e.point - back }) end
  end
  if e.target == foe and (e.severed or e.vital or e.stuck or e.bled) then
    say(string.format("%s%s%s%s", e.vital and "a vital point: " or "", e.severed and ("the partner's " .. e.limb .. " comes off") or "",
      e.stuck and string.format("the blade stops in its %s (%.0f of %.0f J)", e.part, e.absorbed, e.energy) or "", e.bled and "it bled out" or ""))
  end
end

-- ------------------------------------------------------------------ online (task 181)
-- The weapons by number (a friend's flags carry theirs), sorted so every screen counts the same.
local weaponNames = {}
for _, w in ipairs(combat.weapons()) do weaponNames[#weaponNames + 1] = w.name end
table.sort(weaponNames)
local function weaponIndex(name) for i, n in ipairs(weaponNames) do if n == name then return i end end return 0 end
local GUARD_NUM = { left = 0, right = 1, top = 2 }
local GUARD_NAME = { [0] = "left", [1] = "right", [2] = "top" }
local SIDE_OK = { left = true, right = true, top = true, thrust = true, any = true }
local ghosts = {}       -- host: friend's id -> their fighter here {id, name, pos, offset, untilT, bound}
local history = {}      -- host: where the partner stood, {t, pos}, the last second
local HISTORY_SECONDS = 1.0 -- at most a second back (a friend on a slow link isn't favoured further)
local weaponModels = {} -- weapon name -> model, for friends' hands
local myHealth, foeHealth = nil, nil -- joined: what the host says
local foeState = 0                    -- joined: the host's partner, 0 up, 1 down
local function weaponModel(name)
  if weaponModels[name] == nil then
    local w = weaponInfo[name]
    weaponModels[name] = (w and firstModel(w.model)) or false
  end
  return weaponModels[name] or nil
end
local function whoOf(fighter)
  if fighter == me then return myId() end
  if fighter == foe then return -1 end
  for id, g in pairs(ghosts) do if g.id == fighter then return id end end
  return -2
end
local function nameOf(fighter)
  for _, g in pairs(ghosts) do if g.id == fighter then return g.name end end
  return nil
end

-- Host: a fighter for every friend holding a weapon, on their body here; the partner's place in
-- the hit history; the partner out as one of the host's players (others draw it from that).
local function hostFrame(now)
  if not hosting() then
    for id, g in pairs(ghosts) do combat.remove(g.id) ghosts[id] = nil end
    return
  end
  local seen = {}
  for _, r in ipairs(online.remotes()) do
    if r.character == "dungeon" and r.held == 2 then
      seen[r.id] = true
      local g = ghosts[r.id]
      if not g then
        local wname = weaponNames[r.flags >> 3] or theirs.weapon
        g = { id = combat.add({ team = 0, weapon = wname, build = "medium", pos = r.pos, facing = r.facing }), name = r.name,
              offset = Vec(0, 0, 0), untilT = 0 }
        ghosts[r.id] = g
        say(r.name .. " joins the fight with a " .. wname)
      end
      -- Their hurt boxes ride their body here (the host's copy of them).
      if r.body and g.bound ~= r.body then combat.body(g.id, r.body) g.bound = r.body end
      g.pos = r.pos
      combat.place(g.id, now < g.untilT and (r.pos + g.offset) or r.pos, r.facing)
      combat.block(g.id, (r.flags & 1) == 1, GUARD_NAME[(r.flags >> 1) & 3] or "right")
      local gs = combat.started(g.id)
      if gs then
        online.strike(r.id, gs.clips, { rate = gs.rate, mirror = gs.mirror, hitAt = gs.windup + gs.active * 0.5 })
        send("sp.swing", { who = r.id, clips = gs.clips, rate = gs.rate, mirror = gs.mirror, hitAt = gs.windup + gs.active * 0.5 })
      end
    end
  end
  for id, g in pairs(ghosts) do
    if not seen[id] then
      combat.remove(g.id)
      ghosts[id] = nil
    end
  end
  history[#history + 1] = { t = now, pos = foePos }
  while #history > 1 and now - history[1].t > HISTORY_SECONDS do table.remove(history, 1) end
  local f = stateOf(foe)
  online.bot(2, { name = "Sparring partner", pos = foePos, facing = foeDir, speed = math.abs(foeStep),
                  state = (f.alive and f.state ~= "knockdown") and 0 or 1, health = math.max(0, f.health) / 160 * 255 })
end

-- Who the partner goes for: the nearest of you and your friends.
local function target(pos)
  local at, who, best = pos, me, (pos - foePos):length()
  for _, g in pairs(ghosts) do
    if g.pos and (g.pos - foePos):length() < best then at, who, best = g.pos, g.id, (g.pos - foePos):length() end
  end
  return at, who
end

-- Joined: the host's partner where the host has it; its walk from its speed.
local function showHostsPartner(now)
  local bot = nil
  for _, r in ipairs(online.remotes()) do if r.character == "dungeon.bot" then bot = r end end
  if not bot then return end
  foePos = bot.netPos
  foeDir = bot.facing
  foeYaw = math.deg(math.atan(foeDir.x, foeDir.z)) + FRONT
  foeHealth = foeHealth or bot.health / 255 * 160
  combat.place(foe, foePos, foeDir)
  if body then
    models.move(body, foePos, foeYaw)
    local want = bot.speed > 0.1 and "Walk_Loop" or "Idle_Loop"
    if not foeDown and now >= upUntil and want ~= bodyLoop then anim.play(body, want, 0.2) bodyLoop = want end
    raiseFoeGuard(now)
  end
  if foeDown and bot.state == 0 then -- the host has it up again
    foeDown, bodyLoop = false, nil
    if playFoe(GET_UP, { layer = 0, fade = 0.15 }) then upUntil = now + 1.4 else upUntil = now + 0.5 end
    say("the partner gets up")
  end
end

-- Friends' weapons in their bodies' hands (every screen).
local function friendsWeapons()
  if not online then return end
  for _, r in ipairs(online.remotes()) do
    if r.character == "dungeon" and r.held == 2 then
      local m = weaponModel(weaponNames[r.flags >> 3] or "")
      if m then online.hold(r.id, m, { grip = 0.12 }) end
    end
  end
end

-- G1013: a bruise where a blow met the partner's skin, kept as the piece and the point in that piece's own space,
-- so it stays on that spot of the arm or head whatever the partner does (combat.skinPoint each frame).
local function addBruise(piece, rest)
  if not skinHits or not body or not piece or piece < 0 or not rest then return end
  if #bruises >= BRUISES then
    local old = table.remove(bruises, 1)
    if old.decal and decal then decal.remove(old.decal) end
  end
  bruises[#bruises + 1] = { piece = piece, rest = rest }
end
local function drawBruises()
  if not body or not decal then return end
  for _, b in ipairs(bruises) do
    if b.decal then decal.remove(b.decal) b.decal = nil end
    local at = combat.skinPoint(body, b.piece, b.rest)
    if at then
      local out = Vec(at.x - foePos.x, 0, at.z - foePos.z)
      if out:length() < 0.01 then out = foeDir end
      b.decal = decal.place("splat", at, { normal = out:normalized(), size = 0.07, depth = 0.04, color = Vec(0.35, 0.06, 0.1), opacity = 0.85 })
    end
  end
end

hook.Add("NetMessage", "sparring.online", function(name, data, from)
  if type(data) ~= "table" then return end
  local now = khy.time()
  if hosting() then
    local g = ghosts[tonumber(data.by) or from]
    if not g then return end
    if name == "sp.press" then
      -- Hit history: their screen showed the partner where it stood a moment ago (the network's
      -- delay). Find that moment here and test their swing against it: their fighter stands
      -- where they stood relative to the partner then, for the length of the swing.
      local seen = fromV3(data.foe)
      local sample, bestD = nil, math.huge
      for _, h in ipairs(history) do
        local d = seen and (h.pos - seen):length() or math.huge
        if d <= bestD then sample, bestD = h, d end -- the latest of equals
      end
      if sample and bestD < 0.6 then
        g.offset = foePos - sample.pos
        if g.offset:length() > 1.5 then g.offset = g.offset:normalized() * 1.5 end
        g.untilT = now + 1.2
        khy.log(string.format("spar: online: %s's %s from %s tested against the partner %.0f ms ago (%.2f m from where it is now; %.2f m apart)",
          g.name, tostring(data.input), tostring(data.side), (now - sample.t) * 1000, g.offset:length(), ((g.pos or foePos) - sample.pos):length()))
      else
        g.offset, g.untilT = Vec(0, 0, 0), 0
      end
      local side_ = SIDE_OK[data.side] and data.side or "right"
      combat.press(g.id, data.input == "heavy" and "heavy" or "light", side_)
    elseif name == "sp.claim" and skinHits and body then
      -- G811: a friend says its blade met the partner's skin here, at the moment its screen showed (net.drawTime).
      local claim = { piece = tonumber(data.piece) or -1, rest = fromV3(data.rest), tick = tonumber(data.tick) or 0, seen = fromV3(data.seen) }
      local v = combat.skinJudge(body, claim)
      claims.n = claims.n + 1
      if v.ok then
        claims.taken = claims.taken + 1
        claims.sum = claims.sum + v.seenOff
        claims.max = math.max(claims.max, v.seenOff)
      end
      khy.log(string.format("spar: limb claim from %s: piece %d at tick %.2f (%.0f ms before now): %s, seenOff %.1f mm, skinOff %.1f mm",
        g.name, claim.piece, claim.tick, (net.time() * 60 - claim.tick) / 60 * 1000, v.ok and "taken" or ("refused, " .. v.why), v.seenOff * 1000, v.skinOff * 1000))
      if claims.n % 10 == 0 then
        khy.log(string.format("spar: limb claims %d, taken %d, seenOff average %.1f mm, largest %.1f mm", claims.n, claims.taken,
          claims.taken > 0 and claims.sum / claims.taken * 1000 or 0, claims.max * 1000))
      end
      if v.ok then
        addBruise(claim.piece, claim.rest)
        send("sp.limb", { piece = claim.piece, rest = data.rest })
      end
    elseif name == "sp.dodge" then combat.dodge(g.id)
    elseif name == "sp.feint" then combat.feint(g.id)
    end
  elseif client then
    if name == "sp.limb" then -- G811: the host took a hit on the partner's skin (yours or a friend's)
      local piece = tonumber(data.piece)
      addBruise(piece, fromV3(data.rest))
      khy.log(string.format("spar: limb hit from the host: piece %d", piece or -1))
    elseif name == "sp.hit" then
      local t, a = tonumber(data.t), tonumber(data.a)
      local e = { hitStop = tonumber(data.hitStop) or 0, outcome = tostring(data.outcome), point = fromV3(data.point) or foePos,
                  target = t == -1 and foe or (t == myId() and me or -98), attacker = a == -1 and foe or (a == myId() and me or -99),
                  attack = tostring(data.attack or ""), from = tostring(data.from or ""), zone = data.zone, damage = tonumber(data.damage) or 0,
                  wrongGuard = data.wrong, push = Vec(0, 0, 0), returned = fromV3(data.returned) or Vec(0, 0, 0), who = data.name }
      e.far = t ~= myId() and a ~= myId()
      if t == -1 then foeHealth = tonumber(data.health) elseif t == myId() then myHealth = tonumber(data.health) end
      feel(e) -- the reaction (a reel, a fall) only now: the host confirmed it
    elseif name == "sp.swing" then
      local who = tonumber(data.who)
      local opts = { rate = tonumber(data.rate) or 1, mirror = data.mirror == true, hitAt = tonumber(data.hitAt) or 0 }
      if who == -1 then
        playFoe(data.clips or {}, opts)
        audio.event("weapon.swing", { pos = foePos + Vec(0, 1.2, 0), volume = 0.6 })
      elseif who and who ~= myId() then
        online.strike(who, data.clips or {}, opts)
      end
    end
  end
end)

-- This screen's swings: pressed here (your arms move at once) and, joined, on the host.
local function press(input)
  combat.press(me, input, side)
  if client then send("sp.press", { input = input, side = side, foe = v3(foePos), by = myId() }) end
end

-- ------------------------------------------------------------------ health bars (task 196, RmlUi)
-- Over each fighter's head a small bar that follows it on screen; on the HUD your health and stamina
-- (bottom left) and the partner's health (top). The bars glide (a hit shows as the bar running down),
-- and the part just lost shows a moment longer in a lighter colour.
local hud = ui and ui.open([[
<rml>
<head>
  <style>
    body { font-family: Noto Sans; color: #eef1f6; pointer-events: none; width: 100%; height: 100%; }
    div { display: block; }
    .over { position: absolute; width: 90dp; height: 9dp; margin-left: -45dp; background-color: #0b0e16c0; border: 1dp #00000090; border-radius: 3dp; }
    .over .name { position: absolute; top: -17dp; left: -20dp; width: 130dp; text-align: center; font-size: 12dp; color: #dfe5f2; }
    .fill { position: absolute; left: 0; top: 0; height: 100%; border-radius: 2dp; }
    .lost { position: absolute; left: 0; top: 0; height: 100%; border-radius: 2dp; background-color: #f4e3a8; }
    .hp { background-color: #d8443a; }
    .mine { background-color: #4fbf6a; }
    .stam { background-color: #e6b13b; }
    #hudMe { position: absolute; left: 20dp; bottom: 20dp; width: 260dp; }
    #hudFoe { position: absolute; left: 50%; margin-left: -170dp; top: 18dp; width: 340dp; }
    .label { font-size: 13dp; color: #cfd6e6; margin-bottom: 3dp; }
    .track { position: relative; height: 12dp; background-color: #0b0e16c8; border: 1dp #2f3a5c; border-radius: 4dp; margin-bottom: 5dp; }
    .track.thin { height: 7dp; }
  </style>
</head>
<body>
  <div id="overFoe" class="over"><div class="name">Sparring partner</div><div id="overFoeLost" class="lost"></div><div id="overFoeFill" class="fill hp"></div></div>
  <div id="overMe" class="over"><div class="name">You</div><div id="overMeLost" class="lost"></div><div id="overMeFill" class="fill mine"></div></div>
  <div id="hudFoe"><div class="label" id="foeLabel">Sparring partner</div><div class="track"><div id="foeLost" class="lost"></div><div id="foeHp" class="fill hp"></div></div></div>
  <div id="hudMe"><div class="label" id="meLabel">You</div>
    <div class="track"><div id="meLost" class="lost"></div><div id="meHp" class="fill mine"></div></div>
    <div class="track thin"><div id="meStam" class="fill stam"></div></div></div>
</body>
</rml>]]) or nil
local shown = { me = 1, foe = 1, meLost = 1, foeLost = 1, meAt = 0, foeAt = 0 }
local function share(v, max) return math.max(0, math.min(1, (v or 0) / math.max(1, max or 100))) end
local function pct(x) return string.format("%.1f%%", x * 100) end
local function over(id, pos, height)
  local x, y = camera.toScreen(pos + Vec(0, height, 0))
  if x and x > -0.1 and x < 1.1 and y > -0.1 and y < 1.1 then
    ui.property(hud, id, "left", pct(x))
    ui.property(hud, id, "top", pct(y))
    ui.property(hud, id, "display", "block")
  else
    ui.property(hud, id, "display", "none")
  end
end
local function bars(m, f)
  if not hud then return end
  if ui.menuOpen() then ui.show(hud, false) return end
  ui.show(hud, true)
  local now = khy.time()
  local myHp = share(client and (myHealth or m.health) or m.health, m.maxHealth)
  local foeHp = share(client and (foeHealth or f.health) or f.health, f.maxHealth)
  -- Glide toward the value (a quick run down); the lost part waits 0.5 s, then follows slowly.
  local k = 1 - math.exp(-12 * (now - (shown.t or now)))
  shown.t = now
  if myHp < shown.me - 0.001 then shown.meAt = now + 0.5 end
  if foeHp < shown.foe - 0.001 then shown.foeAt = now + 0.5 end
  shown.me = shown.me + (myHp - shown.me) * k
  shown.foe = shown.foe + (foeHp - shown.foe) * k
  if now > shown.meAt then shown.meLost = shown.meLost + (shown.me - shown.meLost) * k * 0.35 end
  if now > shown.foeAt then shown.foeLost = shown.foeLost + (shown.foe - shown.foeLost) * k * 0.35 end
  shown.meLost, shown.foeLost = math.max(shown.meLost, shown.me), math.max(shown.foeLost, shown.foe)
  for _, b in ipairs({ { "meHp", shown.me }, { "meLost", shown.meLost }, { "overMeFill", shown.me }, { "overMeLost", shown.meLost },
                       { "foeHp", shown.foe }, { "foeLost", shown.foeLost }, { "overFoeFill", shown.foe }, { "overFoeLost", shown.foeLost },
                       { "meStam", share(m.stamina, m.maxStamina) } }) do
    ui.property(hud, b[1], "width", pct(b[2]))
  end
  ui.text(hud, "meLabel", string.format("You  %.0f / %.0f%s", client and (myHealth or m.health) or m.health, m.maxHealth,
    m.state ~= "idle" and ("  ·  " .. m.state) or ""))
  ui.text(hud, "foeLabel", string.format("Sparring partner  %.0f / %.0f%s", client and (foeHealth or f.health) or f.health, f.maxHealth,
    foeDown and "  ·  down" or ""))
  -- Over the heads: the partner's head is where its body is (a fallen one: low), yours over you.
  local headY = 2.05
  if useRagdoll and body then
    local r = ragdoll.info(body)
    if r.physical and (r.state == "limp" or r.state == "rising") then headY = 0.6 + 1.45 * (r.rise or 0) end
  end
  over("overFoe", foePos, headY)
  over("overMe", player.position(), 2.05)
end

-- ------------------------------------------------------------------ every frame
local downFor, myDownFor = 0, 0
local wristBad = {} -- frames each fighter's blade stood too far off its hand (R11)
local gripBad = {}  -- frames each fighter's sword was drawn away from its fist (R11)
local botAt = nil -- SPAR_BOT=1: the next swing
local loopAt, round = nil, 1 -- SPAR=auto: when the next round starts once both scripts have run out
hook.Add("Think", "sparring.frame", function(dt)
  if not started then begin() end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  -- SPAR_TRACE=1: a heartbeat every 2 s that says whether this hook still runs, with what dt, and what the fight waits for
  -- (the PC run of 2026-11-25 went quiet at 34 s while frames kept drawing: paused, or a wait that never ends?).
  if trace and now >= (beatAt or 0) then
    beatAt = now + 2.0
    local mi, fi = stateOf(me), stateOf(foe)
    khy.log(string.format("spar: beat t %.1f dt %.3f me %s foe %s foeDown %s upIn %.1f script %d/%d foeScript %d/%d", t, dt, tostring(mi.state), tostring(fi.state),
      tostring(foeDown), math.max(0, upUntil - now), scriptAt, #SCRIPT, foeAt, #FOE_SCRIPT))
  end
  local pos, facing = player.position(), player.facing()
  combat.place(me, pos, facing)
  -- Task 196b: in the spar crouch (C / B) is the dodge, not the crouch toggle: you stay on your feet
  -- (a low roof still crouches or crawls you by itself; a partner leaning over you never does).
  player.crouch(false)

  -- Your side: item before/after or 1-4.
  for i, s in ipairs(SIDES) do if controls.pressed("item." .. i) then side = s end end
  if controls.pressed("item.next") or controls.pressed("item.prev") then
    local k = 1
    for i, s in ipairs(SIDES) do if s == side then k = i end end
    k = controls.pressed("item.next") and k % #SIDES + 1 or (k + #SIDES - 2) % #SIDES + 1
    side = SIDES[k]
  end
  local guardSide = (side == "thrust") and "top" or (side == "left" and "left" or (side == "right" and "right" or "top"))

  if auto then
    -- Close in to sword reach and keep facing the partner (a slow step turns him round).
    local to = Vec(foePos.x - pos.x, 0, foePos.z - pos.z)
    local d = to:length()
    local m = stateOf(me)
    if d > spacing(mine.weapon) + 0.1 and m.state == "idle" then
      player.steer(to * (1 / d), { slow = true })
    elseif d > 0.01 and facing:dot(to * (1 / d)) < 0.94 and m.state == "idle" then
      player.steer(to * (0.15 / d))
    else
      player.steer(nil)
    end
    local s = SCRIPT[scriptAt]
    while s and t >= s[1] do
      local what = s[2]
      if what == "light" or what == "heavy" then side = s[3] or side combat.press(me, what, side)
      elseif what == "feint" then say(combat.feint(me) and "you feint" or "too late to feint")
      elseif what == "guard" then if s[3] then combat.block(me, true, s[3]) else combat.block(me, false) end
      elseif what == "parry" then parryArmed = true
      elseif what == "dodge" then combat.dodge(me)
      elseif what == "knockdown" then finisherFall(pos) end
      scriptAt = scriptAt + 1
      s = SCRIPT[scriptAt]
    end
    -- Both scripts run out at about 17 s (the 2026-11-26 trace: both counters one past their end, both fighters idle
    -- from then on): once they have, and the partner is up, a breath later the fight starts over from the top.
    if scriptAt > #SCRIPT and foeAt > #FOE_SCRIPT and not foeDown and now >= upUntil then
      loopAt = loopAt or (now + 4.0)
      if now >= loopAt then
        round, loopAt = round + 1, nil
        scriptAt, foeAt, parryArmed, t0 = 1, 1, false, now
        combat.block(me, false)
        say("round " .. round)
        khy.log("spar: round " .. round)
      end
    end
    -- The parry: up the moment the partner's blow is about to land.
    if parryArmed then
      local f = stateOf(foe)
      if f.state == "windup" and f.windupLeft < 0.08 then
        local land = f.from == "right" and "left" or (f.from == "left" and "right" or "top")
        combat.block(me, true, land)
        parryArmed = false
        say("you raise the guard to the " .. land .. " just in time")
      end
    end
  else
    -- SPAR_BOT=1 (joined): close in and swing by yourself.
    if client and opt("spar_bot") == "1" then
      local to = Vec(foePos.x - pos.x, 0, foePos.z - pos.z)
      local d = to:length()
      if d > spacing(mine.weapon) + 0.1 then player.steer(to * (1 / d), { slow = true })
      elseif d > 0.01 and facing:dot(to * (1 / d)) < 0.94 then player.steer(to * (0.15 / d))
      else player.steer(nil) end
      botAt = botAt or now + 2
      if now >= botAt and d < spacing(mine.weapon) + 0.6 then
        botAt = now + 1.6
        side = SIDES[(math.floor(now) % 3) + 1]
        press("light")
      end
    end
    if controls.pressed("fire") then press("light") end
    if controls.pressed("use") then press("heavy") end
    if controls.pressed("interact") and combat.feint(me) then
      player.endStrike()
      say("you feint")
      if client then send("sp.feint", { by = myId() }) end
    end
    if controls.pressed("crouch") and combat.dodge(me) and client then send("sp.dodge", { by = myId() }) end
    combat.block(me, input.held("aim"), guardSide)
  end

  -- What you hold and how you guard, for the others (task 181): a weapon, guard up, its side.
  if online then
    local m0 = stateOf(me)
    online.setHeld(2, (m0.blocking and 1 or 0) | ((GUARD_NUM[guardSide] or 1) << 1) | (weaponIndex(mine.weapon) << 3))
    friendsWeapons()
  end
  -- (Hit stop: combat.step holds both fighters for the length of the blow by itself.)
  if client then
    showHostsPartner(now)
  else
    hostFrame(now)
    local tpos, tid = target(pos)
    partner(dt, now, tpos, tid)
    -- G811: the partner's pose at every tick of the shared clock, for the friends' claims.
    if skinHits and body and hosting() then combat.skinRecord(body, net.time() * 60) end
  end
  ring(pos)
  -- R11 (Kees, b64 film): a hand on its sword never lets it go. A blade more than a wrist's turn (55 degrees, 3 degrees of give) off
  -- the line of the hand it is in, for 4 frames, fails the run; the log says who and how far.
  for _, who in ipairs({ { me, "you" }, { foe, "the partner" } }) do
    local info = who[1] and combat.info(who[1])
    if info and (info.wristTurn or 0) > 58 then
      wristBad[who[2]] = (wristBad[who[2]] or 0) + 1
      if wristBad[who[2]] == 4 then error(string.format("R11: %s's sword is %.0f degrees off its hand (a wrist turns 55)", who[2], info.wristTurn)) end
    end
    -- R11 too: the sword is drawn where the fist is drawn, never a frame behind it (a fast swing trailed 21 cm before b66).
    if info and (info.gripGap or 0) > 0.03 then
      gripBad[who[2]] = (gripBad[who[2]] or 0) + 1
      if gripBad[who[2]] == 4 then error(string.format("R11: %s's sword is drawn %.0f cm from its fist", who[2], info.gripGap * 100)) end
    end
  end
  -- (At most a tenth of a second: a load's long first frame is not a blow's length.)
  for _, e in ipairs(combat.step(math.min(dt, 0.1))) do
    e.far = e.attacker ~= me and e.target ~= me
    e.who = nameOf(e.attacker)
    feel(e)
    -- G1013: your own blow on the partner's skin (joined screens' blows come as claims, sp.claim).
    if skinHits and e.onSkin and e.target == foe and e.attacker == me and not client then
      addBruise(e.piece, e.rest)
      khy.log(string.format("spar: skin hit: your %s on the partner's piece %d", e.attack, e.piece))
      if hosting() then send("sp.limb", { piece = e.piece, rest = v3(e.rest) }) end
    end
    if hosting() then -- every hit is the host's to tell
      send("sp.hit", { a = whoOf(e.attacker), t = whoOf(e.target), outcome = e.outcome, damage = e.damage, point = v3(e.point), zone = e.zone,
                       from = e.from, attack = e.attack, hitStop = e.hitStop, health = stateOf(e.target).health, wrong = e.wrongGuard,
                       returned = v3(e.returned), name = nameOf(e.attacker) or "the host" })
    end
  end

  -- Task 196: your weapon's striking side leads your swing too (and stops at the skin of what it hits).
  if player.holdAdjust then player.holdAdjust(combat.heldAdjust(me)) end

  local s = combat.started(me)
  if s then claimedSwing = false end
  -- G811: joined, this screen's blade on the partner as this screen shows it: claimed once a swing, at the moment the
  -- partner is drawn at (net.drawTime), and judged by the host.
  if skinHits and client and body and not claimedSwing then
    local t = combat.skinTouch(me, body)
    if t then
      claimedSwing = true
      local tick = net.drawTime() * 60
      send("sp.claim", { piece = t.piece, rest = v3(t.rest), tick = tick, seen = v3(t.point), by = myId() })
      khy.log(string.format("spar: limb claim: piece %d at tick %.2f, seen at %.3f %.3f %.3f", t.piece, tick, t.point.x, t.point.y, t.point.z))
    end
  end
  if s then
    local played = player.strike(s.clips, { rate = s.rate, mirror = s.mirror, hitAt = s.windup + s.active * 0.5 })
    if hosting() then send("sp.swing", { who = myId(), clips = s.clips, rate = s.rate, mirror = s.mirror, hitAt = s.windup + s.active * 0.5 }) end
    local sound = audio.event("weapon.swing", { pos = pos + Vec(0, 1.2, 0), volume = 0.7, intensity = s.input == "heavy" and 1 or 0.4 })
    if not sound then audio.event("cloth.rustle", { pos = pos, volume = 0.4 }) end
    say(string.format("you %s (%s, step %d) from %s%s", s.move, s.input, s.step, s.from, played and "" or " (no clip for it)"))
  end
  if combat.shot(me) then
    audio.event("bow.shot", { pos = pos + Vec(0, 1.4, 0), volume = 0.8 })
    say(string.format("arrow away at %.0f m/s", combat.shot(me)))
  end
  local fs = not client and combat.started(foe)
  if fs then
    if hosting() then send("sp.swing", { who = -1, clips = fs.clips, rate = fs.rate, mirror = fs.mirror, hitAt = fs.windup + fs.active * 0.5 }) end
    playFoe(fs.clips, { rate = fs.rate, mirror = fs.mirror, hitAt = fs.windup + fs.active * 0.5 })
    audio.event("weapon.swing", { pos = foePos + Vec(0, 1.2, 0), volume = 0.6, intensity = fs.input == "heavy" and 1 or 0.4 })
    say(string.format("partner %s (%s) from %s", fs.move, fs.input, fs.from))
  end

  -- Down or out: up again. A knockdown ends by itself (combat's knockdownTime); a defeat after a breath.
  local f = stateOf(foe)
  if client then
    -- (the host gets it up; showHostsPartner follows)
  elseif not f.alive and not useRagdoll then
    downFor = downFor + dt
    if downFor > 2.5 then
      downFor = 0
      combat.reset(foe)
      f = stateOf(foe)
    end
  else
    downFor = 0
  end
  if useRagdoll and body and not client then
    -- Task 196: the ragdoll lies, then gets up by itself (procedural: from where it lies, through a
    -- crouch, muscles coming back); the clip under it is what it rises into.
    local r = ragdoll.info(body)
    -- Task 196b: a fall that no hit said (it leaned too far, its legs gave) still goes in the log.
    if r.falls > foeFallsSaid then
      if r.state == "limp" then say("the partner: fall (" .. tostring(r.fallCause) .. ")") end
      foeFallsSaid = r.falls
    end
    if r.state ~= foeRag then
      if r.state == "limp" then
        foeDown, bodyLoop = true, nil
      elseif r.state == "rising" then
        if hasClip("Crouch_Idle_Loop") then anim.play(body, "Crouch_Idle_Loop", 0.3) end
        say("the partner gets up " .. (r.faceUp and "face up" or "face down"))
      elseif r.state == "settling" or r.state == "animated" then
        if foeRag == "rising" or foeRag == "limp" then
          anim.play(body, "Idle_Loop", 0.3)
          bodyLoop = "Idle_Loop"
          upUntil = now + 0.3
          -- Combat had it down; now the body stands, it fights again.
          if not f.alive then combat.reset(foe) elseif f.state == "knockdown" then combat.getUp(foe) end
          f = stateOf(foe)
        end
        foeDown = false
      end
      foeRag = r.state
    end
    if r.state == "rising" and r.rise > 0.6 and bodyLoop ~= "Idle_Loop" then anim.play(body, "Idle_Loop", 0.4) bodyLoop = "Idle_Loop" end
    if foeDown and not r.physical then foeDown = false end
  elseif not client and foeDown and f.alive and f.state ~= "knockdown" then
    foeDown, bodyLoop = false, nil
    if playFoe(GET_UP, { layer = 0, fade = 0.15 }) then
      upUntil = now + 1.4
    else
      -- UAL 1 has no get-up clip: up through a crouch, not in one frame from lying to standing.
      if body and hasClip("Crouch_Idle_Loop") then anim.play(body, "Crouch_Idle_Loop", 0.35) end
      upUntil = now + 0.5
    end
    say("the partner gets up")
  end
  -- You too: up from a knockdown after a breath, a new round after a defeat (or press reset).
  local mine_ = stateOf(me)
  if client then
    -- joined: the host's numbers are yours (below)
  elseif not mine_.alive or mine_.state == "knockdown" then
    myDownFor = myDownFor + dt
    if myDownFor > 2.0 or (not mine_.alive and controls.pressed("reset")) then
      myDownFor = 0
      if mine_.alive then combat.getUp(me) say("you get up") else combat.reset(me) say("a new round") end
    end
  else
    myDownFor = 0
  end

  -- The help bar (task 196, Kees: it took 90% of the screen): the buttons and the last thing that
  -- happened; the health and stamina are bars of their own (below).
  local m = stateOf(me)
  controls.prompts({ { "fire", "light" }, { "use", "heavy" }, { "aim", "guard " .. guardSide }, { "interact", "feint" },
                     { "crouch", "dodge" }, { "item.next", "side: " .. side } })
  controls.note(log[#log] or "")
  bars(m, f)
  if skinHits then drawBruises() end
end)
