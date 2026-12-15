-- zz_proof1214.lua: proof runs for rows that needed hands (LIST 14 Dec, the waiting-to-zero push), off otherwise.
-- A "zz1214:" log line for each step; pictures at the times in brackets (s after the match starts).
-- KHY_OPTION_PROOF=stamsprint (G575), arena, no rival: you sprint along the open field 7 s, then walk 4 s, then
--   sprint again: "zz1214: stamina" every 0.5 s (share, tired, speed); the yellow bar under health runs down in about
--   4.5 s and goes orange when empty, you drop to a run, then it fills again                                [1-14]
-- KHY_OPTION_PROOF=edge (G594), Ring, no rival: you stand 6 m inside the map's edge behind your base and walk out:
--   no invisible wall (you pass the old limit), you fall, and under the floor you start again at your base
--   ("bounds: p1 went past the edge ..."); the camera holds from the side of the edge                        [3-14]
-- KHY_OPTION_PROOF=ride4 (G607), Ring, KHY_OPTION_COOP=4, no rival: a pickup ordered for your team lands by the pad;
--   player 1 drives (its Ride button), players 2, 3 and 4 stand beside it and press Y (shared.cb.boardAs): "vehicles.lua:
--   pN rides in the pickup (beside the driver / in the bed)" for all three; the camera holds over the pickup [12-18]
-- KHY_OPTION_PROOF=gloveshop (G553), arena, no rival: 2 regular + 1 rare crate on your pad, gloves ordered at the
--   computer (shared.cb.order, what the shop's Buy does): the crates leave the pad and the gloves come down in front
--   of it ("zz1214: pad before/after"), the camera over the pad [1-9]; then the shop opens on its Fists page with the
--   Gloves card (shared.cb.shopTab) [10-13]
-- KHY_OPTION_PROOF=spots (G565), Ring, no rival: from 2 s the camera stands 15 m over each crate spawn spot in turn,
--   1.5 s each ("zz1214: spot N of M: <name> at x z"), so every logged spot is seen with its concrete pad [2 + 1.5 s each]
-- KHY_OPTION_PROOF=seeoverlap (G418), arena (the default level), no rival: you stand inside your base 1.2 m from one of its corners, the
--   camera held still outside, beyond the corner, so BOTH walls of the corner are between it and you and fade where they
--   overlap; the same view every run (run it again with KHY_SEE_THROUGH_DEPTH=0 for the before) [4-12]
-- KHY_OPTION_PROOF=lobbyflow (G153, G562, G563), KHY_OPTION_LOBBY=1 (no LEVEL: the lobby opens): every lobby row in
--   the log; 3 s Map row to the next map (the lobby table changes, the camera looks down on it) [3-6]; 7 s Team size 3
--   [7-8]; 9 s Start: the players and 3 buddies walk out of the door into the light [9-16]
-- KHY_OPTION_PROOF=doors (Kees 14 Dec: racing-pack garage door, small door, lever), arena, no rival: you stand at the
--   lever inside your base and pull it (what its E does): the garage door rolls up [3-6] and down again [7-9]; a pickup
--   stands behind it, you drive it (Ride), the lever opens the door and the pickup rolls out as the door goes up, the
--   camera outside the gate [11-16]; off again, you open the small person door (E) and walk out through it [18-24].
--   "zz1214: doors" lines name each step and the models loaded ("garage:"/"door:" lines say when one fell back)
-- KHY_OPTION_PROOF=hipsback (G576, Kees 10 Dec 22:23: the tools not really on the hips, the SMG on the back), arena, no
--   rival: on the open field, a pistol (right hip) and a C4 (left hip), both put away, the camera behind you at hip
--   height: standing [3-6], walking away from it [6-11] (they ride the hips, no gap, no float); 12 s an SMG instead of
--   the pistol, put away: on the back, the C4 still on the hip [13-15], walking [15-19]. "zz1214: hipsback" lines name
--   what is held and what is put away
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() and khy.option("proof") ~= "lobbyflow" then return end
local mode = khy.option and khy.option("proof")
if mode ~= "stamsprint" and mode ~= "edge" and mode ~= "ride4" and mode ~= "gloveshop" and mode ~= "lobbyflow" and mode ~= "spots"
  and mode ~= "seeoverlap" and mode ~= "doors" and mode ~= "hipsback" then return end
local function say(fmt, ...) print("zz1214: " .. string.format(fmt, ...)) end
local t0, step = nil, 0
local function clock()
  local now = khy.time()
  t0 = t0 or now
  return now - t0
end

if mode == "stamsprint" then
  local nextLog, dir, lastAt, flipAt, flipped = 0, nil, nil, nil, false
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    if not (me and me.playing() and cb.stamina) or cb.inSetup then return end
    local t = clock()
    if step == 0 then
      -- the open field between the bases (as the knockout proof), facing along it
      player.teleport(Vec(-10, 0, 12), Vec(1, 0, 0))
      dir = Vec(1, 0, 0)
      step = 1
    -- the sprint button held while it sprints (stamina.lua's shared.cb.scriptSprint; BUILD 1bad4bd02: player.steer
    -- fast holds no button, so the bar never drained)
    elseif step == 1 and t > 1 then cb.scriptSprint = { p1 = true }; player.steer(dir, { fast = true, toWall = true }); say("sprint"); step = 2
    elseif step == 2 and t > 8 then cb.scriptSprint = nil; player.steer(dir, { slow = true, toWall = true }); say("walk"); step = 3
    elseif step == 3 and t > 12 then cb.scriptSprint = { p1 = true }; flipAt = t; say("sprint again"); step = 4
    elseif step == 4 and t > 15 then cb.scriptSprint = nil; player.steer(nil); say("stamsprint run done"); step = 5 end
    -- back and forth along 20 m of the field every 2.5 s (a straight 7 s sprint reached the blue base)
    if (step == 2 or step == 4) and t >= (flipAt or 0) then
      flipAt = t + 2.5
      if flipped then dir = dir * -1 end
      flipped = true
      player.steer(dir, { fast = true, toWall = true })
    end
    if step >= 2 and step <= 4 and t >= nextLog then
      nextLog = t + 0.5
      local share, tired = cb.stamina("p1")
      local p = me.pos()
      local speed = lastAt and Vec(p.x - lastAt.x, 0, p.z - lastAt.z):length() / 0.5 or 0
      lastAt = p
      say("stamina %.1f s: %.2f, tired %s, speed %.1f m/s", t, share or -1, tostring(tired), speed)
    end
  end)
  print("zz_proof1214.lua: stamina sprint proof (G575)")
  return
