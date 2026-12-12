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
if mode ~= "round1212" and mode ~= "round1212lamps" and mode ~= "los" and mode ~= "slaps" then return end

local function say(fmt, ...) print("zzround: " .. string.format(fmt, ...)) end
local t0, step = nil, 0
local nextProbe, lifted = 0, false -- (the dunk proof's leap probe)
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
  local at, face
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
      me.teleport(at, at + face)
      say("facing a wall %.1f m away", near)
      step = 1
    elseif step == 1 and t > 3 then
      cb.rivalPark(at + face * 4.0, face * -1, 6)
      say("rival parked behind the wall")
      step = 2
    elseif step == 2 and t > 9 then
      cb.rivalPark(at + Vec(face.z, 0, -face.x) * 4, face * -1, 6)
      say("rival parked beside you in the open")
      step = 3
    elseif step == 3 and t > 15 then
      cb.rivalPark(at - face * 5, face, 6)
      say("rival parked behind you")
      step = 4
    elseif step == 4 and t > 20 then
      say("los run done")
      step = 5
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
        say("leap probe %.2f s: feet %.2f m over the ground, jump charge %s %s, still %s, noJump %s, riding %s, slide %s, at %.2f %.2f %.2f",
          t, g and (g.distance - 0.1) or -1, tostring(k), tostring(kind), tostring(still), tostring(noJump), tostring(riding),
          tostring(slid), at.x, at.y, at.z)
      end
      -- still down at 10.5 s: a plain tap jump (player.push is flat only, round 2's push up did nothing), once
      if not up and not lifted and t > 10.5 then
        lifted = player.jump ~= nil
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

-- the night lamps run
if mode == "round1212lamps" then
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
      me.teleport(Vec(h.x, 0.15, h.z), Vec(h.x + 1, 0, h.z))
      say("inside house 1 at %.1f %.1f", h.x, h.z)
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
