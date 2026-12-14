-- luacheck: read globals cb
-- zz_round1212.lua: KHY_OPTION_PROOF=round1212, the proof run of Kees's 10 Dec 16:49 + 17:01 lists (the items BUILD
-- could not drive by hand, PC check 12 Dec), off otherwise. Run it 100 s on the Ring with the rival and a player 2 who
-- joins mid-match:
--   KHY_OPTION_PROOF=round1212 KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=1 KHY_OPTION_COOP=2 KHY_OPTION_COOP_AT=75
-- A "zzround:" log line for each step; pictures at the times in brackets (s after the match starts):
--    3 s  three buddies (cyborg, ninja, soldier): their cards, portraits and badges            [4-5]
--    6 s  an empty pistol fired three times: the dry click (sound on the film), NO AMMO       [6-9]
--   10 s  buddy 1 slapped: its whole card pulses                                              [10-12]
--   14 s  you hit the rival 2 m ahead: it swears, you taunt (bubbles beside the faces)        [14-17]
--   18 s  the rival hits you: you swear, it taunts                                            [18-21]
--   23 s  a sledgehammer swung at the rival 1.5 m ahead: "items: p1's sledgehammer hits rival" [23-26]
--   29 s  at your computer, the shop open on a full pad of mixed crates: recipes as tinted crate icons [30-35]
--   37 s  shop shut; an SMG and a grenade thrown at a wall and dropped: each falls, lands on the floor and stays pickable;
--         their heights over the ground under them logged at 39, 42, 45 s                    [37-42]
--   46 s  a pickup truck ordered 10 m ahead (it comes down by parachute)
--   62 s  you get in: the vehicle card (health, crates) and the team paint (vehicle.paint logged) [63-70]
--   75 s  player 2 joins mid-match: on your team (logged), the rival stays; each half its own minimap      [77-83]
--   84 s  both jump bars at once, each under its own half's crosshair (drawn by the proof: no pad for player 2) [85-89]
-- KHY_OPTION_HOUR=21 with the same run (or KHY_OPTION_PROOF=round1212lamps) shows the street lamps and the room lights:
--   round1212lamps: 4 s by a street lamp facing a house [5-8], 10 s inside the first house's ground floor [11-14]
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
local mode = khy.option and khy.option("proof")
if mode ~= "round1212" and mode ~= "round1212lamps" and mode ~= "los" and mode ~= "slaps" and mode ~= "slaprange" then return end