end

if mode == "hipsback" then
  local dir = Vec(1, 0, 0)
  local function bagLine()
    local b = shared.cb.itemBag and shared.cb.itemBag.p1 or {}
    return string.format("weapon %s, tool %s, active %s, put away %s", b.weapon and b.weapon.key or "-", b.tool and b.tool.key or "-",
      tostring(b.active), tostring(b.stowed))
  end
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    if not (me and me.playing() and cb.equip and cb.useSlot) or cb.inSetup then return end
    local t = clock()
    if step == 0 then
      player.teleport(Vec(-10, 0, 12), dir) -- the open field between the bases (as stamsprint)
      step = 1
    elseif step == 1 and t > 1 then
      cb.equip(me, "pistol")
      cb.equip(me, "c4")
      cb.useSlot("p1", "hand") -- both put away: pistol on the right hip, C4 on the left
      say("hipsback: pistol and C4 put away (%s)", bagLine())
      step = 2
    elseif step == 2 and t > 6 then
      player.steer(dir, { slow = true, toWall = true }); say("hipsback: walking away from the camera"); step = 3
    elseif step == 3 and t > 11 then
      player.steer(nil); step = 4
    elseif step == 4 and t > 12 then
      cb.equip(me, "smg")
      cb.useSlot("p1", "hand")
      say("hipsback: an SMG instead, put away: on the back (%s)", bagLine())
      step = 5
    elseif step == 5 and t > 15 then
      player.steer(dir, { slow = true, toWall = true }); say("hipsback: walking with the SMG on the back"); step = 6
    elseif step == 6 and t > 19 then
      player.steer(nil)
      if camera and camera.release then pcall(camera.release) end
      say("hipsback done")
      step = 7
    end
    if step >= 2 and step <= 6 and camera and camera.hold then -- behind you, a little to the right, at hip height
      local p = me.pos()
      pcall(camera.hold, p - dir * 2.2 + Vec(-dir.z, 0, dir.x) * 0.5 + Vec(0, 1.2, 0), p + Vec(0, 0.95, 0), { blend = 0 })
    end
  end)
  print("zz_proof1214.lua: hips and back proof (G576)")
  return
