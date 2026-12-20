-- luacheck: read globals cb
-- zz_vn1212.lua: KHY_OPTION_PROOF=vnbugs, the proof run of the bugs in Kees's 10 Dec voice notes (TASKS VN-1212), off
-- otherwise. Run it 70 s on the Ring, no rival, white and purple as player 1's colours:
--   KHY_OPTION_PROOF=vnbugs KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 KHY_OPTION_TEAM_COLOURS=White,Purple
-- A "zzvn:" log line for each step; pictures at the times in brackets (s after the match starts):
--    2 s  in front of your base: its sign is a warehouse icon and "White base", no part counts (G588)   [3-5]
--    6 s  a pistol in hand: "LT aim" one row above "RT shoot", neither under the other (G590)           [7-9]
--   10 s  a C4 used: the detonator in hand, the corner says "RT detonate", no "0" count (G579)          [11-14]
--   15 s  a grenade offered while the C4 is out: refused, "SET OFF YOUR C4 FIRST" (G579)                [15-17]
--   18 s  two C4 2 m apart, a grenade blast on the first: both go ("set off by a blast" logged) (G579)
--   24 s  a C4 shot: it goes at once ("shot ... charge" logged) (G579)
--   30 s  a buddy sent for the crate you look at: it walks over and lifts it ("sent ... for the crate", then
--         "zzvn: buddy holds the crate") (G560)                                                        [30-45]
--   48 s  the buddy card's portrait: the team's white, not black (G586)                                 [48-50]
--   52 s  a pistol in hand, then a new match (cb.restart): "items: new match 1: slots and hands empty", the hands
--         empty in the new match (G585)                                                                 [55-58]
-- KHY_OPTION_PROOF=vnui (G591, G557, G558, G595, G559, G589, G584, G592, G571), 55 s, Ring with the rival:
--   KHY_OPTION_PROOF=vnui KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=1
--    2 s  the rival parked 6 m ahead: a skull over its head (you look at it), no "Blue rival" box (G591)     [3-7]
--         the D-pad hint under the minimap: a column of four icons with their keys (keyboard, G592)    [any time]
--    8 s  the emote ring (DANCE, TAUNT, HELP!, GO GO GO, WAIT, THANKS); 9.5 s DANCE: "Watch this!" in a bubble
--         over you (G557)                                                                                [8-12]
--   13 s  a headshot on the rival: the X turns gold with a small skull over it (G595); its cuss bubble, if one
--         comes (one hit in three), small and over its head (G571)                                       [13-15]
--   24 s  the buddy (landed ~20 s) told to follow: its card's circle shows a walk icon, no words (G559); what it
--         says is a bubble with a tail over it (G558)                                                    [20-28]
--   34 s  an enemy buddy slapped out by you; 38 s the scoreboard: you 1 kill (G589)                      [38-42]
--   43 s  match over: your team in a ring in the centre cheering, the camera on them (G584)             [44-52]
-- KHY_OPTION_PROOF=vnitems (G580, G582, G583, G578, G556, G577, G572), 75 s, Ring, no rival:
--   KHY_OPTION_PROOF=vnitems KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0
--    2 s  "explosion power x2.00"; a buddy summoned
--    4 s  a pistol 1 m to your right, an smg 1.8 m ahead: the Take prompt on the smg (G582)                  [5-6]
--   12 s  both blink, at 14 s they go: "items: a dropped ... went after 10 s" (G583)                      [12-15]
--   16 s  the buddy sent to attack bare-handed walks to a sledgehammer 3 m off and takes it (G578)        [16-23]
--   24 s  a follow order, you 8 m ahead: at 31 s it stands about 2 m behind you (G556)                    [27-31]
--   32 s  you knocked out: you come down by parachute in front of your gate (G577)                         [32-37]
--   40 s  an enemy buddy; 50 s every buddy out; 58 s theirs parachutes back (8 s, ally.TEAM_BACK_S), lands ~66 s
--         (26 m at 3.5 m/s); 72 s yours 0, theirs 1 (G572; BUILD 92cc6a0dd counted at 62 s, mid-air)          [58-72]
-- KHY_OPTION_PROOF=vnfight (G567, G570, G573, G574, G568, G564, G575), 50 s, Ring with the rival:
--   KHY_OPTION_PROOF=vnfight KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=1
--    3 s  the rival parked 2 m ahead; a full charged slap on its body: "rival: stagger" (not knocked down)   [4-6]
--    8 s  five quick slaps on its face 0.3 s apart, a side view on the rival: the 5th drops it ("rival: knocked
--         down")                                                                                            [8-13]
--   16 s  a shotgun's shot (knock 9) on it: no knock-down                                                   [16-18]
--   20 s  player 2's charge (proof: p1's own charge held 2 s) broken by two quick slaps ("charge broken")
--   22 s  an enemy buddy dropped in by parachute; 33 s slapped out: "ally: ... is out", then "poofs" well under 3 s,
--         never standing first                                                                          [33-37]
--   38 s  a gold crate in front slapped at 40 s: still there ("gold crate whole")
--   42 s  you pick a crate up: "sprint blocked true"; 46 s put down: false. Stamina: hold sprint by hand to see the bar
--         empty in about 4.5 s (the yellow bar under health turns orange) [any time]
-- KHY_OPTION_PROOF=vnworld (G565, G552, G553, G554, G555), 42 s, Ring, no rival:
--   KHY_OPTION_PROOF=vnworld KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0
--   (G562/G563, the lobby board's top view and the buddies walking out, are seen in the lobby itself; G593 posts and
--   G594 no side wall: walk the Ring's streets and off its sides by hand)
--    0 s  log: "crates: ... spots" seeded per map, each on a concrete pad (G565); "props: N from the base scene" (G552)
--    2 s  a camera look from above your yard: the boxes, pallets, racks and tower as before, now from levels/base (G552)
--                                                                                                           [3-6]
--    8 s  boxing gloves on: a glove on each hand; the items ring's first entry says GLOVES (G553)          [9-11]
--   12 s  the meteor hammer whirled 3 s: the right arm turns a wheel at your side, the ball on the chain goes
--         round with it, then the lash forward (G554)                                                     [12-16]
--   18 s  the morning star whirled 2 s: the same wheel at the side, then the smash (G554)                 [18-21]
--   30 s  TAKE CONTROL on your buddy (summoned at 8 s): you stand where it stood, facing its way; it stands where
--         you were ("ally: p1 took over ...") (G555)                                                     [29-33]
-- KHY_OPTION_PROOF=bases8 (G506), 40 s, the Ring with 8 bases, no rival:
--   KHY_OPTION_PROOF=bases8 KHY_OPTION_LEVEL=ring KHY_OPTION_BASES=8 KHY_OPTION_RIVAL=0
--    0 s  log: "arena: <team> base turned -45.0 degrees off square ..." for orange, purple, pink, teal; a frame line for
--         all 8; "town.lua: N houses left out for the diagonal bases' streets"
--    1 s  overview from high over the middle: 8 bases round the town, every gate to the middle, 4 diagonal streets [2-7]
--   10 s  you at the orange base's gate (45 degrees off square), facing in; its door opens (12 s), its garage (14 s)
--                                                                                                         [10-16]
--   16 s  you walk (player.stand, a real walk) from outside the gate in through the door to the pad [16-24]; a line
--         each second; "rival path gate -> pad: N corners" (nav.path in the turned base). 24 s at the pad facing the
--         warehouse [24-30]; with KHY_OPTION_RIVAL=1 the rival is let loose at the orange gate then (film it walk)
--   32 s  the HUD: 8 base badges across the top, each 0%                                                  [32-36]
-- KHY_OPTION_PROOF=g603 (G603 night darker than day), 20 s, Ring, no rival:
--   KHY_OPTION_PROOF=g603 KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0
--    2 s  a fixed look over your yard and the street, always day                                         [3-5]
--    6 s  always night, lamps at the new default (daynight.LAMP_SCALE 0.3): darker than the day, pools of light [7-9]
--   10 s  night, the old look (LAMP_SCALE 1)                                                              [11-13]
--   14 s  night, lamps off (LAMP_SCALE 0)                                                                 [15-17]
-- KHY_OPTION_PROOF=g538 (G538 aim with LT), 40 s, Ring, no rival:
--   KHY_OPTION_PROOF=g538 KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0
--    2 s  side view; a pistol, LT held, the aim 90 degrees to your right: the body turns to the aim, the head on it,
--         the gun raised on it (G538 face + head + gun)                                                    [3-8]
--   10 s  LT let go: the head comes back to the walk ("aim off")                                         [10-12]
--   13 s  a grenade, no LT: one throw lands about 4.5 m ahead (the blast line gives where; no charge)          [13-18]
--   20 s  a grenade, LT held at a spot 10 m to the right: the aimed arc shows [20-23], the throw lands on it [23-28]
--   30 s  a crate in your arms, LT held at a spot 8 m ahead: the arc shows [30-33], thrown on it [33-38]
-- KHY_OPTION_PROOF=g517 (row 22: up to 4 players on one screen, G517 local players), 20 s, Ring, no rival:
--   KHY_OPTION_PROOF=g517 KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 KHY_OPTION_COOP=4
--    0 s  log: "versus: player 2/3/4 joined (input player -1): split screen, ..." and "rules: player N joined the ..."
--         (players 2 and 4 the other team, 3 player 1's); 4 views, a quarter each
--    3 s  the four stand round one spot facing it: each view shows the other three; every view has its own minimap
--         (top right of the view), health bottom left, item bar bottom middle                                 [3-6]
--    6 s  a jump charge bar under each view's crosshair (60%)                                                 [6-9]
--   10 s  each player hits the next: a hit marker in the hitter's view, the damage arc and red edge in the one hit's
--         view (2 and 4 a headshot skull)                                                                     [10-13]
--   every 2 s  "zzvn: g517 ..." one line a player: team, view x y w h, where they are
-- The lobby join (pad: press A, Kees asked for it in the proof): no KHY_OPTION_COOP, a second pad plugged in, the game
-- started without KHY_OPTION_LEVEL so the lobby opens; press A on the second pad: toast "Player 2 joined", the room shows
-- them; Start: 2 views side by side, "versus: player 2 joined (input player 1): split screen, the other team".
-- Hands-free: KHY_LOBBY_JOIN=1 with a pad plugged in runs the same Lobby::join as the press.
-- KHY_OPTION_PROOF=stride (Kees 12 Dec: "the animation does not match the motion ... the running and sprinting"), 40 s,
-- Ring, no rival, KHY_ANIM_STATS=1 (the body measures foot slide only then):
--   KHY_ANIM_STATS=1 KHY_OPTION_PROOF=stride KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0          (after, round 8: a landing
--         foot's hold starts at the weight its glide needs, footLock.lockInGlide 0.1 in scripts/editor_procedural.json)
--   KHY_LOCKIN_GLIDE=0 KHY_ANIM_STATS=1 KHY_OPTION_PROOF=stride KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0  (before)
--   KHY_OPTION_STRIDE_CAM=feet: the side view close at foot height (2.2 m off, 0.35 m up) for a film of the feet
--   KHY_OPTION_RUN_RATE=0.62: the jog played slow enough that its full strides cover the 3.6 m/s run (no steps shortened):
--         the legs at the body's pace, for a look next to the shipped 1.0 (the clip's cadence, steps shortened)
--   Kees 12 Dec "Faster run and sprint": CB runs 5 and sprints 8 m/s now (ChaosPlayer.h); the before is
--         KHY_OPTION_RUN_SPEED=3.6 KHY_OPTION_SPRINT_SPEED=6.2 (same command, KHY_OPTION_STRIDE_CAM=feet for both films)
--    2 s  log: "zzvn: stride: walk/jog/sprint clips cover a/b/c m/s, blended at 1.6/5.0/8.0, run rate at least r"
--    4 s  side view following you: walk out from your gate 4 s and back 4 s [4-12], then run [12-20], then sprint
--         [20-28]; each leg's straight part (0.8 s to 3.8 s in) logs "zzvn: stride <gait> leg n: x.xx cm a plant over
--         k plants (m/s y)" from player.footSlide; a buddy summoned at 2 s jogs about (its rate in the "stride:" lines)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
local proofMode = khy.option and khy.option("proof")
-- KHY_OPTION_PROOF=g581 (Kees 10 Dec: "running while holding a C4 is very janky ... the regular running animation and
-- the C4 in his hand"), Ring, no rival, 20 s: 3 s a C4 in your hand; side view following you [4-16]: run 4 s, sprint
-- 4 s, run back 4 s. Before: KHY_OPTION_ARM_SWING=0 (held up still in front, as before); after: none (items.json
-- arm_swing: the run's own arm swing, the C4 in the hand). Logs "zzvn: g581 ..." with what is held each leg.
--   KHY_OPTION_PROOF=g581 KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 [KHY_OPTION_ARM_SWING=0]
if proofMode == "g581" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, gave, leg, dir, side, camHeld = nil, false, 0, nil, nil, false
  hook.Add("Think", "cb.proof.g581", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.equip) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    if not gave and t > 3 then
      gave = true
      s.equip(me, "c4")
      local f = me.facing()
      dir = Vec(f.x, 0, f.z):normalized()
      -- open ground (BUILD 12 Dec: the spawn spot faced a wall, the run never showed): 3 m out of your base's gate,
      -- running on out into the arena, as the stride proof does
      local b = s.bases and s.bases[me.team]
      if b and b.gate and b.gate.pos and b.gate.out then
        dir = Vec(b.gate.out.x, 0, b.gate.out.z):normalized()
        me.teleport(b.gate.pos + dir * 3, dir)
        say("g581: out of the gate on open ground, running out %.2f %.2f", dir.x, dir.z)
      else
        say("g581: no base gate found: runs from the spawn spot")
      end
      -- G581 r6 (BUILD f6cf67b52 with art: "the right hand stays at the hip with no C4", a and b alike): Vec(dir.z, 0,
      -- -dir.x) is your LEFT (the body's right is cross(facing, up) = (-dir.z, 0, dir.x)), so the camera filmed the
      -- left side and the body hid the C4 hand. Now really on the right, the C4 hand's side.
      side = Vec(-dir.z, 0, dir.x)
      say("g581: C4 in hand (arm swing %s)", khy.option("arm_swing") == "0" and "off: held up still" or "on: the run's own")
    end
    if not gave or t < 4 then return end
    local n = math.floor((t - 4) / 4) + 1
    if n ~= leg then
      leg = n
      if n == 1 then player.steer(dir); say("g581: run")
      elseif n == 2 then player.steer(dir, { fast = true }); say("g581: sprint")
      elseif n == 3 then player.steer(dir * -1); say("g581: run back")
      elseif n == 4 then player.steer(nil); say("g581 done") end
    end
    -- the side view, close on the hand (BUILD 12 Dec: the film had the default camera, the fingers and the swing not
    -- seen): 2.4 m off your right, the lens at hand height on the C4 hand, from the C4 on to the end of the legs; the
    -- first hold logs whether the engine took it
    if n <= 3 then
      local at = me.pos()
      local ok, err = false, "no camera.hold"
      if camera and camera.hold then ok, err = pcall(camera.hold, at + side * 2.4 + Vec(0, 1.15, 0), at + Vec(0, 1.0, 0), { blend = 0 }) end
      if not camHeld then
        camHeld = true
        say("g581: side camera %s", ok and "held (2.4 m off the side, hand height)" or ("NOT held: " .. tostring(err)))
      end
    elseif n == 4 and camera and camera.release then
      pcall(camera.release)
    end
  end)
  print("zz_vn1212.lua: G581 proof (C4 run)")
  return
end
if proofMode == "stride" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, from, out, side, legStart, legAt, legPos = nil, nil, nil, nil, nil, nil, nil
  local told, finished = false, false
  local worstSeen, lastPos = nil, nil
  local GAITS = { { "walk", { slow = true } }, { "run", nil }, { "sprint", { fast = true } } }
  -- before: KHY_OPTION_RUN_RATE=0.8 KHY_OPTION_STRIDE_NATURAL=0 (as the game was); after: neither (tune stride)
  local feetCam = khy.option("stride_cam") == "feet"
  if feetCam then say("stride: close side view at foot height (KHY_OPTION_STRIDE_CAM=feet)") end
  local rr = tonumber(khy.option("run_rate") or "")
  if rr and player.strideFeel then player.strideFeel({ runRateMin = rr }) end
  hook.Add("Think", "cb.proof.stride", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    local b = s and s.bases and me and s.bases[me.team]
    if not (me and me.playing() and b and b.gate and player.steer) or s.inSetup then return end
    local now = khy.time()
    if not t0 then
      t0 = now
      out = Vec(b.gate.out.x, 0, b.gate.out.z):normalized()
      side = Vec(-out.z, 0, out.x)
      from = b.gate.pos + out * 3
      me.teleport(from, out)
      if s.summon then s.summon(me.team, "ally") end
    end
    local t = now - t0
    -- (BUILD round 5: the worst plant, 39 cm, the same in every run) when the worst plant so far grows: when, which leg
    -- and gait, how far into the leg (under 0.8 s: the start or the turn back), and how fast the body went
    if player.footSlide then
      local _, _, worst = player.footSlide()
      if worst and worst > (worstSeen or 0) + 0.5 then
        worstSeen = worst
        local lg = t >= 4 and math.floor((t - 4) / 4) + 1 or 0
        local into = t >= 4 and (t - 4) - (lg - 1) * 4 or t
        local v = (me.pos() - (lastPos or me.pos())):length() / math.max(1e-3, khy.dt and khy.dt() or 1 / 60)
        say("stride worst plant now %.1f cm at %.2f s: leg %d (%s), %.2f s into it%s, %.1f m/s", worst, t, lg,
          lg >= 1 and lg <= 6 and GAITS[math.floor((lg - 1) / 2) + 1][1] or "standing", into,
          lg >= 1 and into < 0.8 and (lg % 2 == 0 and ": the turn back" or ": the start") or "", v)
      end
    end
    lastPos = me.pos()
    if t > 2 and not told then
      told = true
      local f = player.strideFeel and player.strideFeel() or {}
      say("stride: walk/jog/sprint clips cover %.2f/%.2f/%.2f m/s, blended at %.1f/%.1f/%.1f, run rate at least %.2f, natural pace %s",
        f.walk or -1, f.jog or -1, f.sprint or -1, f.walkAt or -1, f.jogAt or -1, f.sprintAt or -1, f.runRateMin or -1,
        tostring(f.natural))
      if not player.footSlide or select(1, player.footSlide()) == nil then say("stride: no player.footSlide (old build)") end
    end
    -- the legs: 3 gaits x (out 4 s, back 4 s) from 4 s
    local leg = t >= 4 and math.floor((t - 4) / 4) + 1 or 0
    if leg >= 1 and leg <= 6 then
      local g = GAITS[math.floor((leg - 1) / 2) + 1]
      local dir = (leg % 2 == 1) and out or out * -1
      -- the leg back ends at the start, 3 m out of the gate: only that far must be free (upTo), not the guard's 8 m that
      -- reach the base's wall (BUILD 322e12fe7: exit 3, "walks into a wall"); the legs out run on open ground
      local o = {}
      for k, v in pairs(g[2] or {}) do o[k] = v end
      if leg % 2 == 0 then o.upTo = math.max(0, (me.pos() - from):dot(out)) end
      player.steer(dir, o)
      local into = (t - 4) - (leg - 1) * 4
      if into >= 0.8 and legStart ~= leg and player.footSlide then
        local steps, _, _, total = player.footSlide()
        legStart, legAt, legPos = leg, { steps = steps or 0, total = total or 0, t = now }, me.pos()
      elseif into >= 3.8 and legStart == leg and legAt and player.footSlide then
        local steps, _, worst, total = player.footSlide()
        local n = (steps or 0) - legAt.steps
        local moved = (Vec(me.pos().x, 0, me.pos().z) - Vec(legPos.x, 0, legPos.z)):length() / math.max(0.01, now - legAt.t)
        say("stride %s leg %d: %.2f cm a plant over %d plants (%.2f m/s; worst so far %.1f cm)", g[1], leg,
          n > 0 and ((total or 0) - legAt.total) / n or -1, n, moved, worst or -1)
        legStart = -leg
      end
      -- the side view, following
      local at = me.pos()
      -- KHY_OPTION_STRIDE_CAM=feet: a close side view at foot height (2.2 m off, the lens 0.35 m up, on the feet)
      if feetCam then
        if camera and camera.hold then pcall(camera.hold, at + side * 2.2 + Vec(0, 0.35, 0), at + Vec(0, 0.25, 0), { blend = 0 }) end
      elseif camera and camera.hold then pcall(camera.hold, at + side * 5 + Vec(0, 1.2, 0), at + Vec(0, 0.9, 0), { blend = 0 }) end
    elseif leg > 6 and not finished then
      finished = true
      player.steer(nil)
      if camera and camera.release then pcall(camera.release) end
      say("stride done")
    end
  end)
  print("zz_vn1212.lua: stride proof (KHY_ANIM_STATS=1 KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 [KHY_OPTION_RUN_RATE=0.8])")
  return
end
if proofMode == "g517" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step, nextLine, hits = nil, 0, 0, 0
  hook.Add("Think", "cb.proof.g517", function()
    local s = shared.cb
    local P = s and s.people
    local me = P and P.p1
    if not (me and me.playing() and s.view and s.count) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    if now >= nextLine then
      nextLine = now + 2
      say("g517 t=%.0f s: %d on this screen (players.count %s)", t, s.count(), tostring(players and players.count and players.count()))
      for i = 1, 4 do
        local q = P["p" .. i]
        if q and q.playing() then
          local x, y, w, h = s.view(i)
          local at = q.pos()
          say("g517   p%d %s team, view %.2f %.2f %.2f %.2f, HUD scale %.2f, at %.1f %.1f, same team as p1 %s", i, tostring(q.team),
            x, y, w, h, s.viewScale and s.viewScale(i) or -1, at.x, at.z, tostring(cbplayers and cbplayers.sameTeam and cbplayers.sameTeam(i)))
        end
      end
    end
    if step == 0 and t > 3 then
      local mid = me.pos()
      local f = me.facing() or Vec(0, 0, -1)
      mid = mid + Vec(f.x, 0, f.z):normalized() * 3
      for i = 1, 4 do
        local q = P["p" .. i]
        if q and q.playing() then
          local a = (i - 1) * math.pi / 2
          local spot = mid + Vec(math.cos(a), 0, math.sin(a)) * 3
          q.teleport(spot, Vec(-math.cos(a), 0, -math.sin(a)))
        end
      end
      say("g517: the players round one spot, facing it")
      step = 1
    elseif step == 1 and t > 6 then
      for n = 1, 4 do if s.jumpBarProof then s.jumpBarProof(n, 0.6, "squat", 3) end end
      say("g517: a jump bar in each view at 60%%")
      step = 2
    elseif step == 2 and t > 10 and now >= hits then
      hits = now + 0.5
      local n = s.count()
      for i = 1, n do
        local v, h = P["p" .. i], P["p" .. (i % n + 1)]
        if v and h and v.playing() and h.playing() and s.hitFeedback then
          s.hitFeedback(v.id, v.pos() + Vec(0, 1.4, 0), h.pos() + Vec(0, 1.4, 0), h.id, 0.8, h.n % 2 == 0)
          hook.Run("CbHurt", v.id, 0, "proof", s.health and s.health(v.id) or 100)
        end
      end
      say("g517: each player hits the next (marker in the hitter's view, arc and red edge in the one hit's)")
      if t > 13 then step = 3 end
    elseif step == 3 and t > 16 then
      say("done")
      step = 4
    end
  end)
  -- (Kees 12 Dec 18:55, one HUD scaled per view) the same run with KHY_OPTION_HUDPROOF=1 (74 health) and COOP unset, =2
  -- and =4: one shot each at 8 s side by side: health over stamina bottom left, items bottom middle, map top right
  print("zz_vn1212.lua: G517 4 players on one screen proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 KHY_OPTION_COOP=4)")
  return
end
if proofMode == "g603" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step = nil, 0
  hook.Add("Think", "cb.proof.g603", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.lampScaleAs and clock and clock.mode) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    if step == 0 and t > 2 then
      local x, z = -30, 0
      if s.baseAt then x, z = s.baseAt(me.team, -30, 0) end
      if camera and camera.hold then pcall(camera.hold, Vec(x + 14, 9, z + 14), Vec(x, 1, z), { blend = 0 }) end
      clock.mode("day")
      say("always day")
      step = 1
    elseif step == 1 and t > 6 then
      clock.mode("night")
      s.lampScaleAs(nil)
      say("always night, lamps at the default scale")
      step = 2
    elseif step == 2 and t > 10 then
      s.lampScaleAs(1)
      say("night, the old look: lamps x1")
      step = 3
    elseif step == 3 and t > 14 then
      s.lampScaleAs(0)
      say("night, lamps off: x0")
      step = 4
    elseif step == 4 and t > 18 then
      s.lampScaleAs(nil)
      clock.mode("cycle")
      if camera and camera.release then pcall(camera.release) end
      say("done")
      step = 5
    end
  end)
  print("zz_vn1212.lua: G603 night look proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0)")
  return
end
-- (G538, G570, BUILD 4e75014fb: the stairs and the base's walls hid the aim pose and the rival) an open spot on your
-- base's field, out of its gate: ground under it and a clear line from a camera 7 m to its side, on either side. Returns
-- the spot, the way out of the gate and the side the camera stands on (+1 right, -1 left), or nil (no gate, all blocked).
local function fieldSpot(team)
  local b = shared.cb.bases and shared.cb.bases[team]
  local g = b and b.gate
  if not (g and g.pos and g.out) then return nil end
  local out = Vec(g.out.x, 0, g.out.z):normalized()
  local right = Vec(-out.z, 0, out.x)
  for _, d in ipairs({ 12, 16, 20, 9 }) do
    local p = Vec(g.pos.x, 0, g.pos.z) + out * d
    local hit = physics.raycast(Vec(p.x, (g.pos.y or 0) + 20, p.z), Vec(0, -1, 0), 40)
    if hit and hit.pos then
      local at = Vec(p.x, hit.pos.y, p.z)
      for _, side in ipairs({ -1, 1 }) do
        local cam = at + out * 3 + right * (7 * side) + Vec(0, 2.5, 0)
        local look = at + Vec(0, 1, 0) - cam
        if not physics.raycast(cam, look:normalized(), look:length() - 0.6) then
          print(string.format("zzvn: field spot %d m out of the %s gate at %.1f %.1f %.1f, the camera on the %s", d, team,
            at.x, at.y, at.z, side > 0 and "right" or "left"))
          return at, out, side
        end
      end
    end
  end
  print("zzvn: no open field spot out of the " .. tostring(team) .. " gate: staying where you are")
  return nil
end

if proofMode == "g538" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step, base, ahead, right, crate = nil, 0, nil, nil, nil, nil
  local camSide = -1 -- the side camera's side: -1 left (as before), +1 right
  local function aimAt(spot)
    local eye = base + Vec(0, 1.6, 0)
    shared.cb.testAim = function() return eye, (spot - eye):normalized() end
  end
  hook.Add("Think", "cb.proof.g538", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.equip and s.throwNow) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    s.proofAim = s.proofAim or {}
    if step == 0 and t > 1 then
      local at, out, side = fieldSpot(me.team)
      if at then me.teleport(at, out); camSide = side end
      step = 0.5
    elseif step == 0.5 and t > 2 then
      base = me.pos()
      local f = me.facing()
      ahead = Vec(f.x, 0, f.z):normalized()
      right = Vec(-ahead.z, 0, ahead.x)
      if camera and camera.hold then pcall(camera.hold, base + ahead * 3 + right * (7 * camSide) + Vec(0, 2.5, 0), base + Vec(0, 1, 0), { blend = 0.5 }) end
      s.equip(me, "pistol")
      aimAt(base + right * 12 + Vec(0, 1.4, 0))
      s.proofAim.p1 = true
      say("pistol, LT held, aim 90 deg right: aiming %s", tostring(s.aimingNow and s.aimingNow(me)))
      step = 1
    elseif step == 1 and t > 8 then
      local f = me.facing()
      say("facing now %.2f %.2f (the aim %.2f %.2f)", f.x, f.z, right.x, right.z)
      step = 2
    elseif step == 2 and t > 10 then
      s.proofAim.p1 = nil
      shared.cb.testAim = nil
      say("aim off")
      step = 3
    elseif step == 3 and t > 13 then
      me.teleport(base, ahead)
      s.equip(me, "grenade")
      say("grenade, no LT, from %.1f %.1f facing %.2f %.2f: standard throw %s (lands where the blast line says)",
          base.x, base.z, ahead.x, ahead.z, tostring(s.throwNow("p1")))
      step = 4
    elseif step == 4 and t > 20 then
      me.teleport(base, ahead)
      s.equip(me, "grenade")
      aimAt(base + right * 10)
      s.proofAim.p1 = true
      say("grenade, LT held at 10 m right: the aimed arc shows")
      step = 5
    elseif step == 5 and t > 23 then
      local spot = base + right * 10
      say("aimed throw %s, the spot %.1f %.1f", tostring(s.throwNow("p1")), spot.x, spot.z)
      step = 6
    elseif step == 6 and t > 26 then
      s.proofAim.p1 = nil
      shared.cb.testAim = nil
      crate = s.spawnCrate and s.spawnCrate(base + ahead * 0.9 + Vec(0, 0.6, 0))
      step = 7
    elseif step == 7 and t > 30 then
      me.teleport(base, ahead)
      local c = crate and s.pickUpAs and s.pickUpAs("p1", crate)
      aimAt(base + ahead * 8)
      s.proofAim.p1 = true
      say("crate in arms %s, LT held at 8 m ahead: the arc shows", tostring(c))
      step = 8
    elseif step == 8 and t > 33 then
      local spot = base + ahead * 8
      say("crate thrown %s, the spot %.1f %.1f", tostring(s.throwCarried and s.throwCarried("p1")), spot.x, spot.z)
      step = 9
    elseif step == 9 and t > 38 then
      s.proofAim.p1 = nil
      shared.cb.testAim = nil
      if camera and camera.release then pcall(camera.release) end
      say("done")
      step = 10
    end
  end)
  print("zz_vn1212.lua: G538 aim proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0)")
  return
end
if proofMode == "bases8" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step = nil, 0
  hook.Add("Think", "cb.proof.bases8", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.bases) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    local b = s.bases.orange
    if step == 0 and t > 1 then
      local list = {}
      for _, id in ipairs(s.teams or {}) do
        local x = s.bases[id]
        if x then list[#list + 1] = string.format("%s %.0f deg (off %.0f)", id, x.frame and x.frame.yaw or 0, x.turn or 0) end
      end
      say("%d bases: %s", #list, table.concat(list, ", "))
      if camera and camera.hold then pcall(camera.hold, Vec(0, 120, 30), Vec(0, 0, 0), { blend = 0.8 }) end
      step = 1
    elseif step == 1 and t > 10 then
      if camera and camera.release then pcall(camera.release) end
      if b and b.gate then
        me.teleport(b.gate.pos + b.gate.out * 3, b.gate.out * -1)
        say("p1 at the orange gate %.1f %.1f, out %.2f %.2f", b.gate.pos.x, b.gate.pos.z, b.gate.out.x, b.gate.out.z)
      else
        say("no orange base: KHY_OPTION_BASES=8 missing?")
      end
      step = 2
    elseif step == 2 and t > 12 then
      if s.door and s.door.set then s.door.set("orange", true) end
      say("orange door open: %s", tostring(s.door and s.door.isOpen and s.door.isOpen("orange")))
      step = 3
    elseif step == 3 and t > 14 then
      if s.garage and s.garage.set then s.garage.set("orange", true) end
      say("orange garage open: %s", tostring(s.garage and s.garage.isOpen and s.garage.isOpen("orange")))
      step = 4
    elseif step == 4 and t > 16 then
      -- (PC round 2: the walk-in was unchecked) a real walk from outside the gate in through the door to the pad
      -- (player.stand walks him there step by step); a line each second says where he is and how far is left
      if b and b.door then
        local from = b.gate.pos + b.gate.out * 2
        me.teleport(from, b.gate.out * -1)
        local to = b.pad.stand or b.pad.centre
        if player.stand then player.stand(to, (b.house - to), { seconds = 7 }) end
        say("p1 walks from the orange gate %.1f %.1f through the door %.1f %.1f to the pad %.1f %.1f", from.x, from.z,
          b.door.pos.x, b.door.pos.z, to.x, to.z)
        -- the way the rival takes (nav.path, rival.lua walks it): from outside the gate to the pad, in the turned frame
        if nav and nav.path then
          local path, why = nav.path(from, to)
          local last = path and path[#path]
          say("rival path gate -> pad: %s corners%s, ends %.1f m from the pad", path and tostring(#path) or "no",
            path and "" or (" (" .. tostring(why) .. ")"), last and (Vec(last.x, 0, last.z) - Vec(to.x, 0, to.z)):length() or -1)
        end
      end
      step = 5
    elseif step == 5 and t > 24 then
      local to = b and (b.pad.stand or b.pad.centre)
      local at = me.pos()
      say("p1 walk %s: at %.1f %.1f, %.1f m from the pad", tostring(player.standing and player.standing()), at.x, at.z,
        to and (Vec(at.x, 0, at.z) - Vec(to.x, 0, to.z)):length() or -1)
      if player.stand then player.stand(nil) end
      -- (G722, BUILD 92cc6a0dd: put on the pad's stand spot, p1 stood inside the orange CPU buddy, who guards that spot:
      -- SpawnGuard errors) the first spot beside it, on the navmesh, 1.2 m or more from every buddy
      if b then
        local stand, best, gap = b.pad.stand, nil, -1
        local side = Vec(b.house.z - stand.z, 0, stand.x - b.house.x)
        side = side:length() > 0.01 and side:normalized() or Vec(1, 0, 0)
        for _, d in ipairs({ 1.5, -1.5, 2.5, -2.5, 3.5, -3.5 }) do
          local want = stand + side * d
          local at = nav and nav.nearest and nav.nearest(want) or want
          if (Vec(at.x, 0, at.z) - Vec(want.x, 0, want.z)):length() < 0.5 then
            local near = 99
            for _, a in ipairs(s.allies and s.allies() or {}) do
              if a.pos then near = math.min(near, (Vec(a.pos.x, 0, a.pos.z) - Vec(at.x, 0, at.z)):length()) end
            end
            if near > gap then best, gap = at, near end
            if near >= 1.2 then break end
          end
        end
        best = best or stand
        me.teleport(best, (b.house - best))
        say("p1 beside the orange pad, facing the warehouse: %.1f m from the nearest buddy", gap)
      end
      -- the rival let loose at the orange gate: it finds its own way (KHY_OPTION_RIVAL=1 for this part)
      if s.rivalPark and b then s.rivalPark(b.gate.pos + b.gate.out * 3, b.gate.out * -1, 0.1) end
      step = 6
    elseif step == 6 and t > 32 then
      say("HUD: %d base badges", #(s.teams or {}))
      step = 7
    end
    -- the walk, once a second (16 to 24 s)
    if step == 5 and t > 16 and math.floor(t) ~= math.floor(t - 1 / 60) then
      local at = me.pos()
      say("walk-in %.0f s: %s at %.1f %.1f", t, tostring(player.standing and player.standing()), at.x, at.z)
    end
  end)
  print("zz_vn1212.lua: 8 bases proof (KHY_OPTION_LEVEL=ring KHY_OPTION_BASES=8 KHY_OPTION_RIVAL=0)")
  return
end
if proofMode == "vnworld" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step = nil, 0
  local sideHeld = false
  hook.Add("Think", "cb.proof.vnworld", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.equip and s.summon) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    -- G554 (BUILD e9955afe5: the camera behind you; the chain's first link at the fist can't be judged): 12-22 s a
    -- close side view on your right hand, where the wheel turns
    if t > 12 and t < 22 and camera and camera.hold then
      local f = me.facing()
      f = Vec(f.x, 0, f.z):normalized()
      local right = Vec(-f.z, 0, f.x)
      local p = me.pos()
      pcall(camera.hold, p + right * 3.2 + f * 0.6 + Vec(0, 1.4, 0), p + right * 0.5 + Vec(0, 1.2, 0), { blend = 0 })
      sideHeld = true
    elseif sideHeld and t >= 22 and camera and camera.release then
      sideHeld = false
      pcall(camera.release)
    end
    if step == 0 and t > 2 then
      local x, z
      if s.baseAt then x, z = s.baseAt(me.team, -30, 0) end
      if x and z and camera and camera.hold then pcall(camera.hold, Vec(x, 26, z + 6), Vec(x, 0, z), { blend = 0.8 }) end
      say("a look from above %s's yard: the props come from levels/base", me.team)
      step = 1
    elseif step == 1 and t > 7 then
      if camera and camera.release then pcall(camera.release) end
      local ok = s.wearGloves and s.wearGloves(me, "gloves")
      say("boxing gloves on: %s; wearing %s", tostring(ok), tostring(s.wearing and s.wearing("p1")))
      say("buddy summoned: %s", tostring(s.summon(me.team, "ally")))
      step = 2
    elseif step == 2 and t > 12 then
      s.equip(me, "meteor_hammer")
      say("meteor hammer whirl 3 s: %s", tostring(s.meteorAs and s.meteorAs("p1", 3.0)))
      step = 3
    elseif step == 3 and t > 18 then
      s.equip(me, "morning_star")
      say("morning star whirl 2 s: %s", tostring(s.starAs and s.starAs("p1", 2.0)))
      step = 4
    elseif step == 4 and t > 30 then
      local b = s.buddiesOf and s.buddiesOf(me.team)[1]
      local was = me.pos()
      if b then
        say("before: p1 at %.1f %.1f, %s at %.1f %.1f", was.x, was.z, b.id, b.pos.x, b.pos.z)
        s.giveOrder("p1", b, "control", me)
        local now2 = me.pos()
        say("after: p1 at %.1f %.1f, %s at %.1f %.1f", now2.x, now2.z, b.id, b.pos.x, b.pos.z)
      else
        say("no buddy landed to take over")
      end
      step = 5
    end
  end)
  print("zz_vn1212.lua: world proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0)")
  return
end
if proofMode == "vnui" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step, foeBuddy = nil, 0, nil
  hook.Add("Think", "cb.proof.vnui", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.rivalPark and s.rival and s.ringProof) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    local ahead = me.facing()
    ahead = Vec(ahead.x, 0, ahead.z):normalized()
    local foe = me.team == "red" and "blue" or "red"
    local R = s.ringProof
    if step == 0 and t > 2 then
      -- (G591, BUILD 322e12fe7: the rival 6 m straight ahead stood behind a wall from the camera) the first of 16 ways
      -- round you with 6 m free at head height and ground there: you turn that way (the camera behind you) and it parks there
      local p = me.pos()
      local way = ahead
      for k = 0, 15 do
        local a = k * math.pi / 8
        local d = Vec(ahead.x * math.cos(a) - ahead.z * math.sin(a), 0, ahead.x * math.sin(a) + ahead.z * math.cos(a))
        local clear = not physics.raycast(p + Vec(0, 1.6, 0), d, 6.5) and not physics.raycast(p + Vec(0, 0.6, 0), d, 6.5)
        local ground = physics.raycast(p + d * 6 + Vec(0, 3, 0), Vec(0, -1, 0), 4)
        if clear and ground then way = d; break end
      end
      me.teleport(p, way)
      s.rivalPark(p + way * 6, way * -1, 40)
      say("the rival parked 6 m ahead: a skull over it while you look at it, no name box")
      step = 1
    elseif step == 1 and t > 8 then
      say("emote ring %s", tostring(R.open("emotes")))
      local r = s.ringNow and s.ringNow()
      local names = {}
      for i, e in ipairs(r and r.entries or {}) do names[#names + 1] = i .. "=" .. e.word end
      say("emote ring entries: %s", table.concat(names, ", "))
      R.pick(1)
      step = 2
    elseif step == 2 and t > 9.5 then
      R.run()
      say("DANCE picked: a bubble over you")
      step = 3
      -- G557 (BUILD e9955afe5: no bubble seen 9-16 s from behind you): 3 s a camera in front of you, a little over your
      -- head, so the bubble (2.35 m over your feet, 3 s) is in the middle of the frame and not over your own body
      local f = me.facing()
      f = Vec(f.x, 0, f.z):normalized()
      local p = me.pos()
      if camera and camera.hold then pcall(camera.hold, p + f * 3.5 + Vec(0, 2.0, 0), p + Vec(0, 2.0, 0), { blend = 0 }) end
      timer.Simple(3, function() if camera and camera.release then pcall(camera.release) end end)
    elseif step == 3 and t > 13 then
      say("buddy summoned: %s", tostring(s.summon(me.team, "ally")))
      local r = s.rival()
      local from = me.pos() + Vec(0, 1.5, 0)
      local at = r and r.pos + Vec(0, 1.68, 0) or from + ahead * 6
      local dir = (at - from):normalized()
      hook.Run("CbShot", at + dir * 0.3, dir, 6, "p1", from, 2)
      say("a headshot on the rival: gold X and a small skull at the crosshair")
      step = 4
    elseif step == 4 and t > 24 then
      local b = s.buddiesOf and s.buddiesOf(me.team)[1]
      if b then s.giveOrder("p1", b, "follow", me) end
      say("buddy %s told to follow: its card's circle shows the walk icon, its words a bubble over it", b and b.id or "none")
      foeBuddy = s.allyBack and s.allyBack(foe, 9)
      step = 5
    elseif step == 5 and t > 34 then
      for _, a in ipairs(s.allies and s.allies() or {}) do
        if a.team == foe then
          for _ = 1, 8 do hook.Run("CbSlap", a.pos + Vec(1, 1.1, 0), Vec(-1, 0, 0), 6, 8, 2.0, "p1", { charge = 1, hits = { [a.id] = true } }) end
        end
      end
      say("the enemy buddy slapped out by p1 (a kill)")
      step = 6
    elseif step == 6 and t > 38 then
      s.scoreboardForce = true
      local sc = s.scores and s.scores() or {}
      local p = sc.p1 or {}
      say("scoreboard up: p1 kills %d deaths %d destruction %.0f%%", p.kills or 0, p.deaths or 0, p.destroyed or 0)
      step = 7
    elseif step == 7 and t > 43 then
      s.scoreboardForce = false
      s.over = true
      hook.Run("MatchOver", me.team, foe)
      say("match over, %s wins: the celebration in the centre", me.team)
      step = 8
    end
  end)
  print("zz_vn1212.lua: UI proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=1)")
  return
end
if proofMode == "vnitems" then
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step, buddy = nil, 0, nil
  local function flat(p, q) local o = p - q; return Vec(o.x, 0, o.z):length() end
  hook.Add("Think", "cb.proof.vnitems", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.summon and s.buddyPut) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    local ahead = me.facing()
    ahead = Vec(ahead.x, 0, ahead.z):normalized()
    local right = Vec(ahead.z, 0, -ahead.x)
    local b = s.bases and s.bases[me.team]
    local foe = me.team == "red" and "blue" or "red"
    if step == 0 and t > 2 and b then
      local out = b.gate and b.gate.out or Vec(1, 0, 0)
      local stand = (b.gate and b.gate.pos or me.pos()) + out * 10
      me.teleport(stand + Vec(0, 0.1, 0), out)
      say("buddy summoned: %s; explosion power x%.2f (want 2.00 at the lobby's 100%%)", tostring(s.summon(me.team, "ally")),
        s.blastPowerX and s.blastPowerX() or -1)
      step = 1
    elseif step == 1 and t > 4 then
      s.buddyPut("pistol", me.pos() + right * 1.0)
      s.buddyPut("smg", me.pos() + ahead * 1.8)
      say("a pistol 1.0 m to the right, an smg 1.8 m ahead")
      step = 2
    elseif step == 2 and t > 5 then
      local f = s.focusedPickup and s.focusedPickup()
      say("the Take prompt is on: %s (want smg, the one you look at)", f and f.key or "none")
      step = 3
    elseif step == 3 and t > 16 then
      buddy = s.buddiesOf and s.buddiesOf(me.team)[1]
      if buddy then
        s.buddyPut("sledgehammer", buddy.pos + Vec(3, 0, 0))
        s.giveOrder("p1", buddy, "attack", me)
        say("buddy %s sent to attack bare-handed, a sledgehammer 3 m off it", buddy.id)
      else say("no buddy landed") end
      step = 4
    elseif step == 4 and t > 24 then
      if buddy then
        say("buddy weapons now: %s", buddy.gear and table.concat(buddy.gear.weapons, ",") or "?")
        s.giveOrder("p1", buddy, "follow", me)
      end
      me.teleport(me.pos() + ahead * 8 + Vec(0, 0.1, 0), ahead)
      step = 5
    elseif step == 5 and t > 31 then
      say("following buddy %.1f m from you (want about 2)", buddy and flat(buddy.pos, me.pos()) or -1)
      step = 6
    elseif step == 6 and t > 32 then
      if s.hurt then s.hurt("p1", 999, "proof") end
      say("p1 knocked out: back by parachute in front of the gate")
      step = 7
    elseif step == 7 and t > 40 then
      say("enemy buddy dropped in: %s", tostring(s.allyBack and s.allyBack(foe, 9)))
      step = 8
    elseif step == 8 and t > 50 then
      for _, a in ipairs(s.allies and s.allies() or {}) do
        if s.allyHit then for _ = 1, 8 do s.allyHit(a.id, 8, a.pos + Vec(1, 1, 0), true) end end
      end
      say("every buddy slapped out (yours and theirs)")
      step = 9
    elseif step == 9 and t > 72 then
      local mine, theirs = 0, 0
      for _, a in ipairs(s.allies and s.allies() or {}) do
        if a.team == me.team then mine = mine + 1 elseif a.team == foe then theirs = theirs + 1 end
      end
      say("buddies after 22 s: yours %d (want 0, lost for good), the CPU team's %d (want 1, one came back)", mine, theirs)
      step = 10
    end
  end)
  print("zz_vn1212.lua: items/AI proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0)")
  return
end
if proofMode == "vnfight" then
  -- G566 (Kees 10 Dec 22:12: the arm goes out straight to its full reach): the rival this far ahead for the real slap,
  -- on the blind arc's line from the right shoulder (hitDeg -15 crosses the middle ~0.75 m out) inside the arm's reach
  -- (0.95 -> 0.68, BUILD dcd9e5c32: the arm went 99% straight but the palm stopped 26.5 cm short of the head's skin,
  -- "palm came 21.5 cm" + the 5 cm touch: at 0.95 m the face was out of a straight arm's reach; 0.68 puts it in reach)
  local G566_AHEAD = tune.number("proof.g566Ahead", 0.68, 0.6, 1.6, "Proof G566: rival distance (m)",
    "zz_vn1212 vnfight: how far ahead the rival stands for the filmed charged slap.")
  local say = function(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
  local t0, step, gold, crate = nil, 0, nil, nil
  local filmed567 = false
  local g566 = 0 -- G566: 1 waiting, 2 slapping and filmed, 3 done
  local g566Log -- G566: the arm's best straightness and the hand's nearest gap to the rival while it swings
  local moved, camSide, faceParked = false, 1, false -- (G570) out on the field first; the cameras' side; rival back for the face slaps
  hook.Add("Think", "cb.proof.vnfight", function()
    local s = shared.cb
    local me = s and s.people and s.people.p1
    if not (me and me.playing() and s.rivalPark and s.rival) or s.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    local ahead = me.facing()
    ahead = Vec(ahead.x, 0, ahead.z):normalized()
    local r = s.rival()
    if not moved and t > 1 then
      moved = true
      local at, out, side = fieldSpot(me.team)
      if at then me.teleport(at, out); camSide = side end
    end
    local function slapRival(charge, zone)
      local from = me.pos() + Vec(0, 1.1, 0)
      local dir = r and (r.pos - me.pos()) or ahead
      dir = Vec(dir.x, 0, dir.z):normalized()
      hook.Run("CbSlap", from, dir, charge > 0.5 and 9 or 3, charge > 0.5 and 8 or 2, 1.4, "p1",
        { sweet = charge > 0.9, charge = charge, hits = { rival = true }, zone = zone, at = r and r.pos + Vec(0, zone == "head" and 1.65 or 1.2, 0) })
    end
    if step == 0 and t > 3 then
      -- G566 first, before the hook slap below knocks the rival away (BUILD 4e75014fb: the real slap at 5.5 s swung at
      -- a rival already 4 m off, "a miss"): the rival in the arm's way, G566_AHEAD m ahead, the slap aimed at it
      -- (proofAim: the side camera's look would aim it sideways), filmed from the side [4.2-6.5]
      local want = me.pos() + ahead * G566_AHEAD
      s.rivalPark(want, ahead * -1, 30)
      -- (BUILD 64bfb2a0a: the hand stopped a body width short; rivalPark snaps to the nav mesh, so the real spot is logged)
      local rp = s.rival() and s.rival().pos
      say("G566: the rival parked %.2f m ahead (asked %.2f, the nav mesh moved it %.2f m)",
        rp and Vec(rp.x - me.pos().x, 0, rp.z - me.pos().z):length() or -1, G566_AHEAD,
        rp and Vec(rp.x - want.x, 0, rp.z - want.z):length() or -1)
      step = 1
      g566 = 1
    elseif g566 == 1 and t > 4.2 then
      if s.attack then s.attack("rival") end -- (its spawn protection lifted, as the hook slap below does)
      s.proofAim = ahead
      g566 = 2
      if s.slapAs then s.slapAs("p1", 1.2) end
      local rr = s.rival()
      say("G566: a real charged slap, held 1.2 s, the rival %.2f m ahead", rr and Vec(rr.pos.x - me.pos().x, 0, rr.pos.z - me.pos().z):length() or -1)
    elseif step == 1 and t > 6.6 then
      -- (G567, BUILD 92cc6a0dd: no knock-down logged) the rival's spawn protection (match.json spawn_protect_s 10 s from
      -- the match's start) still on drops every slap in rival.lua hit(): lifted here, as a slap of its own would
      say("rival protected %.1f s more: lifted", s.protectedFor and s.protectedFor("rival") or -1)
      if s.attack then s.attack("rival") end
      slapRival(1.0, "chest"); say("a full charged slap on the rival's body")
      step = 2
    end
    if g566 == 2 and me.bone then
      -- (G566 log first, before another guess: the drawn arm's straightness and the hand's gap to the rival, per frame)
      local ua, la, hand = me.bone("upperarm_r"), me.bone("lowerarm_r"), me.bone("hand_r")
      if ua and la and hand then
        local arm = (la - ua):length() + (hand - la):length()
        local straight = arm > 0.3 and (hand - ua):length() / arm or 0
        local n = s.nearestBody and s.nearestBody(hand, "p1")
        local gap = n and n.who == "rival" and n.gap or nil
        g566Log = g566Log or { straight = 0, gap = 99 }
        if straight > g566Log.straight then g566Log.straight, g566Log.straightT = straight, t end
        if gap and gap < g566Log.gap then g566Log.gap, g566Log.gapT, g566Log.zone = gap, t, n.zone end
      end
    end
    if g566 == 2 and t < 6.5 and camera and camera.hold then
      local side = Vec(-ahead.z, 0, ahead.x) * camSide
      local p = me.pos()
      pcall(camera.hold, p + ahead * 1.0 + side * 4.5 + Vec(0, 1.5, 0), p + ahead * 1.0 + Vec(0, 1.3, 0), { blend = 0 })
    elseif g566 == 2 and t >= 6.5 then
      local L = g566Log or { straight = 0, gap = 99 }
      say("G566 measured: the drawn arm at most %d%% straight (%.2f s), the hand %.2f m at nearest from the rival's %s (%.2f s)",
        math.floor(L.straight * 100 + 0.5), L.straightT or -1, L.gap, tostring(L.zone), L.gapT or -1)
      g566 = 3
      s.proofAim = nil
      if camera and camera.release then pcall(camera.release) end
    end
    if step == 2 and not faceParked and t > 7.6 then
      -- (G570, BUILD 4e75014fb: the body slap at 6.6 s staggered the rival 4 m off, against a wall, out of the picture)
      -- back 2 m in front of you for the face slaps
      faceParked = true
      s.rivalPark(me.pos() + ahead * 2, ahead * -1, 30)
      say("G570: the rival parked 2 m ahead again for the face slaps")
    end
    if step >= 2 and step <= 7 and t >= 8 and t < 13 and camera and camera.hold and r then
      -- (PC round 2: the knock-down was only in the log) a side view that follows the rival from the 1st face slap till
      -- 13 s, so the stagger and the 5th slap's drop are in the film [8-13]
      local side = Vec(-ahead.z, 0, ahead.x) * camSide
      pcall(camera.hold, r.pos + side * 4.5 + ahead * -1 + Vec(0, 1.6, 0), r.pos + Vec(0, 0.8, 0), { blend = t < 8.2 and 0.3 or 0 })
    end
    if step >= 2 and step <= 6 and t > 8 + (step - 2) * 0.3 then
      slapRival(0.1, "head"); say("quick slap on the face %d (rival protected %.1f s)", step - 1, s.protectedFor and s.protectedFor("rival") or -1)
      step = step + 1
    elseif step == 7 and t > 13 and not filmed567 then
      filmed567 = true
      local rr = s.rival()
      say("13 s: the rival after the 5th face slap: at %s", rr and string.format("%.1f %.1f %.1f", rr.pos.x, rr.pos.y, rr.pos.z) or "?")
      if camera and camera.release then pcall(camera.release) end
    elseif step == 7 and t > 16 then
      local from = me.pos() + Vec(0, 1.5, 0)
      local at = r and r.pos + Vec(0, 1.2, 0) or from + ahead * 3
      hook.Run("CbShot", at + (at - from):normalized() * 0.3, (at - from):normalized(), 6, "p1", from, 9)
      say("a shotgun shot (knock 9) on the rival")
      step = 8
    elseif step == 8 and t > 20 then
      if s.holdSlapAs then s.holdSlapAs("p1", 2) end
      local dir = ahead
      for k = 1, 2 do
        timer.Simple(0.2 * k, function()
          hook.Run("CbSlap", me.pos() + ahead * 1.2 + Vec(0, 1.1, 0), dir * -1, 3, 2, 1.4, "rival", { charge = 0.1, hits = { p1 = true }, zone = "chest" })
        end)
      end
      say("p1 charging, two quick slaps on it")
      step = 9
    elseif step == 9 and t > 22 then
      local foe = me.team == "red" and "blue" or "red"
      say("enemy buddy dropped in: %s", tostring(s.allyBack and s.allyBack(foe, 9)))
      step = 10
    elseif step == 10 and t > 33 then
      for _, a in ipairs(s.allies and s.allies() or {}) do
        if a.team ~= me.team and s.allyHit then for _ = 1, 8 do s.allyHit(a.id, 8, a.pos + Vec(1, 1, 0), true) end end
      end
      say("enemy buddies slapped out")
      step = 11
    elseif step == 11 and t > 38 then
      gold = s.spawnCrate and s.spawnCrate(me.pos() + ahead * 1.6 + Vec(0, 0.5, 0))
      if gold then gold.tier = "legendary" end
      step = 12
    elseif step == 12 and t > 40 then
      if gold and s.hitCrates then s.hitCrates(me.pos() + Vec(0, 0.8, 0), ahead, 2.0, 50, true) end
      say("gold crate whole after a slap: %s", tostring(gold ~= nil and s.crates and s.crates[gold] ~= nil and gold.state ~= "gone"))
      crate = s.spawnCrate and s.spawnCrate(me.pos() + ahead * -1.4 + Vec(0, 0.5, 0))
      step = 13
    elseif step == 13 and t > 42 then
      say("picked up: %s, sprint blocked %s", tostring(crate and s.pickUpAs and s.pickUpAs("p1", crate)), tostring(me.sprintBlocked and me.sprintBlocked()))
      step = 14
    elseif step == 14 and t > 46 then
      if s.dropCarried then s.dropCarried("p1") end
      say("put down: sprint blocked %s", tostring(me.sprintBlocked and me.sprintBlocked()))
      step = 15
    end
  end)
  print("zz_vn1212.lua: fight rules proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=1)")
  return
end
if proofMode ~= "vnbugs" then return end

local function say(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
local items = shared.cb.file and shared.cb.file("items") or {}

-- the second match of the run (G585): what is in the hands now
if shared.cb.vnRestarted then
  local t0
  local jump = {}
  hook.Add("Think", "cb.proof.vn1212", function()
    local me = shared.cb.people and shared.cb.people.p1
    if not (me and me.playing()) then return end
    t0 = t0 or khy.time()
    local t = khy.time() - t0
    if not jump.step and t > 3 then
      local h = shared.cb.itemHeld and shared.cb.itemHeld.p1
      say("new match %s: in p1's hand %s (want none)", tostring(cb and cb.match and cb.match()), h and h.key or "none")
      jump.step = 1
    end
    -- (G587, LIST 13 Dec: vnbugs had no jump step) sprint out of the own gate, hold jump, let go of the stick while
    -- jump is still held: he stops (before the fix the run went on). Logged: metres moved 0.5-1.0 s after the release.
    local b = shared.cb.bases and shared.cb.bases[me.team]
    if jump.step == 1 and t > 4 then
      if b and b.gate then
        jump.out = b.gate.out
        me.teleport(b.gate.pos + b.gate.out * 3, b.gate.out)
        jump.step = 2
      else
        say("G587 jump step: no own base gate")
        jump.step = 9
      end
    elseif jump.step == 2 and t > 5 then
      if player.steer then player.steer(jump.out, { fast = true }) end
      jump.step = 3
    elseif jump.step == 3 and t > 6.2 then
      if player.jump then player.jump { hold = 1.2 } end
      jump.step = 4
    elseif jump.step == 4 and t > 6.4 then
      if player.steer then player.steer(nil) end
      local load, kind = nil, nil
      if player.jumpCharge then load, kind = player.jumpCharge() end
      say("G587 stick let go with jump held (charge %s %s)", tostring(kind), load and string.format("%.2f", load) or "-")
      jump.step = 5
    elseif jump.step == 5 and t > 6.9 then
      jump.from = me.pos()
      jump.step = 6
    elseif jump.step == 6 and t > 7.4 then
      local at = me.pos()
      local moved = (Vec(at.x, 0, at.z) - Vec(jump.from.x, 0, jump.from.z)):length()
      say("G587 moved %.2f m from 0.5 to 1.0 s after the stick was let go, jump still held: %s", moved,
        moved < 0.3 and "STOPS" or "RUNS ON")
      jump.step = 9
    end
  end)
  return
end

local t0, step = nil, 0
local buddy, crate = nil, nil
local held721 = false
hook.Add("Think", "cb.proof.vn1212", function()
  local s = shared.cb
  local me = s and s.people and s.people.p1
  if not (me and me.playing() and s.equip and s.summon) or s.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  local ahead = me.facing()
  ahead = Vec(ahead.x, 0, ahead.z):normalized()
  local b = s.bases and s.bases[me.team]
  -- G721 (BUILD e9955afe5: no C4 blast in the 24-33 s pictures): 17.5-31 s the camera is held behind and over you,
  -- looking 6 m ahead where the C4s go off (18, 21 and 26 s); KHY_OPTION_BLAST_FX=0 is the before (engine smoke)
  if t > 17.5 and t < 31 and camera and camera.hold then
    local side = Vec(-ahead.z, 0, ahead.x)
    local p = me.pos()
    pcall(camera.hold, p - ahead * 4 + side * 2.5 + Vec(0, 3.2, 0), p + ahead * 6 + Vec(0, 0.8, 0), { blend = 0 })
    held721 = true
  elseif held721 and t >= 31 and camera and camera.release then
    held721 = false
    pcall(camera.release)
  end
  if step == 0 and t > 2 and b then
    local out = b.gate and b.gate.out or Vec(1, 0, 0)
    local stand = (b.gate and b.gate.pos or me.pos()) + out * 14
    -- facing the base (PC 12 Dec: the facing was given as a point, `stand - out`, so the sign was out of view)
    me.teleport(stand + Vec(0, 0.1, 0), out * -1)
    -- (PC round 2: the sign's facing not confirmed) a held camera over your shoulder on the gate for 3 s: the sign is in
    -- the middle of the frame whatever the player camera does
    if camera and camera.hold and b.gate then
      -- (the sign stands over the house's middle, arena.lua: the house's top + 1.6 m)
      local look = b.house and (b.house + Vec(0, 6, 0)) or (b.gate.pos + Vec(0, 2.5, 0))
      pcall(camera.hold, stand + out * 3 + Vec(0, 3, 0), look, { blend = 0 })
      timer.Simple(3.5, function() if camera.release then pcall(camera.release) end end)
    end
    say("in front of the %s base (sign: icon + team name), the camera held on the house for 3 s", s.teamName and s.teamName(me.team) or me.team)
    say("buddy summoned: %s (it comes down by parachute on the pad)", tostring(s.summon(me.team, "ally")))
    step = 1
  elseif step == 1 and t > 6 then
    s.equip(me, "pistol")
    s.useSlot("p1", "weapon")
    say("pistol in hand: aim above shoot")
    step = 2
  elseif step == 2 and t > 10 then
    s.equip(me, "c4", 2)
    s.useSlot("p1", "tool")
    say("C4 used: %s; detonator in hand %s", tostring(s.useHeld("p1")), tostring((s.itemHeld.p1 or {}).detonator))
    step = 3
  elseif step == 3 and t > 15 then
    say("grenade while the C4 is out: blocked %s", tostring(s.equipBlocked(me, "grenade")))
    step = 4
  elseif step == 4 and t > 18 then
    s.detonate("p1") -- (the first one goes)
    step = 41
  elseif step == 41 and t > 19.5 then
    -- (G579, BUILD 92cc6a0dd: thrown at 18 s, the two were stuck when the first went off 0.7 s later, and its blast set
    -- them off too, so the grenade step found none: "at none") dropped after that blast
    for k = 1, 2 do
      local at = me.pos() + ahead * (4 + 2 * k) + Vec(0, 1.0, 0)
      s.throwC4(at, Vec(0, -3, 0), items.c4, "p1")
    end
    say("two C4 dropped 2 m apart")
    step = 5
  elseif step == 5 and t > 21 then
    local first = s.charges[1]
    say("C4 out before the grenade: %d", #s.charges)
    if first and s.boom then s.boom(first.pos, items.grenade, "p1") end
    say("a grenade blast on the first C4 at %s", first and string.format("%.1f %.1f", first.pos.x, first.pos.z) or "none")
    step = 6
  elseif step == 6 and t > 24 then
    -- (G579, BUILD 2059f887c: no line said the second went off) 3 s after the grenade: how many of the two are left
    say("C4 left 3 s after the grenade: %d of 2 (%s)", #s.charges, #s.charges == 0 and "the second went off with the first"
      or "the second did NOT go off")
    local at = me.pos() + ahead * 5 + Vec(0, 1.0, 0)
    s.throwC4(at, Vec(0, -3, 0), items.c4, "p1")
    step = 7
  elseif step == 7 and t > 26 then
    local c = s.charges[#s.charges]
    if c then
      local from = me.pos() + Vec(0, 1.5, 0)
      hook.Run("CbShot", c.pos + (c.pos - from):normalized() * 0.5, (c.pos - from):normalized(), 0, "p1", from, 0)
    end
    say("a shot through the C4: %s", c and "fired" or "no C4")
    step = 8
  elseif step == 8 and t > 30 then
    crate = s.spawnCrate and s.spawnCrate(me.pos() + ahead * 7 + Vec(0, 3, 0))
    step = 9
  elseif step == 9 and t > 33 then
    buddy = s.buddiesOf and s.buddiesOf(me.team)[1]
    local a = buddy
    if crate and a then
      me.teleport(me.pos(), crate.pos)
      -- (G560, BUILD 4e75014fb: "Grab what? Point at it." at 36 s, the camera's ray passed beside the crate) the order
      -- aims at the crate itself, the way you point at it (a test aim, _people.lua), then the aim goes back to the camera
      local eye = camera.position()
      s.testAim = function() return eye, (crate.pos - eye):normalized() end
      s.giveOrder("p1", a, "take", me)
      s.testAim = nil
      if a.crate ~= crate then -- still not: give it the crate outright, so the lift is filmed; the log says why
        say("g560: pointing missed the crate (order %s, %s): the crate given outright", tostring(a.order),
          string.format("%.1f m away", (crate.pos - me.pos()):length()))
        s.giveOrder("p1", a, "take", me, { crate = crate })
      end
      say("buddy %s sent for the crate at %.1f %.1f (%s)", a.id, crate.pos.x, crate.pos.z, a.crate == crate and "fetching it" or "not fetching")
    else
      say("no buddy (%s) or crate (%s)", tostring(a), tostring(crate))
    end
    step = 10
  elseif step == 10 and t > 34 then
    local a = buddy
    if a and a.held then
      say("buddy holds the crate after %.1f s", t - 33)
      step = 11
    elseif t > 46 then
      say("buddy did not lift the crate in 12 s (at %.1f %.1f, crate %.1f %.1f)", a and a.pos.x or 0, a and a.pos.z or 0,
        crate and crate.pos.x or 0, crate and crate.pos.z or 0)
      step = 11
    end
  elseif step == 11 and t > 48 then
    say("buddy card: the portrait in the team colour (%s)", s.teamHex and s.teamHex(me.team) or "?")
    step = 12
  elseif step == 12 and t > 52 then
    s.equip(me, "pistol")
    s.useSlot("p1", "weapon")
    say("pistol in hand, a new match next")
    step = 13
  elseif step == 13 and t > 54 then
    s.vnRestarted = true
    cb.restart()
    step = 14
  end
end)
print("zz_vn1212.lua: voice-note bugs proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 KHY_OPTION_TEAM_COLOURS=White,Purple)")