local function say(fmt, ...) print("zzround: " .. string.format(fmt, ...)) end
local t0, step = nil, 0
local nextProbe, lifted, lastProbeY = 0, false, nil -- (the dunk proof's leap probe)
local truck
local watched = {} -- keys of thrown items whose height is logged

local function groundUnder(p)
  local hit = physics.raycast(Vec(p.x, p.y + 0.3, p.z), Vec(0, -1, 0), 40)
  return hit and hit.pos and hit.pos.y or nil
end
local function logItems(when)
  for _, p in ipairs(shared.cb.allPickups and shared.cb.allPickups() or {}) do
    if watched[p.key] and p.pos then
      local g = groundUnder(p.pos)
      say("%s: %s at %.2f %.2f %.2f, %.2f m over the floor under it", when, p.key, p.pos.x, p.pos.y, p.pos.z, g and (p.pos.y - g) or -1)
    end
  end
end

-- KHY_OPTION_PROOF=los (G507): you stand 1 m from your base's outer wall facing it, the camera behind you looking through
-- it (see-through on). 3 s: the rival parked 3 m past the wall: out of your character's sight, not drawn ("los: rival out
-- of sight") [4-7]. 9 s: the rival parked 4 m to your side in the open: drawn again ("los: rival in sight") [10-13].
-- 15 s: the rival 5 m behind you in the open: outside your facing cone and the camera's, not drawn [16-19].
if mode == "los" then
  local at, face, nextLos, besideAt
  hook.Add("Think", "cb.proof.round1212", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    if not (me and me.playing() and cb.rivalPark) or cb.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    if step == 0 and t > 1 then
      -- the nearest wall round your spawn
      local p = me.pos()
      local near = 1e9
      for k = 0, 15 do
        local a = k * math.pi / 8
        local d = Vec(math.sin(a), 0, math.cos(a))
        local hit = physics.raycast(p + Vec(0, 1.2, 0), d, 15)
        if hit and hit.pos and (hit.pos - (p + Vec(0, 1.2, 0))):length() < near then near = (hit.pos - (p + Vec(0, 1.2, 0))):length(); face = d end
      end
      face = face or Vec(1, 0, 0)
      at = near < 1e8 and (p + face * (near - 1.0)) or p
      me.teleport(at, face) -- (a direction: player.teleport takes where to face, not a point; QW found it)
      say("facing a wall %.1f m away", near)
      step = 1
    elseif step == 1 and t > 3 then
      -- behind the wall ON THE GROUND (G507, BUILD 92cc6a0dd: the rival was drawn at 4-8 s, high in the picture: the
      -- spot 4 m on can snap to the navmesh on the wall's top, where your eyes do see it). The first spot 4-9 m on whose
      -- navmesh point is the spot itself at your floor's height.
      local park, d = nil, 4.0
      while d <= 9.0 and not park do
        local want = at + face * d
        local n = nav and nav.nearest and nav.nearest(want) or want
        if n and Vec(n.x - want.x, 0, n.z - want.z):length() < 0.7 and math.abs(n.y - at.y) < 0.5 then park = n end
        if not park then d = d + 0.5 end
      end
      cb.rivalPark(park or (at + face * 4.0), face * -1, 6)
      -- (LIST 14 Dec, 15ad44dee "los 3 s ... eye ray blocked, camera ray blocked, los SHOWS it": that line came the same
      -- frame as the park, before los.lua's next check of the rival (every 0.15 s, 0.2 s fade): its answer was still the
      -- one from where the rival stood before, in the open) the first los line comes 0.5 s after a park
      nextLos = t + 0.5
      local r = cb.rival and cb.rival()
      say("rival parked behind the wall: %s, %.1f m on, %.2f m over your floor", park and "on the ground" or "NO ground spot found",
        park and d or 4.0, r and r.pos and (r.pos.y - at.y) or -99)
      step = 2
    elseif step == 2 and t < 9 then
      -- (coordinator 13 Dec: the proof must not hide a real see-through) each second while it is behind the wall: where
      -- the rival is, whether the wall blocks your eyes' ray and the camera's ray to its head, and whether los.lua hides it.
      -- On the ground with both rays blocked and los hidden, yet drawn in the film = a real see-through bug.
      if t >= (nextLos or 0) then
        nextLos = t + 1
        local r = cb.rival and cb.rival()
        if r and r.pos then
          local head = r.pos + Vec(0, 1.6, 0)
          local function blocked(from)
            local d = head - from
            local len = d:length()
            if len < 0.6 then return false end
            local hit = physics.raycast(from + d / len * 0.45, d / len, len - 0.45)
            return hit ~= nil and hit.pos ~= nil and (hit.pos - from):length() < len - 0.3
          end
          local cam = camera and camera.position and camera.position()
          say("los %.0f s: rival at %.1f %.1f %.1f (%.2f m over your floor), eye ray %s, camera ray %s, los %s", t, r.pos.x,
            r.pos.y, r.pos.z, r.pos.y - at.y, blocked(me.pos() + Vec(0, 1.6, 0)) and "blocked" or "OPEN",
            cam and (blocked(cam) and "blocked" or "OPEN") or "-", cb.losHidden and (cb.losHidden("rival") and "hides it" or "SHOWS it") or "-")
        end
      end
    elseif step == 2 and t > 9 then
      -- (BUILD e9955afe5: no "in sight" line: the fixed spot 4 m to one side can be behind another wall) the first spot
      -- 3.5-6 m to either side your eyes' ray reaches at head height
      -- (LIST 14 Dec, 15ad44dee: the rival beside you stood high on the corner wall: rivalPark puts it on the navmesh
      -- point nearest the spot, which there was not on your floor) the spot must be its own navmesh point at your
      -- floor's height, and your eyes' ray must reach that point's head height; then on the side away from the wall
      local eye = me.pos() + Vec(0, 1.6, 0)
      local spot, why = nil, "none clear"
      for _, d in ipairs({ 3, 3.5, 4, 2.5, 5, 6 }) do
        for _, sgn in ipairs({ 1, -1 }) do
          for _, back in ipairs({ 0, 1.5 }) do -- (or a step back from the wall)
            local want = at + Vec(face.z, 0, -face.x) * (d * sgn) - face * back
            local n = nav and nav.nearest and nav.nearest(want) or want
            if not spot and n and Vec(n.x - want.x, 0, n.z - want.z):length() < 0.7 and math.abs(n.y - at.y) < 0.5 then
              local to = n + Vec(0, 1.6, 0) - eye
              if not physics.raycast(eye, to:normalized(), math.max(0.1, to:length() - 0.3)) then
                spot, why = n, string.format("%.1f m, side %d, %.1f m back", d, sgn, back)
              end
            end
          end
        end
      end
      besideAt = spot or (at + Vec(face.z, 0, -face.x) * 4)
      cb.rivalPark(besideAt, face * -1, 6)
      -- (BUILD be78b53e6: "eye ray OPEN, los hides it" all 10-15 s: the spot was 1.5 m back, about 117 deg from where you
      -- faced the wall, past los.lua's CONE of 100 deg each side, so los rightly hid it) you turn half way to it, so it
      -- stands inside your view the way a rival beside you does
      local toR = Vec(besideAt.x - at.x, 0, besideAt.z - at.z)
      if toR:length() > 0.1 then
        local look = (face + toR:normalized()):normalized()
        me.teleport(at, look)
        say("you turn half way to it: it stands %.0f deg off where you face", math.deg(math.acos(math.max(-1, math.min(1, look:dot(toR:normalized()))))))
      end
      nextLos = t + 0.5
      local r = cb.rival and cb.rival()
      say("rival parked beside you in the open (%s): at %.1f %.1f %.1f, %.2f m over your floor", why,
        r and r.pos and r.pos.x or 0, r and r.pos and r.pos.y or 0, r and r.pos and r.pos.z or 0, r and r.pos and (r.pos.y - at.y) or -99)
      step = 3
    elseif step == 3 and t < 15 and t >= (nextLos or 0) then
      -- each second beside you: your eyes' ray to its head and what los.lua says (OPEN + hides it = a real bug)
      nextLos = t + 1
      local r = cb.rival and cb.rival()
      if r and r.pos then
        local eye = me.pos() + Vec(0, 1.6, 0)
        local to = r.pos + Vec(0, 1.6, 0) - eye
        say("los %.0f s beside: eye ray %s, los %s", t, physics.raycast(eye, to:normalized(), math.max(0.1, to:length() - 0.3)) and "blocked" or "OPEN",
          cb.losHidden and (cb.losHidden("rival") and "hides it" or "SHOWS it") or "-")
      end
    elseif step == 3 and t >= 15 then
      if camera and camera.release then pcall(camera.release, 0) end
      cb.rivalPark(at - face * 5, face, 6)
      say("rival parked behind you")
      step = 4
    elseif step == 4 and t > 20 then
      say("los run done")
      step = 5
    end
    -- (G621: 322e12fe7 the spot beside you out of view; 15ad44dee the hold skipped the frame of each los line) 9-15 s,
    -- every frame: a view from behind you, level with your heads, wide enough for both of you
    if step == 3 and t < 15 and besideAt and camera and camera.hold then
      local mid = (at + besideAt) * 0.5
      local apart = Vec(besideAt.x - at.x, 0, besideAt.z - at.z):length()
      pcall(camera.hold, mid - face * (3.5 + apart * 0.6) + Vec(0, 1.7, 0), mid + Vec(0, 1.0, 0), { blend = 0 })
    end
  end)
  print("zz_round1212.lua: line of sight proof (G507)")
  return
end

-- KHY_OPTION_PROOF=slaps (G508c/d, with the rival): 3 s the rival parked 4.5 m ahead, a rocket slap: you dash to it and
-- slap ("slap: p1 rocket slap", then "slap: p1, charge ... sweet spot") [3-5]. 9 s the rival 2 m ahead, a charged leap
-- and a charged slap the moment he leaves the ground: the dunk lands round you ("slap: p1 dunk slap lands") [9-12]. Shop's Fists tab
-- shows both cards: open it at 14 s [14-17].
if mode == "slaps" then
  hook.Add("Think", "cb.proof.round1212", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    if not (me and me.playing() and cb.slapMoveAs and cb.rivalPark) or cb.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    local f = me.facing()
    f = Vec(f.x, 0, f.z):normalized()
    if step == 0 and t > 3 then
      cb.rivalPark(me.pos() + f * 4.5, f * -1, 5)
      say("rocket slap: %s", tostring(cb.slapMoveAs("p1", "rocket")))
      step = 1
    elseif step == 1 and t > 9 then
      cb.rivalPark(me.pos() + f * 2, f * -1, 5)
      -- (the cause of rounds 1-6: rubble_guard.lua took the scripted leap's rise for a throw and stopped it; a script's jump
      -- tells the guard first, as zz_proof does)
      if cb.rubbleGuard then cb.rubbleGuard.jumped() end
      if player.jump then player.jump({ hold = 0.8 }) end
      say("charged leap")
      step = 2
    elseif step == 2 and t > 9.1 then
      -- (PC 12 Dec: at 9.5 s the charged leap was still winding up on the ground, so the dunk said false; round 2: still
      -- false at 12 s, the leap never left the ground in the harness): the dunk slap goes the first frame he is off the
      -- ground (slap.lua's airborne: 0.45 m clear). Each 0.25 s a line says how high the feet are and what the jump
      -- charge reads, so the log shows why a leap stays down; still down at 10.5 s, a push straight up (6 m/s, about
      -- 1.8 m) puts him in the air, so the dunk slap itself is filmed either way ("lifted" in its line)
      local up = cb.slapAirborne and cb.slapAirborne("p1")
      if now >= (nextProbe or 0) then
        nextProbe = now + 0.25
        local g = physics.raycast(me.pos() + Vec(0, 0.1, 0), Vec(0, -1, 0), 3.0)
        local k, kind
        if player.jumpCharge then k, kind = player.jumpCharge() end
        -- (PC round 3: still on the ground) what could hold the jump back, read each probe: player.still (a menu has
        -- the sticks), player.noJump, and whether a jump is winding up at all
        local still = player.still and player.still() or false
        local noJump = player.noJump and player.noJump() or false
        -- (PC round 3: "squat" for 2.25 s, past the 1.5 s a squat may last: the walk's own update never ran on it) what
        -- else holds the body: a vehicle (player.riding), a slide (player.slide), and where the feet are (a moved body)
        local riding = player.riding and player.riding() or nil
        local slid = player.slide and player.slide() or nil
        local at = me.pos()
        -- (PC round 4: riding nil, slide nil, the squat ended and no leap) what else drives the body: a walk-up
        -- (player.standing), a swing (player.swinging), knocked down (player.down, read only), and
        -- how far the body moved up since the last probe (a take-off that the physics swallowed shows as 0)
        local standing = player.standing and player.standing() or nil
        local swinging = player.swinging and player.swinging() or nil
        local downNow = player.down and player.down() or nil
        local rise = lastProbeY and (at.y - lastProbeY) or 0
        lastProbeY = at.y
        say("leap probe %.2f s: feet %.2f m over the ground, jump charge %s %s, still %s, noJump %s, riding %s, slide %s, at %.2f %.2f %.2f, up %.3f m, walk-up %s, swinging %s, down %s, rise stops by the rubble guard %s",
          t, g and (g.distance - 0.1) or -1, tostring(k), tostring(kind), tostring(still), tostring(noJump), tostring(riding),
          tostring(slid), at.x, at.y, at.z, rise, tostring(standing), tostring(swinging), tostring(downNow),
          tostring(cb.rubbleGuard and cb.rubbleGuard.held))
      end
      -- still down at 10.5 s: a plain tap jump (player.push is flat only, round 2's push up did nothing), once
      if not up and not lifted and t > 10.5 then
        lifted = player.jump ~= nil
        if cb.rubbleGuard then cb.rubbleGuard.jumped() end
        if lifted then player.jump() end
        say("the leap stayed on the ground: a plain jump now (%s)", tostring(lifted))
      end
      if up or t > 12 then
        say("dunk slap: %s (in the air %s at %.2f s%s)", tostring(up and cb.slapMoveAs("p1", "dunk")), tostring(up), t,
          lifted and ", lifted" or "")
        step = 3
      end
    elseif step == 3 and t > 14 then
      if cb.openMenu then cb.openMenu(me, true) end
      say("shop open: Fists tab has the Rocket and Dunk cards")
      step = 4
    elseif step == 4 and t > 18 then
      if cb.openMenu then cb.openMenu(me, false) end
      say("slaps run done")
      step = 5
    end
  end)
  print("zz_round1212.lua: rocket and dunk slap proof (G508)")
  return
end

-- KHY_OPTION_PROOF=slaprange (G569, PC round 4: the slaps run aims at nobody, so no "palm came" line): the rival parked
-- face to face at 0.55, 0.70, 0.85, 1.00 and 1.15 m (chest to chest), one charged slap each (0.5 s held), 4 s apart,
-- KHY_OPTION_SLAP_SLOP=0 for the before. Each slap logs "slap: p1 ... a miss" or a hit, a miss also "the palm came X cm";
-- "zzround: slap range d m: hit/miss" sums it. Run it with the rival: KHY_OPTION_PROOF=slaprange KHY_OPTION_LEVEL=ring
-- KHY_OPTION_RIVAL=1, about 30 s; films [5-27] side on.
if mode == "slaprange" then
  local GAPS = { 0.55, 0.70, 0.85, 1.00, 1.15 }
  local n, nextAt, watching = 0, nil, nil
  local hits = {} -- gap index -> who the palm touched ("-" a miss)
  -- (PC round 6: every range a miss and no "palm came" line, so the slap saw nobody near) each slap also logs what the
  -- touch test had: the rival's capsules (how many, its head), and the closest the drawn hand came to anyone's skin
  local near = nil -- {gap, who, zone} the closest the hand came this slap
  hook.Add("CbSlap", "cb.proof.slaprange", function(_, _, _, _, _, who, info)
    if watching and who == "p1" and info and info.hits then
      hits[watching] = "-" -- (a miss leaves the table empty)
      for k in pairs(info.hits) do hits[watching] = k end
    end
  end)
  hook.Add("Think", "cb.proof.slaprange.hand", function()
    local cb = shared.cb
    if not (watching and cb and cb.nearestBody and player.bone) then return end
    local hand = player.bone("hand_r")
    local b = hand and cb.nearestBody(hand, "p1")
    if b and (not near or b.gap < near.gap) then near = b end
  end)
  hook.Add("Think", "cb.proof.slaprange", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    if not (me and me.playing() and cb.slapAs and cb.rivalPark) or cb.inSetup then return end
    local now = khy.time()
    if not t0 then
      t0 = now
      -- open ground (BUILD 12 Dec: at 0.85 m the rival stood 36 deg off the aim; nav.nearest moved its spot off a wall
      -- by the spawn): 4 m out of your base's gate, facing out into the arena
      local b = cb.bases and cb.bases[me.team]
      if b and b.gate and b.gate.pos and b.gate.out then
        local out = Vec(b.gate.out.x, 0, b.gate.out.z):normalized()
        me.teleport(b.gate.pos + out * 4, out)
        say("slap range: out of the gate on open ground, facing %.2f %.2f", out.x, out.z)
      end
    end
    nextAt = nextAt or now + 4
    if now < nextAt then return end
    if watching then
      local h = hits[watching]
      say("slap range %.2f m: %s; the hand came %s", GAPS[watching], h == nil and "no slap seen" or h == "-" and "miss" or ("hit " .. tostring(h)),
        near and string.format("%.1f cm from %s's %s", near.gap * 100, tostring(near.who), tostring(near.zone)) or "near nobody (no capsules?)")
      watching = nil
    end
    n = n + 1
    if n > #GAPS then
      say("slap range run done")
      nextAt = math.huge
      return
    end
    -- (BUILD 12 Dec: misses at every range, the hand 14-63 cm off the chest. The slap goes the camera's way (slap.lua
    -- aimDir), not the body's: the rival now parks along that, where the slap is sent)
    local f = cb.slapAim and cb.slapAim("p1") or me.facing()
    f = Vec(f.x, 0, f.z):normalized()
    local asked = me.pos() + f * GAPS[n]
    cb.rivalPark(asked, f * -1, 4)
    -- (the rival walks into its park spot; the slap goes 1 s later so it stands there)
    timer.Simple(1.0, function()
      watching = n
      near = nil
      local r = cb.rival and cb.rival()
      local boxes = cb.hurtboxes and cb.hurtboxes("rival")
      local head = cb.rivalBody and models.bonePosition and models.bonePosition(cb.rivalBody, "head")
      say("slap range %.2f m: rival %.2f m away, slapping; rival capsules %s, its head %s", GAPS[n],
        (r and r.pos) and (r.pos - me.pos()):length() or -1, boxes and tostring(#boxes) or "none",
        head and string.format("%.2f %.2f %.2f (%.2f m from you)", head.x, head.y, head.z, (head - me.pos()):length()) or "none")
      -- where it aims: the slap's way vs where the rival stands, and what the crosshair is on (a body: the arm goes for
      -- that point; none: the blind arc)
      local aim, on = nil, nil
      if cb.slapAim then aim, on = cb.slapAim("p1") end
      local to = (r and r.pos) and Vec(r.pos.x - me.pos().x, 0, r.pos.z - me.pos().z) or nil
      local off = (aim and to and to:length() > 0.01) and math.deg(math.acos(math.max(-1, math.min(1, Vec(aim.x, 0, aim.z):normalized():dot(to:normalized()))))) or -1
      local missBy = (r and r.pos) and Vec(r.pos.x - asked.x, 0, r.pos.z - asked.z):length() or -1
      say("slap range %.2f m: the rival stands %.0f cm off its asked spot; aim %.0f deg off the rival; the crosshair is on %s", GAPS[n], missBy * 100, off,
        on and string.format("%s's %s at height %.2f", tostring(on.who), tostring(on.zone), on.pos.y) or "no body (blind arc)")
      cb.slapAs("p1", 0.5)
    end)
    nextAt = now + 4
  end)
  print("zz_round1212.lua: slap range proof (G569)")
  return
end

-- the night lamps run
if mode == "round1212lamps" then
  -- G593 (BUILD be78b53e6 spawn guard: "bad spawn: player at (31.75, 0.15, 3.35): stands inside another body"): the
  -- middle of house 1 can be a wall or the stairs. A spot is clear when no ray at knee, waist or head height meets
  -- anything within 0.6 m of it, from it or from outside in, and floor lies under it (zz_proof.lua clearAt)
  local function clearAt(p)
    for _, y in ipairs({ 0.4, 1.0, 1.6 }) do
      local c = Vec(p.x, p.y + y, p.z)
      for k = 0, 7 do
        local a = k * math.pi / 4
        local d = Vec(math.sin(a), 0, math.cos(a))
        if physics.raycast(c, d, 0.6) or physics.raycast(c + d * 0.9, d * -1, 0.9) then return false end
      end
    end
    return physics.raycast(Vec(p.x, p.y + 0.3, p.z), Vec(0, -1, 0), 1.0) ~= nil
  end
  -- the clear spot nearest the house's middle that is still inside it (0.6 m in from its walls)
  local function clearInside(h, y)
    local mid = Vec(h.x, y, h.z)
    if clearAt(mid) then return mid end
    local hx, hz = h.w / 2 - 0.6, h.d / 2 - 0.6
    for r = 0.5, 4, 0.5 do
      for k = 0, 15 do
        local a = k * math.pi / 8
        local q = mid + Vec(math.sin(a), 0, math.cos(a)) * r
        if math.abs(q.x - h.x) <= hx and math.abs(q.z - h.z) <= hz and clearAt(q) then return q end
      end
    end
    return nil
  end
  hook.Add("Think", "cb.proof.round1212", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    if not (me and me.playing()) or cb.inSetup then return end
    local now = khy.time()
    t0 = t0 or now
    local t = now - t0
    local town = cb.townLayout and cb.townLayout.houses
    local h = town and town[1]
    if step == 0 and t > 4 and h then
      -- out on the street in front of the first house, looking at it
      local front = Vec(h.x, 0.1, h.z) + Vec(0, 0, (h.d / 2 + 5) * (h.z > 0 and -1 or 1))
      me.teleport(front, Vec(h.x, 0, h.z))
      say("by the street lamps at %.1f %.1f, hour %s", front.x, front.z, clock and clock.time and clock.time() or "?")
      step = 1
    elseif step == 1 and t > 10 and h then
      local spot = clearInside(h, 0.15)
      if spot then
        -- look at the middle of the room (along +x when the middle itself was clear, as before)
        local moved = math.abs(spot.x - h.x) + math.abs(spot.z - h.z) > 0.1
        me.teleport(spot, moved and Vec(h.x, 0, h.z) or Vec(h.x + 1, 0, h.z))
        say("inside house 1 at %.1f %.1f (its middle %.1f %.1f)", spot.x, spot.z, h.x, h.z)
      else
        say("inside house 1: no clear spot on its ground floor, stayed on the street")
      end
      step = 2
    elseif step == 2 and t > 16 then
      say("lamps run done")
      step = 3
    end
  end)
  print("zz_round1212.lua: night lamps proof (run with KHY_OPTION_LEVEL=ring KHY_OPTION_HOUR=21)")
  return
end

hook.Add("Think", "cb.proof.round1212", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.summon and cb.equip) or cb.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  local ahead = me.facing()
  ahead = Vec(ahead.x, 0, ahead.z):normalized()
  if step == 0 and t > 3 then
    for _, k in ipairs({ "cyborg", "ninja", "soldier" }) do say("summon %s %s", k, tostring(cb.summon(me.team, k))) end
    cb.equip(me, "pistol", 0)
    cb.useSlot("p1", "weapon")
    step = 1
  elseif step >= 1 and step <= 3 and t > 5 + step then
    say("empty pistol fired (%d): %s", step, tostring(cb.useHeld("p1")))
    step = step + 1
  elseif step == 4 and t > 10 then
    local b = cb.buddiesOf and cb.buddiesOf(me.team)[1]
    if b and b.pos then
      local from = b.pos + Vec(1.5, 0, 0)
      hook.Run("CbSlap", b.pos + Vec(0, 1.1, 0), Vec(-1, 0, 0), 6, 4, 2.5, "rival")
      say("buddy %s slapped from %.1f %.1f", b.id, from.x, from.z)
    else
      say("no buddy to slap")
    end
    step = 5
  elseif step == 5 and t > 14 then
    if cb.rivalPark then cb.rivalPark(me.pos() + ahead * 2, ahead * -1, 14) end
    local r = cb.rival and cb.rival()
    if r and cb.hitFeedback then cb.hitFeedback("rival", r.pos + Vec(0, 1.2, 0), me.pos(), "p1", 0.8) end
    say("you hit the rival: its swear and your taunt")
    step = 6
  elseif step == 6 and t > 18 then
    local r = cb.rival and cb.rival()
    if r and cb.hitFeedback then cb.hitFeedback("p1", me.pos() + Vec(0, 1.2, 0), r.pos, "rival", 0.8) end
    say("the rival hit you: your swear and its taunt")
    step = 7
  elseif step == 7 and t > 23 then
    if cb.rivalPark then cb.rivalPark(me.pos() + ahead * 1.5, ahead * -1, 8) end
    cb.equip(me, "sledgehammer")
    cb.useSlot("p1", "weapon")
    say("sledgehammer swung: %s (look for \"items: p1's sledgehammer hits rival\")", tostring(cb.useHeld("p1")))
    step = 8
  elseif step == 8 and t > 29 then
    local b = cb.bases and cb.bases[me.team]
    if b and b.computer then
      me.teleport(b.computer + Vec(-1.2, 0.1, 0))
      -- a pad of mixed crates: regular, rare (blue), epic and one gold
      local tiers = { "regular", "regular", "regular", "rare", "rare", "epic", "legendary" }
      if cb.fillPad then cb.fillPad(me.team, #tiers) end
      local pad = cb.padCrates and cb.padCrates(me.team) or {}
      for i, c in ipairs(pad) do c.tier = tiers[i] or c.tier end -- (the shop counts by tier; the crates keep their look)
      if cb.openMenu then cb.openMenu(me, true) end
      say("shop open at the computer, pad crates %s", table.concat(tiers, " "))
    else
      say("no computer in your base")
    end
    step = 9
  elseif step == 9 and t > 37 then
    if cb.openMenu then cb.openMenu(me, false) end
    -- thrown at whatever is ahead, then dropped at your feet
    cb.equip(me, "smg")
    cb.useSlot("p1", "weapon")
    watched.smg = true
    say("smg thrown: %s", tostring(cb.dropItem(me, 1)))
    step = 10
  elseif step == 10 and t > 38 then
    cb.equip(me, "grenade", 1)
    cb.useSlot("p1", "tool")
    watched.grenade = true
    say("grenade dropped: %s", tostring(cb.dropItem(me, 0)))
    step = 11
  elseif (step == 11 and t > 39) or (step == 12 and t > 42) or (step == 13 and t > 45) then
    logItems(string.format("%.0f s", t))
    step = step + 1
  elseif step == 14 and t > 46 then
    say("truck ordered %s", tostring(cb.dropVehicle and cb.dropVehicle(me.team, "pickup_truck", me.pos() + ahead * 10)))
    step = 15
  elseif step == 15 and t > 62 then
    for _, v in ipairs(cb.vehicles or {}) do if v.team == me.team then truck = v end end
    if truck then
      cb.rideVehicle(truck)
      local ok, p = pcall(vehicle.paint, truck.id)
      local slots = ok and p and table.concat(p.slots or {}, ",") or "?"
      local m = ok and p and p.main
      say("in the truck %s; paint slots %s, main %s", tostring(truck.id), slots, m and string.format("%.2f %.2f %.2f", m.x, m.y, m.z) or "none")
    else
      say("no truck landed yet")
    end
    step = 16
  elseif step == 16 and t > 80 then
    local p2 = cb.people.p2
    local r = cb.rival and cb.rival()
    say("player 2 %s, team %s (you: %s); rival %s", tostring(p2 and p2.playing()), tostring(p2 and p2.team), tostring(me.team),
      (r and r.pos and r.pos.y > -50) and "still in" or "gone")
    step = 17
  elseif step == 17 and t > 84 then
    -- both jump bars, each under its own crosshair (the stood-in player 2 has no pad to charge with: drawn by the proof)
    if cb.jumpBarProof then cb.jumpBarProof(2, 0.65, "squat", 6); cb.jumpBarProof(1, 0.4, "squat", 6) end
    say("jump bars shown for both players (proof draw), split %s", tostring(cb.count and cb.count() > 1))
    step = 18
  elseif step == 18 and t > 95 then
    say("done")
    step = 19
  end
end)
print("zz_round1212.lua: proof of the 10 Dec lists")