end

if mode == "edge" then
  local edge, out, nextLog = nil, nil, 0
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    local b = cb and cb.bases and me and cb.bases[me.team]
    if not (me and me.playing() and b and b.gate) or cb.inSetup then return end
    local t = clock()
    if step == 0 and t > 1 then
      -- behind your base, away from the middle: the last metre of ground, 2 m steps out to 400 m
      out = Vec(-b.gate.out.x, 0, -b.gate.out.z):normalized()
      local from = Vec(b.centre.x, 0, b.centre.z)
      local last = nil
      for d = 0, 400, 2 do
        local p = from + out * d
        local hit = physics.raycast(Vec(p.x, 60, p.z), Vec(0, -1, 0), 120)
        if hit and hit.pos and hit.pos.y > -2 then last = p elseif last then break end
      end
      if not last then say("no edge found behind the %s base", me.team); step = 9; return end
      edge = last
      me.teleport(edge - out * 6, out)
      say("6 m inside the edge at %.1f %.1f (behind the %s base), walking out", edge.x, edge.z, me.team)
      step = 1
    elseif step == 1 and t > 2 then
      -- the fall off the edge is the point of the run: the test-run fall guard leaves it alone (BUILD 1bad4bd02: the
      -- wanted fall was counted as bad, exit 3); bounds.lua's respawn at the base is still checked
      if player.mayFall then player.mayFall(true) end
      player.steer(out, { toWall = true })
      step = 2
    elseif step == 2 and t > 16 then
      player.steer(nil)
      if player.mayFall then player.mayFall(false) end
      say("edge run done")
      step = 3
    end
    if edge and step >= 1 and step <= 2 then
      if camera and camera.hold then
        local side = Vec(-out.z, 0, out.x)
        pcall(camera.hold, edge + side * 9 - out * 3 + Vec(0, 3, 0), edge + out * 1 + Vec(0, -1, 0), { blend = 0 })
      end
      if t >= nextLog then
        nextLog = t + 0.5
        local p = me.pos()
        say("at %.1f %.1f %.1f, %.1f m past the edge", p.x, p.y, p.z, (Vec(p.x, 0, p.z) - edge):dot(out))
      end
    end
  end)
  print("zz_proof1214.lua: map edge proof (G594)")
  return
end

if mode == "doors" then
  local v, gar, out, into, side, lever, toDoor = nil, nil, nil, nil, nil, nil, nil
  local function hold(eye, at) if camera and camera.hold then pcall(camera.hold, eye, at, { blend = 0 }) end end
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    local b = cb and cb.bases and me and cb.bases[me.team]
    if not (me and me.playing() and b and b.garage and b.gate and cb.garage and cb.door and cb.dropVehicle) or cb.inSetup then return end
    local t = clock()
    local team = me.team
    if step == 0 then
      gar, out = b.garage, b.gate.out
      into, side = out * -1, Vec(-out.z, 0, out.x)
      lever = cb.garage.leverAt(team)
      local floor = gar.pos.y - gar.size.y / 2
      -- (1.8: clear of a prop the lever stands on; and 1 m toward the door, out of the camera's line to the lever: BUILD
      -- 4e75014fb G835, the lever was seen through your own faded body)
      toDoor = Vec(gar.pos.x - lever.x, 0, gar.pos.z - lever.z)
      toDoor = toDoor:length() > 0.1 and toDoor:normalized() or side
      player.teleport(Vec(lever.x, floor + 0.1, lever.z) + into * 1.8 + toDoor * 1.0, out)
      cb.dropVehicle(team, khy.option("vkey") or "pickup_truck", b.pad.centre)
      -- the drone up too, so the buddy cards, the drone's (4) and the vehicle's (5, while you drive) are on screen
      -- together [11-16] (Kees 14 Dec 16:02 portraits)
      if cb.launchDrone then cb.launchDrone(team, Vec(lever.x, floor + 3, lever.z) + into * 3, me.id) end
      say("doors: you at the lever (%.1f %.1f %.1f), a pickup ordered", lever.x, lever.y, lever.z)
      step = 1
    elseif step == 1 and t > 3 then cb.garage.set(team, true); say("doors: lever pulled, the garage rolls up"); step = 2
    elseif step == 2 and t > 7 then cb.garage.set(team, false); say("doors: lever pulled, the garage rolls down"); step = 3
    elseif step == 3 and t > 9.5 then
      v = cb.vehicles and cb.vehicles[#cb.vehicles]
      if v and vehicle.state(v.id) then
        -- behind the door, facing out, 5 m back
        local floor = gar.pos.y - gar.size.y / 2
        local spot = Vec(gar.pos.x, floor + 0.6, gar.pos.z) + into * 5
        vehicle.reset(v.id, spot, math.deg(math.atan(out.x, out.z)))
        player.teleport(spot + side * 1.8, out)
        say("doors: the pickup behind the garage door at %.1f %.1f", spot.x, spot.z)
        step = 4
      elseif t > 14 then say("doors: no pickup landed (vkey?)"); step = 9 end
    elseif step == 4 and t > 10.5 then cb.rideVehicle(v); say("doors: you drive it (Ride)"); step = 5
    elseif step == 5 and t > 11.5 then
      cb.garage.set(team, true)
      cb.autoDrive = { throttle = 0.5, steer = 0, till = khy.time() + 3.5 }
      say("doors: the lever opens the garage and the pickup drives out")
      step = 6
    elseif step == 6 and t > 16 then
      local s = vehicle.state(v.id)
      local past = s and ((s.pos.x - gar.pos.x) * out.x + (s.pos.z - gar.pos.z) * out.z) or -99
      say("doors: the pickup is %.1f m out past the garage door (open %s)", past, tostring(cb.garage.isOpen(team)))
      cb.getOffAs()
      step = 7
    elseif step == 7 and t > 17.5 then
      local dp = cb.door.pos(team)
      player.teleport(Vec(dp.x, gar.pos.y - gar.size.y / 2 + 0.1, dp.z) + into * 1.6, out)
      say("doors: you inside, at the small door")
      step = 8
    elseif step == 8 and t > 18.5 then cb.door.set(team, true); say("doors: E opens the small door"); step = 81
    elseif step == 81 and t > 20 then player.steer(out, { slow = true }); say("doors: you walk out through it"); step = 82
    elseif step == 82 and t > 23 then
      player.steer(nil)
      local p, dp = me.pos(), cb.door.pos(team)
      say("doors: you are %.1f m outside the small door", (p.x - dp.x) * out.x + (p.z - dp.z) * out.z)
      say("doors run done")
      step = 9
    end
    if not gar then return end
    local floor = gar.pos.y - gar.size.y / 2
    if step <= 3 then
      -- inside, behind you at the lever: the lever and the garage door in one view
      -- (from the lever's far side, away from the door and from you: nothing between the camera and the lever; looking
      -- between the lever and the door's middle)
      -- (G835 FAIL on 64bfb2a0a: from 2.9 m off the lever was a few pixels at the frame's edge, faded with its prop. Now a
      -- close-up: 1.5 m in front of the lever, a little above it, the lever in the middle and the door's edge beside it)
      -- (G835 PARTIAL on dcd9e5c32: at 5 s your own hand, reaching for the lever from the door side, came between the
      -- camera and the lever. The camera now looks from the side away from you and the door, so your arm is behind it)
      -- (G835 PARTIAL on a00c71acb: the thrown knob left the frame, and the door was never in the picture) the lever a
      -- little further off, looking at its middle; 0.6 s after each throw (3 s up, 7 s down) the door itself from inside
      local t = clock()
      local doorView = (t > 3.6 and t < 7) or (t > 7.6 and step == 3)
      if doorView then
        hold(Vec(gar.pos.x, floor + 2.6, gar.pos.z) + into * 6 + side * 1.5, Vec(gar.pos.x, floor + 1.6, gar.pos.z))
      else
        hold(lever + into * 1.3 - toDoor * 1.6 + Vec(0, 0.6, 0), lever + Vec(0, 0.15, 0))
      end
    elseif step <= 7 then
      -- outside the gate, off to the side: the door rolling up and the pickup coming through it
      hold(Vec(gar.pos.x, floor, gar.pos.z) + out * 9 + side * 5 + Vec(0, 3, 0), Vec(gar.pos.x, floor + 1.2, gar.pos.z))
    else
      local dp = cb.door.pos(team)
      hold(Vec(dp.x, floor, dp.z) + out * 6 + side * 3 + Vec(0, 2.5, 0), Vec(dp.x, floor + 1.2, dp.z))
    end
  end)
  print("zz_proof1214.lua: garage door, lever and small door proof (Kees 14 Dec doors)")
  return
end

if mode == "ride4" then
  local v = nil
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    local b = cb and cb.bases and me and cb.bases[me.team]
    if not (me and me.playing() and b and cb.dropVehicle and cb.boardAs) or cb.inSetup then return end
    local t = clock()
    if step == 0 and t > 2 then
      cb.dropVehicle(me.team, khy.option("vkey") or "pickup_truck", b.pad.centre)
      say("a pickup ordered for %s", me.team)
      step = 1
    elseif step == 1 then
      v = cb.vehicles and cb.vehicles[#cb.vehicles]
      if v and vehicle.state(v.id) then
        local s = vehicle.state(v.id)
        local right = s.right or Vec(1, 0, 0)
        local fwd = s.forward or Vec(0, 0, 1)
        me.teleport(s.pos - right * 1.8, right)
        for i = 2, 4 do
          local q = cb.people["p" .. i]
          if q and q.playing() then q.teleport(s.pos + right * 1.8 + fwd * (i - 3) * 1.2, right * -1) end
        end
        say("landed: you and players 2-4 beside it")
        step = 2
      end
    elseif step == 2 and t > 10 then
      cb.rideVehicle(v)
      say("player 1 gets on (its Ride button)")
      step = 3
    elseif step >= 3 and step <= 5 and t > 11 + (step - 3) * 0.6 then
      local pid = "p" .. (step - 1)
      local q = cb.people[pid]
      if q and q.playing() then cb.boardAs(pid); say("%s presses Y beside it", pid) else say("%s not in the game (KHY_OPTION_COOP=4?)", pid) end
      step = step + 1
    elseif step == 6 and t > 14 then
      local n = 0
      for i = 2, 4 do if cb.inVehicle and cb.inVehicle("p" .. i) then n = n + 1 end end
      say("riding along: %d of 3 (driver %s)", n, tostring(cb.inVehicle and cb.inVehicle("p1")))
      step = 7
    end
    if v and step >= 2 and camera and camera.hold then
      local s = vehicle.state(v.id)
      if s then pcall(camera.hold, s.pos + (s.right or Vec(1, 0, 0)) * 6 - (s.forward or Vec(0, 0, 1)) * 4 + Vec(0, 4.5, 0), s.pos + Vec(0, 1, 0), { blend = 0 }) end
    end
  end)
  print("zz_proof1214.lua: four in the pickup proof (G607)")
  return
end

if mode == "gloveshop" then
  local held = false
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    if not (me and me.playing() and cb.fillPad and cb.order and cb.padInfo) or cb.inSetup then return end
    local t = clock()
    if step == 0 and t > 1 then
      local a = cb.fillPad(me.team, 2)
      local r = cb.fillPad(me.team, 1, "rare")
      say("pad before: %d regular + %d rare put, %d free", a, r, (cb.padInfo(me.team)))
      step = 1
    elseif step == 1 and t > 3 then
      local ok = cb.order(me.team, "gloves")
      say("gloves ordered at the computer: %s", tostring(ok))
      step = 2
    elseif step == 2 and t > 9 then
      say("pad after: %d free; wearing %s", (cb.padInfo(me.team)), tostring(cb.wearing and cb.wearing("p1")))
      -- BUILD 18d740028 ("the shop open on the Fists page: false"): items.lua shuts the shop of anyone more than 3.2 m
      -- from their computer, and you stood at the start. Now you stand 1.2 m in front of it first, facing it.
      local b = cb.bases and cb.bases[me.team]
      if b and b.computer then
        local c = b.computer
        local toMid = Vec(b.centre.x - c.x, 0, b.centre.z - c.z)
        toMid = toMid:length() > 0.1 and toMid:normalized() or Vec(0, 0, 1)
        -- the first side of the desk (toward the base's middle, then round) with nothing within 0.5 m at knee, waist
        -- and head height, from the spot or from outside in, and ground under it
        local function clear(p)
          for _, h in ipairs({ 0.4, 1.0, 1.6 }) do
            local q = p + Vec(0, h, 0)
            for k = 0, 7 do
              local d = Vec(math.sin(k * math.pi / 4), 0, math.cos(k * math.pi / 4))
              if physics.raycast(q, d, 0.5) or physics.raycast(q + d * 0.8, d * -1, 0.8) then return false end
            end
          end
          return physics.raycast(p + Vec(0, 0.3, 0), Vec(0, -1, 0), 1.0) ~= nil
        end
        local base0 = math.atan(toMid.x, toMid.z)
        local dir = toMid
        for k = 0, 7 do
          local a = base0 + k * math.pi / 4
          local d = Vec(math.sin(a), 0, math.cos(a))
          if clear(Vec(c.x, 0, c.z) + d * 1.2) then dir = d; break end
        end
        me.teleport(Vec(c.x, 0, c.z) + dir * 1.2, dir * -1)
        local mp = me.pos()
        say("at the computer: %.1f m from it", Vec(mp.x - c.x, 0, mp.z - c.z):length())
      end
      step = 21
    elseif step == 21 and t > 9.3 then
      if cb.openMenu then cb.openMenu(me, true) end
      step = 3
    elseif step == 3 and t > 9.8 then
      say("the shop open on the Fists page: %s", tostring(cb.shopTab and cb.shopTab(me, "Fists")))
      step = 4
    elseif step == 4 and t > 13 then
      if cb.openMenu then cb.openMenu(me, false) end
      say("gloveshop run done")
      step = 5
    end
    -- BUILD 1bad4bd02 (SKIP: the camera never showed the pad): 0.5-9 s the camera holds over your pad, from the front
    -- of it, so the crates leaving and the gloves coming down are in view; the shop (9-13 s) has its own view
    local b = cb.bases and cb.bases[me.team]
    if b and b.pad and b.pad.centre and t > 0.5 and t < 9 and camera and camera.hold then
      -- (BUILD 18d740028: the gloves were not seen coming down) the view takes in the pad and the spot the supply box
      -- comes down on (crates.lua's lastSupplyAt), from further back the further apart they are
      local c, out = b.pad.centre, b.gate and b.gate.out or Vec(0, 0, 1)
      local drop = cb.lastSupplyAt and cb.lastSupplyAt[me.team]
      local mid = drop and Vec((c.x + drop.x) / 2, 0, (c.z + drop.z) / 2) or Vec(c.x, 0, c.z)
      local apart = drop and (Vec(drop.x - c.x, 0, drop.z - c.z)):length() or 0
      local back = 6 + apart * 0.8
      -- (BUILD 179adf965: no falling supply box in any picture: it starts 9 m up, over the top of that view) from the
      -- order (3 s) until it is down (about 6 s) the view looks up the box's way and stands further back
      local falling = t >= 3 and t < 6.5
      local lookUp = falling and 4.5 or 0.5
      if falling then back = back + 5 end
      pcall(camera.hold, mid + Vec(out.x, 0, out.z) * back + Vec(0, 5 + apart * 0.4, 0), mid + Vec(0, lookUp, 0), { blend = 0 })
      held = true
    elseif held and t >= 9 and camera and camera.release then
      held = false
      pcall(camera.release, 0)
    end
  end)
  print("zz_proof1214.lua: gloves bought with crates proof (G553)")
  return
end

if mode == "spots" then
  -- G565 (BUILD e9955afe5: about 9 pads could be counted from 110 m up, 12 spots logged; the close pictures of the
  -- rest needed a run each): every spot from close by in one run
  local spots, k, nextAt = nil, 0, 2
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    if not (cb and cb.crateSpots) or cb.inSetup then return end
    local t = clock()
    if t < nextAt then return end
    spots = spots or cb.crateSpots()
    if #spots == 0 then
      if t > 10 then say("no crate spots made"); hook.Remove("Think", "cb.proof1214") end
      nextAt = t + 0.5
      return
    end
    k = k + 1
    if k > #spots then
      if camera and camera.release then pcall(camera.release, 0) end
      say("spots run done: %d spots shown", #spots)
      hook.Remove("Think", "cb.proof1214")
      return
    end
    local sp = spots[k]
    local p = sp.pos
    if camera and camera.hold then pcall(camera.hold, Vec(p.x, 15, p.z + 4), Vec(p.x, 0, p.z), { blend = 0 }) end
    say("spot %d of %d: %s at %.1f %.1f", k, #spots, tostring(sp.team), p.x, p.z)
    nextAt = t + 1.5
  end)
  print("zz_proof1214.lua: crate spawn spots proof (G565)")
  return
end

if mode == "seeoverlap" then
  -- G418 (LIST 14 Dec: the seefilm run showed one wall fading and no spot where two faded walls overlap)
  local spot, eye, look = nil, nil, nil
  hook.Add("Think", "cb.proof1214", function()
    local cb = shared.cb
    local me = cb and cb.people and cb.people.p1
    local b = cb and cb.bases and me and cb.bases[me.team]
    if not (me and me.playing() and b and b.gate) or cb.inSetup then return end
    local t = clock()
    if step == 0 and t > 2 then
      -- the base's own axes: out of its gate, and across; the nearest wall each way from the middle
      local A = Vec(b.gate.out.x, 0, b.gate.out.z):normalized() * -1 -- away from the gate: the back wall
      local B = Vec(-A.z, 0, A.x)
      local c = Vec(b.centre.x, 0, b.centre.z)
      -- (from outside in: a ray from the middle would meet the base's house first) the outer wall's outside face
      local function wallAt(d)
        local from = c + d * 40 + Vec(0, 1.2, 0)
        local hit = physics.raycast(from, d * -1, 40)
        return hit and hit.pos and (Vec(hit.pos.x, 0, hit.pos.z) - c):length() - 0.3 or nil -- (less the wall's thickness)
      end
      local a, bb = wallAt(A), wallAt(B)
      local b2 = wallAt(B * -1)
      if b2 and (not bb or b2 < bb) then B, bb = B * -1, b2 end
      if not (a and bb) then say("seeoverlap: no corner found (walls %s, %s)", tostring(a), tostring(bb)); step = 9; return end
      spot = c + A * (a - 1.2) + B * (bb - 1.2)
      local diag = (A + B):normalized()
      eye = spot + diag * 5.5 + Vec(0, 2.0, 0)
      look = spot + Vec(0, 1.0, 0)
      me.teleport(spot, diag * -1)
      say("seeoverlap: you 1.2 m inside the %s base's corner at %.1f %.1f; camera outside at %.1f %.2f %.1f (walls %.1f and %.1f m from the middle)",
        me.team, spot.x, spot.z, eye.x, eye.y, eye.z, a, bb)
      step = 1
    elseif step == 1 and t > 14 then
      if camera and camera.release then pcall(camera.release, 0) end
      say("seeoverlap run done")
      step = 2
    end
    if step == 1 and eye and camera and camera.hold then pcall(camera.hold, eye, look, { blend = 0 }) end
  end)
  print("zz_proof1214.lua: two faded walls overlapping proof (G418)")
  return
end

if mode == "lobbyflow" then
  hook.Add("Think", "cb.proof1214", function()
    if not (cblobby and cblobby.set and cblobby.options) then return end
    local t = clock()
    -- (it runs in the menu scene now, as players use the lobby: the title menu may be up first) the lobby itself
    if step == 0 and cblobby.isOpen and not cblobby.isOpen() and cblobby.open and t > 0.5 then
      cblobby.open()
      say("lobby opened (scene %s)", tostring(shared.cb and shared.cb.scene))
    end
    if step == 0 and t > 1 then
      for id, v in pairs(cblobby.options() or {}) do say("lobby row %s = %s", tostring(id), tostring(v)) end
      step = 1
    elseif step == 1 and t > 3 then
      cblobby.set("map", 1)
      say("Map row to choice 1")
      step = 2
    elseif step == 2 and t > 7 then
      cblobby.set("rival", 3)
      say("Team size row to choice 3")
      step = 3
    elseif step == 3 and t > 9 then
      if cblobby.start then cblobby.start() end
      say("Start pressed: the walk-out")
      step = 4
    end
  end)
  print("zz_proof1214.lua: lobby flow proof (G153, G562, G563)")
  return
end
