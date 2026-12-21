-- luacheck: read globals cb
-- zz_proof.lua: camera for filmed proof runs, off unless asked for.
--
--   KHY_OPTION_PROOF=chase   the camera follows the rival from behind and a
--                            little above its shoulder, looking where it goes,
--                            the way a player would see it (Kees 2026-11-24:
--                            proof videos must look like real play). The
--                            camera eases after the rival's turns instead of
--                            snapping, and logs what the rival does every 5 s.
--
-- Loaded last (zz_) so the rival is there. Normal play never runs it.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

--   KHY_OPTION_PROOF=climb   you (player 1, your own camera) try the red base
--                            the climbing way (Kees 2026-11-24, D45): first a
--                            run and jump at the 4.5 m wall (no grip), then up
--                            a stack of steps against the wall and a jump for
--                            its top: the barbed wire hurts and you fall back.
--                            Run it with KHY_OPTION_RIVAL=0.

local mode = khy.option and khy.option("proof")
-- KHY_OPTION_CAMPOS=1: at 2 s you stand where the PC camera stuck at your shoulder (MVP45: an outer
-- wall 0.9 m behind you); with KHY_OPTION_CAMLOG=1 the log says how far the camera is.
if khy.option and khy.option("campos") then
  local t0 = khy.time()
  hook.Add("Tick", "cb.proof.campos", function()
    if khy.time() - t0 > 2 then player.teleport(Vec(-37, 0, -5.2)); hook.Remove("Tick", "cb.proof.campos") end
  end)
end

-- KHY_OPTION_CAMLOG=1 (any mode, also a plain match): every 5 s, where your
-- camera is against your body, for the PC MVP41 frames at 360 and 600 s where
-- the red player could not be seen behind the rubble. "blocked" = the first
-- solid on the line from the camera to your head, short of the head; "roof" =
-- something solid over your head (buried by pieces).
if khy.option and khy.option("camlog") == "1" then
  timer.Create("cb.proof.camlog", 5, 0, function()
    local me = shared.cb and shared.cb.people and shared.cb.people.p1
    local feet = (me and me.pos and me.pos()) or player.position()
    local cam = camera.position()
    if not (feet and cam) then return end
    local head = feet + Vec(0, 1.6, 0)
    local to = head - cam
    local d = to:length()
    local hit = d > 0.05 and physics.raycast(cam, to:normalized(), d) or nil
    local roof = physics.raycast(head + Vec(0, 2.5, 0), Vec(0, -1, 0), 2.4)
    print(string.format("camlog %.0f s: feet %.1f %.1f %.1f, camera %.1f m away, %s, %s", khy.time(), feet.x, feet.y, feet.z, d,
      hit and string.format("blocked %.1f m from the camera", (hit.pos - cam):length()) or "clear to the head",
      roof and string.format("roof %.1f m over the head", (roof.pos - head).y) or "open sky"))
  end)
end
--   KHY_OPTION_PROOF=knockout  a sweet-spot slap from in front knocks you (player 1)
--                            out at 11 s (after spawn protection): the body falls as a ragdoll and gets
--                            up by itself; the log says how long it lay.
--   KHY_OPTION_PROOF=hammer  you (player 1) walk up to the red outer wall
--                            with a sledgehammer and swing at it: hits 1 to 4
--                            chip and crack it, the 5th bursts it (Kees
--                            2026-11-24 22:47). Run it with KHY_OPTION_RIVAL=0.
--                            KHY_OPTION_VIEWYAW=90 films it from the side.
if mode == "hammer" then
  -- the base whose gate wall faces the sun most (PC MVP24: the red wall's
  -- face was in deep shadow and the film was dark); clock.sun() is the
  -- sky's own sun, red when there is none
  local bases = shared.cb and shared.cb.bases or {}
  local base = bases.red
  local sunTo = clock and clock.sun and clock.sun() or nil
  if sunTo and bases.blue then
    local function lit(b) return b and (b.gate.out.x * sunTo.x + b.gate.out.z * sunTo.z) or -2 end
    if lit(bases.blue) > lit(bases.red) then base = bases.blue end
    print(string.format("proof hammer: sun from %.2f %.2f %.2f; the %s wall faces it most", sunTo.x, sunTo.y, sunTo.z, base == bases.blue and "blue" or "red"))
  end
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (base and me and shared.cb.equip) then
    print("zz_proof.lua: hammer proof needs the red base and items.lua")
    return
  end
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local spot = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8 + out * 1.5
  local t0, step, nextSwing, swings = khy.time(), 0, 0, 0
  -- the hole is open: stop swinging (PC MVP26: it kept swinging at the hole)
  hook.Add("CbWallBurst", "cb.proof.hammer", function() step = 9; print("proof hammer: the wall burst, done") end)
  -- KHY_OPTION_WALK=1 (TASKS 1.36): after the burst, walk out over the broken pieces; the feet's height
  -- is logged (they rise on a piece when the debris is solid to people)
  local walkFrom
  if khy.option and khy.option("walk") == "1" then
    hook.Add("Tick", "cb.proof.hammer.walk", function()
      if step ~= 9 then return end
      walkFrom = walkFrom or khy.time() + 1.0
      local t = khy.time() - walkFrom
      if t < 0 then return end
      if t < 4 then
        player.steer(out * -1) -- into the hole, over the pieces
        if math.floor(t * 4) ~= math.floor((t - 1 / 60) * 4) then
          local p = player.position()
          print(string.format("proof hammer: walking over the rubble, feet at %.2f %.2f %.2f", p.x, p.y, p.z))
        end
      else
        player.steer(nil)
      end
    end)
  end
  -- a work lamp over the spot (PC MVP26: under the PC's sky even the sunniest
  -- wall face filmed almost black); a site floodlight, as a demolition crew has
  if light and light.point then
    light.point { pos = spot + out * 3 + Vec(0, 3.5, 0), color = Vec(1, 0.93, 0.8), intensity = 6, range = 14 }
  end
  hook.Add("Tick", "cb.proof.hammer", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(spot + out * 2.5, out * -1)
      shared.cb.equip(me, "sledgehammer")
      print("proof hammer: walking up to the wall with a sledgehammer")
      -- KHY_OPTION_VIEW=first: filmed from the eyes (TASKS 1.52, the crosshair stays on the aimed spot)
      if khy.option and khy.option("view") == "first" then player.view("first", 0) end
    elseif step == 1 and khy.option and khy.option("equipfirst") == "1" and now < 2.5 then
      -- KHY_OPTION_EQUIPFIRST=1 (TASKS 1.42): stand while the sledge comes up (taken out), then run
    elseif step == 1 then
      player.steer(out * -1)
      if (player.position() - spot):length() < 0.4 or now > (khy.option and khy.option("equipfirst") == "1" and 5 or 3.5) then
        player.steer(nil)
        step, nextSwing = 2, khy.time() + 0.6
        -- KHY_OPTION_VIEWYAW=90: filmed from the side to see the hands on the handle
        -- (degrees round you from the usual view behind; 180 = from the front)
        local yaw = khy.option and tonumber(khy.option("viewyaw") or "")
        if yaw then player.view("third", -8, math.deg(math.atan(-out.x, out.z)) + yaw) end
      end
    elseif step == 2 and khy.time() >= nextSwing then
      -- KHY_OPTION_SWING=overhead: every swing is the alt fire's overhead one; =both: they take turns
      local how = khy.option and khy.option("swing") or nil
      swings = swings + 1
      local over = how == "overhead" or (how == "both" and swings % 2 == 0)
      if not (over and shared.cb.altFire and shared.cb.altFire("p1")) then shared.cb.useHeld("p1") end
      nextSwing = khy.time() + 1.6
    end
  end)
  print("zz_proof.lua: hammer proof")
  return
end
--   KHY_OPTION_PROOF=bazooka you (player 1) stand 14 m out from the red
--                            outer wall with a bazooka and fire both rockets
--                            at it (TASKS 1.34): each flies, goes off where it
--                            hits and breaks the wall. Run it with KHY_OPTION_RIVAL=0.
if mode == "bazooka" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (base and me and shared.cb.equip) then
    print("zz_proof.lua: bazooka proof needs the red base and items.lua")
    return
  end
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local spot = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8 + out * 14
  local t0, step, shots = khy.time(), 0, 0
  hook.Add("Tick", "cb.proof.bazooka", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(spot, out * -1)
      shared.cb.equip(me, "bazooka")
      player.view("third", 4) -- the crosshair on the wall, not the grass in front
      print("proof bazooka: 14 m from the red wall with a bazooka")
    elseif step == 1 and now >= 4 + shots * 2.5 then
      if shared.cb.useHeld("p1") then shots = shots + 1 end
      if shots >= 2 then step = 2 end
    end
  end)
  print("zz_proof.lua: bazooka proof")
  return
end
--   KHY_OPTION_PROOF=menu    you (player 1) stand at the red computer, so a
--                            mouse/key test can press E and pick with Up/Down.
--   KHY_OPTION_PROOF=wire     the camera looks along the red base's outer
--                            wall top from just above: the barbed wire coils.
--   KHY_OPTION_PROOF=layerdraw  two stand-in motorbikes 3 m past you: the left one on the Walls layer
--   (models.spawn{layers}), the right one on none. Both must be drawn solid (CB n115 PC: props on Walls vanished).
if mode == "layerdraw" then
  local bike = models and models.load("models/motorbike_standin.obj")
  local okW, W = pcall(physics.layer, "Walls")
  if not (bike and okW and W ~= 0) then print("zz_proof.lua: layerdraw needs the stand-in bike and a Walls layer"); return end
  local t0, p, made = khy.time(), nil, false
  hook.Add("Tick", "cb.proof.layerdraw", function()
    if khy.time() - t0 < 1 then return end
    p = p or player.position()
    if not made then
      made = true
      models.spawn(bike, { pos = p + Vec(-1.5, 0, -3), layers = W })
      models.spawn(bike, { pos = p + Vec(1.5, 0, -3) })
      print("zz_proof.lua: layerdraw: left bike on Walls (" .. W .. "), right bike on none")
    end
    camera.hold(p + Vec(0, 2.2, 4), p + Vec(0, 0.6, -3), { blend = 0 })
  end)
  return
end

if mode == "wire" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  local w = shared.cb and shared.cb.wires and shared.cb.wires[1]
  if not (base and w) then print("zz_proof.lua: wire proof needs the red base's wire"); return end
  local t0 = khy.time()
  hook.Add("Tick", "cb.proof.wire", function()
    if khy.time() - t0 < 1 then return end
    local out = base.gate.out
    local side = Vec(-out.z, 0, out.x)
    local top = Vec(base.gate.pos.x, w.hi.y, base.gate.pos.z)
    local t = khy.time() - t0
    if t < 6 then -- close, from outside and a little above
      camera.hold(top + out * 3.5 + side * -4 + Vec(0, 1.2, 0), top + side * -9, { blend = 0 })
    else          -- from the ground, 9 m out, as a player sees it; kept out of anything
                  -- solid there (PC MVP26: 12 m out was inside a grey block from 7 s)
      local look = top + side * -6
      local eye = top + out * 9 + side * -6 + Vec(0, -w.hi.y + 1.7, 0)
      if camera.clear then eye = camera.clear(look, eye, { radius = 0.3, rays = 6 }) or eye end
      camera.hold(eye, look, { blend = 0 })
    end
  end)
  print("zz_proof.lua: wire proof")
  return
end
if mode == "menu" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  if not base then print("zz_proof.lua: menu proof needs the red base"); return end
  local t0, done, released = khy.time(), false, false
  hook.Add("Tick", "cb.proof.menu", function()
    if not done and khy.time() - t0 >= 1 then
      done = true
      local c = base.computer
      local away = base.gate.out
      player.teleport(Vec(c.x, 0, c.z) + Vec(-away.z, 0, away.x) * 1.2, Vec(away.z, 0, -away.x))
      print("proof menu: at the red computer")
    end
    -- 2 to 8 s: the camera beside you, looking past your shoulder at the computer's screen (BUILD e9955afe5: from
    -- behind, your body hid the screen); then the camera is yours again (a test pressing E after that sees the menu)
    local t = khy.time() - t0
    if camera and camera.hold and t >= 2 and t < 8 then
      local c, away = base.computer, base.gate.out
      local side = Vec(-away.z, 0, away.x)
      local at = Vec(c.x, 0, c.z)
      camera.hold(at + side * 2.6 + away * 1.6 + Vec(0, 1.7, 0), at + Vec(0, 1.1, 0), { blend = 0 })
    elseif camera and camera.release and t >= 8 and not released then
      released = true
      camera.release(0)
      print("proof menu: camera back to you")
    end
  end)
  print("zz_proof.lua: menu proof")
  return
end
--   KHY_OPTION_PROOF=stow     you take a sledgehammer, put it on your back (G),
--                            walk with it there, and take it out again (TASKS 1.21).
--   KHY_OPTION_PROOF=slottap  you hold a pistol (weapon) and C4 (tool); the log says which slot is in hand each
--                            time it changes, so an input tape of taps on the toolbar slots (phone column, hud.lua)
--                            can be checked: hand = put away, tool / weapon = that one in hand.
-- teams (Kees 2026-12-08: "the enemy team should always have the same amount of characters as the main team"; a 4v4
-- simulation): run with KHY_OPTION_TEAM_SIZE=4. You stand still at your base; every 10 s one line per team: people,
-- CPUs standing, crates on the pad and how much of the base is down. The end line says whether the teams were equal.
if mode == "teams" then
  if not (shared.cb.allies and shared.cb.each) then print("zz_proof.lua: teams proof needs ally.lua"); return end
  local t0, nextAt, most = khy.time(), 0, {}
  -- the camera follows the action from above (BUILD PC n130: it stayed on the idle player, so the other seven never
  -- showed): it looks at the middle of everyone on the map, eased, high enough to see both bases' fronts
  local look
  hook.Add("Tick", "cb.proof.teams.camera", function()
    if not (camera and camera.hold) then return end
    local sum, n = Vec(0, 0, 0), 0
    for _, a in ipairs(shared.cb.allies()) do sum = sum + a.pos; n = n + 1 end
    shared.cb.each(function(p) local at = p.pos(); if at then sum = sum + at; n = n + 1 end end)
    if n == 0 then return end
    local mid = sum * (1 / n)
    look = look and (look + (mid - look) * 0.05) or mid
    camera.hold(look + Vec(0, 34, 26), look, { blend = 0 })
  end)
  hook.Add("Tick", "cb.proof.teams", function()
    local now = khy.time() - t0
    if now < nextAt then return end
    nextAt = now + 10
    local count = {}
    shared.cb.each(function(p) count[p.team] = (count[p.team] or 0) + 1 end)
    if shared.cb.rival and shared.cb.rival().pos then count.blue = (count.blue or 0) + 1 end
    for _, a in ipairs(shared.cb.allies()) do count[a.team] = (count[a.team] or 0) + 1 end
    local parts = {}
    for team in pairs(shared.cb.bases or {}) do
      local n = count[team] or 0
      most[team] = math.max(most[team] or 0, n)
      parts[#parts + 1] = string.format("%s %d on the team, pad %d, base %d%% down", team, n,
        shared.cb.padValue and shared.cb.padValue(team) or 0, math.floor(((shared.cb.demolished or {})[team] or 0) * 100 + 0.5))
    end
    table.sort(parts)
    print(string.format("proof teams: %3.0f s: %s", now, table.concat(parts, "; ")))
    local sizes = {}
    for _, n in pairs(most) do if n > 0 then sizes[n] = true end end
    local k = 0
    for _ in pairs(sizes) do k = k + 1 end
    print(string.format("proof teams: %3.0f s: the teams %s", now, k <= 1 and "are the same size" or "differ in size"))
  end)
  print("zz_proof.lua: teams proof")
  return
end
-- shopbuy (Kees 2026-12-08: no double click, no pad A to buy): you stand at your computer with its menu open and a
-- full pad (run with KHY_OPTION_FILL_PAD=6); an input tape clicks and presses. Each order prints a line.
if mode == "shopbuy" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.openMenu and shared.cb.bases) then print("zz_proof.lua: shopbuy proof needs items.lua"); return end
  local t0, opened, was = khy.time(), false, nil
  hook.Add("Tick", "cb.proof.shopbuy", function()
    local b = shared.cb.bases[me.team]
    if not opened and khy.time() - t0 >= 0.5 and b then
      opened = true
      player.teleport(b.computer + Vec(-1.2, 0.1, 0))
      shared.cb.openMenu(me, true)
      print("proof shopbuy: menu open")
    end
    local now = string.format("pad worth %d, building %s", shared.cb.padValue(me.team), tostring(shared.cb.building(me.team)))
    if now ~= was then was = now; print(string.format("proof shopbuy: %.2f s: %s", khy.time() - t0, now)) end
  end)
  print("zz_proof.lua: shopbuy proof")
  return
end
if mode == "slottap" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.equip and shared.cb.slots) then print("zz_proof.lua: slottap proof needs items.lua"); return end
  local t0, armed, was = khy.time(), false, nil
  hook.Add("Tick", "cb.proof.slottap", function()
    if not armed and khy.time() - t0 >= 1 then
      armed = true
      shared.cb.equip(me, "pistol"); shared.cb.equip(me, "c4", 3)
    end
    local b = shared.cb.slots("p1")
    if not (armed and b) then return end
    local now = b.stowed and "put away" or (b.active or "-")
    if now ~= was then was = now; print(string.format("proof slottap: %.1f s: in hand: %s", khy.time() - t0, now)) end
  end)
  print("zz_proof.lua: slottap proof")
  return
end
if mode == "stow" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.equip and shared.cb.stow) then print("zz_proof.lua: stow proof needs items.lua"); return end
  local t0, step = khy.time(), 0
  hook.Add("Tick", "cb.proof.stow", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1; shared.cb.equip(me, "sledgehammer"); print("proof stow: the sledgehammer in both hands")
    elseif step == 1 and now >= 3 then
      step = 2; shared.cb.stow("p1", true); print("proof stow: on the back")
    elseif step == 2 and now >= 4 then
      step = 3; player.steer(player.facing and player.facing() or Vec(0, 0, -1))
    elseif step == 3 and now >= 6 then
      step = 4; player.steer(nil); shared.cb.stow("p1", false); print("proof stow: taken out again")
    end
  end)
  print("zz_proof.lua: stow proof")
  return
end
--   KHY_OPTION_PROOF=kneewall you (player 1) walk along the outside of the red
--                            wall over two low walls (0.6 m, then 0.45 m: a
--                            panel piece's height) without pressing jump: the
--                            auto vault (the b62 c4throw stall, 2026-11-26).
--                            Run with RIVAL=0.
if mode == "kneewall" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  if not base then print("zz_proof.lua: kneewall proof needs the red base"); return end
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local start = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -4 + out * 4
  for i, h in ipairs({ 0.6, 0.45 }) do
    local across = math.abs(out.x) > math.abs(out.z) and Vec(3, h, 0.25) or Vec(0.25, h, 3) -- across the way (the arena is square)
    physics.box { pos = start + side * (i * 3) + Vec(0, h / 2, 0), size = across,
      color = Vec(0.6, 0.3, 0.25), static = true }
  end
  local t0, step = khy.time(), 0
  hook.Add("Tick", "cb.proof.kneewall", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(start, side)
    elseif step == 1 and now >= 2 then
      local p = player.position()
      if now < 9 and (p - start):dot(side) < 9 then
        player.steer(side)
        if math.floor(now * 4) ~= math.floor((now - 1 / 60) * 4) then
          print(string.format("proof kneewall: %.2f s, %.2f m along, feet up %.2f", now, (p - start):dot(side), p.y))
        end
      else
        step = 2; player.steer(nil)
        print(string.format("proof kneewall: done at %.2f m along", (p - start):dot(side)))
      end
    end
  end)
  print("zz_proof.lua: kneewall proof")
  return
end
--   KHY_OPTION_PROOF=c4throw you (player 1) throw a C4 at the foot of the red
--                            wall from 6 m and set it off: it goes on the wall,
--                            not the grass, and bursts it. Run with RIVAL=0.
-- KHY_OPTION_PROOF=c4ride (TASKS 1.29): a C4 stuck high on the red base's
-- wall; at 5 s another goes off lower down beside it: the stuck one rides the
-- piece it is on (flies and falls with it) instead of staying in the air.
-- Run it with KHY_OPTION_RIVAL=0.
if mode == "c4ride" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  if not (base and shared.cb.plant and shared.cb.boom) then print("zz_proof.lua: c4ride proof needs the red base and items.lua"); return end
  local it = assert(shared.cb.file("items")).c4
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local spot = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8 + out * 7
  local t0, step, face = khy.time(), 0, nil
  hook.Add("Tick", "cb.proof.c4ride", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(spot + side * 6 + out * 4, (out * -1 - side * 0.8):normalized()) -- out of the blast, looking at the spot
      local hit = physics.raycast(spot + Vec(0, 1.8, 0), out * -1, 15)
      if not hit then print("proof c4ride: no wall in front"); step = 9; return end
      face = hit
      shared.cb.plant(hit.pos, hit.normal, it, "proofride")
      print(string.format("proof c4ride: stuck one at %.2f %.2f %.2f", hit.pos.x, hit.pos.y, hit.pos.z))
    elseif step == 1 and now >= 5 then
      step = 2
      local at = face.pos + Vec(0, -0.9, 0) + side * 0.5 + face.normal * 0.1
      print(string.format("proof c4ride: the other goes off at %.2f %.2f %.2f", at.x, at.y, at.z))
      shared.cb.boom(at, it, "p1")
    elseif step == 2 and math.floor(now * 4) ~= math.floor((now - 1 / 60) * 4) and now < 9 then
      for _, c in ipairs(shared.cb.charges or {}) do
        if c.who == "proofride" then
          print(string.format("proof c4ride: %.2f s, the stuck C4 at %.2f %.2f %.2f (%s)", now, c.pos.x, c.pos.y, c.pos.z,
            c.pin and "riding its piece" or "dropped"))
        end
      end
    end
  end)
  print("zz_proof.lua: c4ride proof")
  return
end
--   KHY_OPTION_PROOF=c4face  (Kees 2026-11-26 17:35: the C4 must sit as in the destruction
--                            demo) you stick a C4 on the red outer wall by hand at 3 s and
--                            throw one at it from 6 m at 6 s; from 9 s you stand 2 m off,
--                            to one side, looking at them: back on the wall, front out,
--                            a red blink every 0.8 s. At 13 s you set them off: an arming
--                            beep, 0.7 s of fast beeps and blinks, the blast. Run with
--                            KHY_OPTION_RIVAL=0.
if mode == "c4face" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (base and me and shared.cb.equip) then print("zz_proof.lua: c4face proof needs the red base and items.lua"); return end
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local wall = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8
  local t0, step = khy.time(), 0
  hook.Add("Tick", "cb.proof.c4face", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(wall + out * 1.6, out * -1)
      shared.cb.equip(me, "c4")
    elseif step == 1 and now < 3 then
      player.view("third", 0)
    elseif step == 1 and now >= 3 then
      step = 2; shared.cb.useHeld("p1")
      print("proof c4face: stuck one on by hand")
    elseif step == 2 and now >= 4 then
      step = 3
      player.teleport(wall + out * 6 + side * 1.2, out * -1)
      shared.cb.equip(me, "c4")
    elseif step == 3 and now < 6 then
      player.view("third", -4)
    elseif step == 3 and now >= 6 then
      step = 4; shared.cb.useHeld("p1")
      print("proof c4face: threw one")
    elseif step == 4 and now >= 9 then
      step = 5
      player.teleport(wall + out * 2.2 + side * -1.6, (out * -1 + side * 0.9):normalized())
    elseif step == 5 and now < 13 then
      player.view("third", -8)
    elseif step == 5 and now >= 13 then
      step = 6; shared.cb.detonate("p1")
    end
  end)
  print("zz_proof.lua: c4face proof")
  return
end
if mode == "c4throw" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (base and me and shared.cb.equip) then print("zz_proof.lua: c4throw proof needs the red base and items.lua"); return end
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local spot = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8 + out * 6
  local nearDone = false
  local walkTry -- the walk through the hole: walking, then crouching (TASKS 1.36)
  local t0, step, walkAt = khy.time(), 0, math.huge
  hook.Add("Tick", "cb.proof.c4throw", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(spot, out * -1)
      shared.cb.equip(me, "c4")
      player.view("third", -14) -- the crosshair on the grass just in front of the wall
    elseif step == 1 and now < 4 then
      player.view("third", -14) -- held until the throw (PC MVP24: the camera came back level and it flew high)
    elseif step == 1 and now >= 4 then
      step = 2; shared.cb.useHeld("p1")
    elseif step == 2 and now >= 6.5 and not nearDone and khy.option and khy.option("near") == "1" then
      -- KHY_OPTION_NEAR=1 (TASKS 1.29): stand 2.5 m from the charge when it goes off: the blast throws you as a ragdoll
      nearDone = true
      player.teleport(spot - out * 3.5, out * -1)
    elseif step == 2 and now >= 7 then
      -- only once it is stuck (cloud 2026-11-28: at a few frames a second the throw was still in the air at 7 s,
      -- nothing went off and the walk hit a whole wall)
      if (shared.cb.detonate("p1") or 0) > 0 then step = 3; walkAt = now + 3 end
    elseif step == 3 and now >= walkAt and khy.option and khy.option("walk") == "1" then
      -- KHY_OPTION_WALK=1 (TASKS 1.36): walk through the hole over the broken pieces and on 4 m out
      -- the other side (the rubble thread: stopping in the hole and turning on the spot swung the
      -- legs through the pieces); the feet's height is logged (they rise on a piece when the
      -- debris is solid to people)
      -- Kees 2026-11-26 18:54: a badly thrown C4 makes a small hole; that is not a bug. Walk at it
      -- (the body ducks by itself under a low top), and when no headway is made for 1.5 s crouch;
      -- the body goes down to a crawl by itself where a crouch doesn't fit. Only stuck while
      -- crawling counts as a failure.
      local past = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8 - out * 4
      local to = past - player.position()
      to = Vec(to.x, 0, to.z)
      walkTry = walkTry or { best = to:length(), at = now, stage = "walking" }
      if to:length() < walkTry.best - 0.1 then walkTry.best, walkTry.at = to:length(), now end
      local g = player.gesture and player.gesture() or {}
      local posture = (g.crawl or 0) > 0.5 and "crawling" or (g.crouch or 0) > 0.5 and "crouched" or "upright"
      if now - walkTry.at > 1.5 and to:length() > 0.3 then
        -- a heap of rubble: a player jumps on it (the jump button vaults or climbs what is ahead), twice,
        -- before ducking (2026-11-28 cloud: the upper wall fell into the hole as a 1 m heap; crawling into it stuck)
        if walkTry.stage == "walking" or (walkTry.stage == "jumping" and (walkTry.jumps or 0) < 2) then
          walkTry.stage, walkTry.at, walkTry.jumps = "jumping", now, (walkTry.jumps or 0) + 1
          player.jump()
          print(string.format("proof c4throw: no headway for 1.5 s (%s), %.1f m to go: jump %d", posture, to:length(), walkTry.jumps))
        elseif walkTry.stage == "jumping" then
          walkTry.stage, walkTry.at = "crouching", now
          player.crouch(true)
          print(string.format("proof c4throw: no headway for 1.5 s walking (%s), %.1f m to go: crouch", posture, to:length()))
        elseif posture == "crawling" and walkTry.stage ~= "crawling" then
          walkTry.stage, walkTry.at = "crawling", now -- the crawl gets its own 4 s to make headway
        elseif now - walkTry.at > 4 then
          print(string.format("proof c4throw: FAIL stuck in the hole even %s, %.1f m to go", posture, to:length()))
          step = 4; player.steer(nil); player.crouch(false)
          return
        end
      end
      if now < walkAt + 60 and to:length() > 0.3 then
        -- toWall: this walk is meant to go into the rubble (BUILD e9955afe5: the spawn guard checked every frame's steer
        -- and failed the run with 202 "stands inside another body" lines while the feet stood on the pieces)
        player.steer(to:normalized(), { toWall = true })
        if math.floor(now * 4) ~= math.floor((now - 1 / 60) * 4) then
          local p = player.position()
          print(string.format("proof c4throw: walking over the rubble (%s, %s), feet at %.2f %.2f %.2f", walkTry.stage, posture, p.x, p.y, p.z))
          -- what is in the way, at the shins, knees, hips, chest and head (rubble that stops the walk)
          local d = to:normalized()
          local seen = {}
          for _, y in ipairs({ 0.15, 0.45, 0.8, 1.2, 1.6 }) do
            local h = physics.raycast(p + Vec(0, y, 0), d, 1.0)
            seen[#seen + 1] = h and string.format("%.1f:%.2f(%s n%.1f,%.1f)", y, h.distance, tostring(h.body), h.normal.x, h.normal.y) or string.format("%.1f:-", y)
          end
          print("proof c4throw: in the way " .. table.concat(seen, " "))
        end
      else
        print(string.format("proof c4throw: %s through the hole (%s), %.1f m short", to:length() <= 0.3 and "PASS" or "FAIL timed out", walkTry.stage, to:length()))
        step = 4; player.steer(nil); player.crouch(false)
      end
    end
  end)
  print("zz_proof.lua: c4throw proof")
  return
end
--   KHY_OPTION_PROOF=drone   you (player 1) launch a crate drone at 2 s; the
--                            camera follows it from behind and above while it
--                            fetches crates to the red pad; at 45 s a shot
--                            (as a pistol's) brings it down. Run with RIVAL=0.
if mode == "drone" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.equip and shared.cb.drones) then print("zz_proof.lua: drone proof needs items.lua and drone.lua"); return end
  local t0, step = khy.time(), 0
  if ui.crosshair then ui.crosshair(false) end
  hook.Add("Tick", "cb.proof.drone", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      shared.cb.equip(me, "drone")
    elseif step == 1 and now >= 2 then
      step = 2
      shared.cb.useHeld("p1")
    elseif step == 2 and now >= 45 then
      step = 3
      local d = shared.cb.drones.red
      if d then hook.Run("CbShot", d.pos + Vec(0.05, 0, 0), Vec(1, 0, 0), 12, "p2") end
    end
    local d = shared.cb.drones.red
    if d then
      local back = Vec(math.sin(math.rad(d.yaw)), 0, math.cos(math.rad(d.yaw)))
      camera.hold(d.pos - back * 6 + Vec(0, 3.5, 0), d.pos - Vec(0, 0.6, 0), { blend = 0 })
    elseif step >= 3 then
      camera.release()
    end
  end)
  print("zz_proof.lua: drone proof")
  return
end
--   KHY_OPTION_PROOF=star    you (player 1) at the red outer wall with a
--                            morning star: a short whirl (0.5 s, weak), then a
--                            full one (1.5 s), each let go at the wall.
if mode == "star" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (base and me and shared.cb.equip) then print("zz_proof.lua: star proof needs the red base and items.lua"); return end
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local spot = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8 + out * 2.4
  local t0, step = khy.time(), 0
  hook.Add("Tick", "cb.proof.star", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(spot, out * -1)
      shared.cb.equip(me, "morning_star")
      player.view("third", 0)
    elseif step == 1 and now >= 4 then
      step = 2; shared.cb.starAs("p1", 0.5); print("proof star: a short whirl")
    elseif step == 2 and now >= 7 then
      step = 3; shared.cb.starAs("p1", 1.5); print("proof star: a full whirl")
    end
  end)
  print("zz_proof.lua: star proof")
  return
end
--   KHY_OPTION_PROOF=meteor  you (player 1) on the open field with a meteor
--                            hammer: a throw with the chain at full length
--                            (yellow ring, full strength), then a short one
--                            (white ring, half), each held 1.5 s to aim.
if mode == "meteor" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.equip) then print("zz_proof.lua: meteor proof needs items.lua"); return end
  local t0, step = khy.time(), 0
  hook.Add("Tick", "cb.proof.meteor", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(Vec(-6, 0, 12), Vec(1, 0, 0))
      shared.cb.equip(me, "meteor_hammer")
      player.view("third", -9) -- the crosshair on the grass past the chain's reach
    elseif step == 1 and now >= 4 then
      step = 2
      shared.cb.meteorAs("p1", 1.5)
      print("proof meteor: aiming at full length")
    elseif step == 2 and now >= 8 then
      step = 3
      player.view("third", -40) -- the crosshair about 3 m out
      shared.cb.meteorAs("p1", 1.5)
      print("proof meteor: aiming short")
    end
  end)
  print("zz_proof.lua: meteor proof")
  return
end
--   KHY_OPTION_PROOF=fpdown  first person, looking 60 degrees down, standing
--                            and then walking: the neck and collar fold away
--                            with the head, so you see your legs and feet.
if mode == "fpdown" then
  local t0, step = khy.time(), 0
  hook.Add("Tick", "cb.proof.fpdown", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(Vec(-6, 0, 12), Vec(1, 0, 0))
      print("proof fpdown: first person, 60 degrees down")
    end
    if step >= 1 then player.view("first", -60) end
    if step == 1 and now >= 4 then step = 2; print("proof fpdown: walking") end
    if step == 2 then player.steer(Vec(1, 0, 0)) end
  end)
  print("zz_proof.lua: fpdown proof")
  return
end
--   KHY_OPTION_PROOF=lobbylive (with KHY_OPTION_LOBBY=1) the lobby is up; at 4 s Win when goes to 75%, at 6 s Game to
--                            Sandbox, at 8 s Crate drops to Lots: each applies without a reload (log "applied without
--                            a reload", the scripts' load count stays); at 10 s the Map row changes: that one reloads.
if mode == "lobbylive" then
  if not (cblobby and cblobby.set) then print("zz_proof.lua: lobbylive proof needs cblobby.set"); return end
  shared.cb.proofLoads = (shared.cb.proofLoads or 0) + 1
  print(string.format("proof lobbylive: scripts loaded %d time(s)", shared.cb.proofLoads))
  local t0 = shared.cb.proofT0 or khy.time()
  shared.cb.proofT0 = t0
  local done = shared.cb.proofDone or {}
  shared.cb.proofDone = done
  local steps = { { 4, "win", 1 }, { 6, "mode", 1 }, { 8, "crates", 2 }, { 10, "map", 1 } }
  hook.Add("Think", "cb.proof.lobbylive", function()
    local t = khy.time() - t0
    for _, st in ipairs(steps) do
      if t > st[1] and not done[st[2]] then
        done[st[2]] = true
        print(string.format("proof lobbylive: %.1f s, row %s set to %d", t, st[2], st[3]))
        cblobby.set(st[2], st[3])
      end
    end
  end)
  return
end
--   KHY_OPTION_PROOF=rivalsmooth  the rival walks to its first target; every frame from 3 s to 15 s the log takes how far
--                            its model moved (shared.cb.rival().drawn) against how far it should have at its speed. A
--                            screen faster than the physics (KHY_FIXED_DT=144: 144 frames a second, physics at 60) showed
--                            the old drawing standing still on 2 frames in 3, then jumping: the "after image" (Kees
--                            2026-12-06 n89). Prints still frames, jumps (a frame over twice the mean step) and the
--                            steps' spread. KHY_OPTION_RIVAL_SMOOTH=0 for the old drawing.
if mode == "rivalsmooth" then
  -- only frames while it walks: its body went over 0.05 m in the last 15 frames (about 0.5 m/s at 144 frames a second)
  local t0, last, steps, still, trail = khy.time(), nil, {}, 0, {}
  hook.Add("Think", "cb.proof.rivalsmooth", function()
    local t = khy.time() - t0
    local r = shared.cb.rival and shared.cb.rival()
    local at = r and r.drawn
    if not at then return end
    local b = r.body or at
    trail[#trail + 1] = Vec(b.x, 0, b.z)
    if #trail > 16 then table.remove(trail, 1) end
    local walking = #trail == 16 and (trail[16] - trail[1]):length() > 0.05
    if t > 3 and t < 15 and last and walking then
      local d = Vec(at.x - last.x, 0, at.z - last.z):length()
      steps[#steps + 1] = d
      if d < 1e-5 then still = still + 1 end
    end
    last = at
    if t >= 15 and steps ~= nil and #steps > 0 then
      local sum, jumps = 0, 0
      for _, d in ipairs(steps) do sum = sum + d end
      local mean = sum / #steps
      local var = 0
      for _, d in ipairs(steps) do
        var = var + (d - mean) ^ 2
        if d > 2 * mean then jumps = jumps + 1 end
      end
      print(string.format("proof rivalsmooth: %s, %d frames walking, still %d, jumps %d, mean step %.4f m, spread %.4f m",
                          khy.option("rival_smooth") == "0" and "old drawing" or "drawn between physics steps",
                          #steps, still, jumps, mean, math.sqrt(var / #steps)))
      steps = {}
      hook.Remove("Think", "cb.proof.rivalsmooth")
    end
  end)
  return
end
--   KHY_OPTION_PROOF=planks  (KHY_OPTION_RIVAL=0) building with planks on the open field: a wall plank, then a
--                            ramp plank you walk up, then a floor plank; a blast breaks the wall plank. The log
--                            says where each went and how high the walk up the ramp got.
if mode == "planks" then
  if not (shared.cb.plankPickUp and shared.cb.planks) then print("zz_proof.lua: planks proof needs planks.lua"); return end
  local t0, step, base, fwd, side = khy.time(), 0, nil, Vec(0, 0, -1), Vec(1, 0, 0)
  local wall, top = nil, 0
  local function takeOne()
    for p in pairs(shared.cb.planks) do
      if p.state == "pile" then shared.cb.plankPickUp("p1", p); return true end
    end
    return false
  end
  local plan = { { "wall", 0 }, { "ramp", 3 }, { "floor", -3 } }
  hook.Add("Tick", "cb.proof.planks", function()
    local t = khy.time() - t0
    if step == 0 and t > 1 then
      step = 1
      base = Vec(-6, 0, 20)
      print("proof planks: on the field")
    end
    if base then player.view("third", -22, 150) end
    for k, pl in ipairs(plan) do
      local at = 2 + (k - 1) * 3.5
      if step == k and t > at then
        player.teleport(base + side * pl[2], fwd)
        if takeOne() then shared.cb.plankMode("p1", pl[1]) end
        print("proof planks: carrying a plank for a " .. pl[1])
        step = k + 0.5
      elseif step == k + 0.5 and t > at + 2 then
        local p = shared.cb.plankLetGo("p1", true)
        if p then
          print(string.format("proof planks: %s put at %.2f %.2f %.2f, along %.2f %.2f %.2f, size %.2f %.2f %.2f, %s", pl[1],
            p.pos.x, p.pos.y, p.pos.z, p.fwd.x, p.fwd.y, p.fwd.z, p.size.x, p.size.y, p.size.z, p.state))
          if pl[1] == "wall" then wall = p end
        end
        step = k + 1
      end
    end
    if step == 4 and t > 13 then
      step = 5
      player.teleport(base + side * 3, fwd)
      player.steer(fwd)
      print("proof planks: walking up the ramp")
    elseif step == 5 then
      top = math.max(top, player.position().y)
      if t > 16 then
        step = 6
        player.steer(nil)
        print(string.format("proof planks: highest on the ramp %.2f m", top))
        if wall then hook.Run("CbBlast", wall.pos, 1.5, 0, 0, "p1", "p1") end
        print("proof planks: the wall plank " .. ((wall and shared.cb.planks[wall]) and "still stands (FAIL)" or "broke in the blast"))
      end
    end
  end)
  print("zz_proof.lua: planks proof")
  return
end
--   KHY_OPTION_PROOF=build   (KHY_OPTION_RIVAL=0) building with crates: on an open stretch you pick up a crate
--                            and put it down, again and again, stepping one crate cell to the side after each
--                            column of 2: a wall 3 wide and 2 high, square on the grid; then a 3rd and 4th on
--                            one column (the 4th is too high: red, it drops beside). The camera watches.
if mode == "build" then
  if not (shared.cb.spawnCrate and shared.cb.pickUpAs and shared.cb.buildSpot) then print("zz_proof.lua: build proof needs crates.lua"); return end
  local SIZE = shared.cb.crateSize()
  local t0, i, nextAt, plan = khy.time(), 0, 3, {}
  local base, side, fwd = nil, Vec(1, 0, 0), Vec(0, 0, -1)
  for col = 0, 2 do plan[#plan + 1] = col; plan[#plan + 1] = col end
  plan[#plan + 1] = 1; plan[#plan + 1] = 1
  hook.Add("Tick", "cb.proof.build", function()
    local t = khy.time() - t0
    if not base and t > 1 then
      -- the open spot: a grid cell's corner at the field's (-6, 20), facing -z, on whole cells
      base = Vec(math.floor(-6 / SIZE) * SIZE + SIZE * 0.5, 0, math.floor(20 / SIZE) * SIZE + SIZE * 0.5)
      player.teleport(base, fwd)
      print("proof build: on the field, building a crate wall 3 wide")
    end
    if base then player.view("third", -25, 140) end
    if base and t > nextAt and i < #plan then
      local me = shared.cb.people.p1
      local carrying = shared.cb.carriedBy("p1")
      if not carrying then
        i = i + 1
        player.teleport(base + side * (plan[i] * SIZE), fwd)
        local c = shared.cb.spawnCrate(player.position() + side * -1.2 + Vec(0, 0.4, 0))
        nextAt = t + 0.3
        c.state = "rest"
        shared.cb.pickUpAs("p1", c)
        nextAt = t + 1.2 -- carry it a moment: the green box shows where it goes
      else
        local spot, ok = shared.cb.buildSpot(me)
        print(string.format("proof build: crate %d put down at %.2f %.2f %.2f, %s", i, spot.x, spot.y, spot.z, ok and "green" or "red (too high)"))
        shared.cb.dropCarried("p1")
        nextAt = t + 0.8
      end
    end
    if base and i >= #plan and not shared.cb.carriedBy("p1") and t > nextAt + 2 then
      nextAt = 1e9
      local n = 0
      for _, c in ipairs(shared.cb.cratesNear(base + fwd * 1.35 + side * SIZE, 2.5)) do
        n = n + 1
        print(string.format("proof build: crate at %.2f %.2f %.2f yaw %.0f", c.pos.x, c.pos.y, c.pos.z, c.yaw or 0))
      end
      print(string.format("proof build: done, %d crates in the wall area", n))
    end
  end)
  print("zz_proof.lua: build proof")
  return
end
--   KHY_OPTION_PROOF=sandbox (run with KHY_OPTION_SANDBOX=1 KHY_OPTION_RIVAL=0) you stand outside the blue
--                            base looking at its house; at 4 s the house is blown down; the feed says it is
--                            down, and 10 s later the field stands again (the proof starts over after the reload).
if mode == "sandbox" then
  local b = shared.cb and shared.cb.bases and shared.cb.bases.blue
  if not b then print("zz_proof.lua: sandbox proof needs the blue base"); return end
  local t0, did = khy.time(), {}
  hook.Add("Tick", "cb.proof.sandbox", function()
    local t = khy.time() - t0
    if t > 1 and not did.stand then
      did.stand = true
      local out = b.gate.out
      player.teleport(b.centre + out * 16, out * -1)
      print(string.format("proof sandbox: outside the blue base, round %d", (shared.cb.sandboxTally and shared.cb.sandboxTally.blue or 0) + 1))
    end
    if did.stand then player.view("third", -20, math.deg(math.atan(-b.gate.out.x, b.gate.out.z))) end
    if t > 4 and not did.blast then
      did.blast = true
      for _, part in ipairs(b.parts) do
        if part.kind ~= "footing" then breakable.blast(b.centre + part.pos, 2.2, 4e6, 8) end
      end
      print("proof sandbox: the blue house is blown down")
    end
    if did.blast and not did.meter and t > 6 then
      did.meter = true
      print(string.format("proof sandbox: blue base %.0f%% down", (shared.cb.demolished.blue or 0) * 100))
    end
  end)
  print("zz_proof.lua: sandbox proof")
  return
end
--   KHY_OPTION_PROOF=jump    you (player 1) run and jump on the open field
--                            (the jump pose, Kees 2026-11-24: arms out in a T).
if mode == "jump" then
  local t0, step, nextJump, air = khy.time(), 0, 0, {}
  hook.Add("Tick", "cb.proof.jump", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      player.teleport(Vec(-6, 0, 12), Vec(1, 0, 0))
    elseif step == 1 and now >= 2 then
      player.steer(Vec(1, 0, 0))
      if khy.time() >= nextJump then
        if shared.cb and shared.cb.rubbleGuard then shared.cb.rubbleGuard.jumped() end
        player.jump({ hold = tonumber(khy.option("jhold") or "") or 1.2 }); nextJump = khy.time() + 1.5
      end
      -- Game feel (2026-12-06): each jump's air time and top over the take-off, to compare old (KHY_OPTION_JUMP_FEEL=0) and new.
      local p = player.position()
      if p then
        if not air.y0 then air.y0 = p.y end
        local up = p.y - air.y0
        if not air.t and up > 0.03 then air.t, air.top, air.base = khy.time(), up, air.y0 end
        if air.t then
          air.top = math.max(air.top, p.y - air.base)
          if khy.time() - air.t > 0.1 and p.y - air.base < 0.03 then
            air.n = (air.n or 0) + 1
            print(string.format("proof jump %d: %.2f s in the air, top %.2f m", air.n, khy.time() - air.t, air.top))
            air.t, air.y0 = nil, p.y
          end
        elseif up <= 0.03 then air.y0 = p.y end
      end
    end
  end)
  print("zz_proof.lua: jump proof")
  return
end
--   KHY_OPTION_PROOF=stones  (FAR=1: you and the rival 4.5 m inside, past the blast)
--                            C4 on the blue outer wall with the rival standing
--                            just inside it (Kees 2026-11-24 22:05): you stick
--                            the C4 on by hand, walk away, set it off (Q); the
--                            stones fly in and a fast one knocks the rival out.
--                            The camera watches from high inside the base. Needs
--                            the engine's flying stones (breakable.flying,
--                            BreakableHit) for the knock-out itself.
if mode == "stones" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.blue
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (base and me and shared.cb.equip and shared.cb.rivalPark) then
    print("zz_proof.lua: stones proof needs the blue base, items.lua and the rival")
    return
  end
  local out = base.gate.out
  local side = Vec(-out.z, 0, out.x)
  local wall = Vec(base.gate.pos.x, 0, base.gate.pos.z) + side * -8
  local spot = wall + out * 1.4
  local t0, step, nextLog = khy.time(), 0, 0
  -- KHY_OPTION_FAR=1 (TASKS 1.45): the rival and you stand 4.5 m inside, past the C4's
  -- 3 m reach, where only the flying stones get there: a knock-out is a stone's
  local far = khy.option and khy.option("far") == "1"
  local rivalAt = far and (wall - out * 4.5 - side * 0.8) or (wall - out * 1.6)
  if far then
    hook.Add("BreakableHit", "cb.proof.stones.hit", function(at, velocity, h)
      print(string.format("proof stones: a stone hit a body at %.1f m/s (%.0f J)", (h and h.speed) or 0, (h and h.energy) or 0))
    end)
  end
  hook.Add("CbHurt", "cb.proof.stones", function(who, amount, why) print("proof stones: hurt " .. tostring(who) .. " " .. tostring(amount) .. " " .. tostring(why)) end)
  hook.Add("Tick", "cb.proof.stones", function()
    local now = khy.time() - t0
    if step == 0 and now >= 2 then -- early: the PC film is about 16 s (MVP24 ended before the blast); attacking ends the protection
      step = 1
      player.teleport(spot, out * -1)
      shared.cb.equip(me, "c4")
      shared.cb.rivalPark(rivalAt, out, 30)
      if shared.cb.attack then shared.cb.attack("rival") end -- this early its spawn protection still holds: the stones would not count
      print("proof stones: at the blue wall with a C4, the rival just inside")
    elseif step == 1 and now >= 3 then
      step = 2
      shared.cb.useHeld("p1")
    elseif step == 2 then
      player.steer(out)
      if now >= 5.5 then
        player.steer(nil)
        step = 3
        if far then player.teleport(wall - out * 4.5 + side * 0.8, out) end -- inside, facing the wall
      end
    elseif step == 3.5 and now >= 6.5 then
      step = 4
      print("proof stones: set it off")
      shared.cb.detonate("p1")
    end
    if step >= 3 then
      -- inside, high and to the side, looking at the rival where it really
      -- is with the wall's inner face behind it (PC b34: the rival was off
      -- camera with a fixed shot)
      local r = shared.cb.rival and shared.cb.rival()
      local at = r and r.pos or rivalAt
      local eye = at - out * 5.5 + side * 3.5 + Vec(0, 3.5, 0)
      local clear = camera.clear
      if clear then eye = clear(at + Vec(0, 1.2, 0), eye, { radius = 0.2, rays = 6 }) or eye end -- (nil on the PC b38 stopped the whole camera: the rival was never in frame)
      camera.hold(eye, at + out * 0.6 + Vec(0, 1.0, 0), { blend = 0 })
      if step == 3 then step = 3.5 end
    end
    if step >= 4 and khy.time() >= nextLog then
      nextLog = khy.time() + 0.5
      local r = shared.cb.rival and shared.cb.rival()
      local flying = breakable.flying
      local n = 0
      if flying then local ok, l = pcall(flying, 4); n = ok and type(l) == "table" and #l or 0 end
      print(string.format("proof stones: t %.1f rival %s, %d stones flying%s", now, r and r.state or "-", n, flying and "" or " (no breakable.flying in this engine)"))
    end
  end)
  print("zz_proof.lua: stones proof")
  return
end
--   KHY_OPTION_PROOF=slap    Kees's slap rules on the parked rival: a light
--                            slap (a shove), a sweet-spot slap (stunned), then
--                            a slap at nobody (a miss: you stumble and slow).
--                            Each is a real slap (slap.lua) with a set charge.
-- KHY_OPTION_PROOF=shot KHY_OPTION_COOP=2: player 1 shoots player 2 three
-- times across the open field (6 m), player 2's spawn protection ended; the
-- log prints each hit and the health left (100 -> 88 -> 76 -> 64).
-- KHY_OPTION_PROOF=aim  (SPEC 3 #12) you (player 1) on the open field with a
--                       pistol; hold the left trigger / right mouse (the
--                       pad script does) and the camera comes in over the
--                       shoulder and the view narrows; let go and it goes back.
-- PROOF=overview: the whole map from high up (a picture of the level's layout, G154 map 1)
if mode == "overview" then
  local h = tonumber(khy.option("overview_height") or "") or 75
  -- KHY_OPTION_OVERVIEW_AT=x,z: look at that spot instead of the middle (G117: a parachute drop onto the blue pad)
  local ax, az = (khy.option("overview_at") or ""):match("^(%-?[%d.]+),(%-?[%d.]+)$")
  local at = Vec(tonumber(ax) or 0, 0, tonumber(az) or 0)
  camera.hold(at + Vec(0, h, h * 0.75), at, { blend = 0 })
  if ui.crosshair then ui.crosshair(false) end
  print("proof overview: camera at height " .. h)
end

if mode == "aim" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.equip) then print("zz_proof.lua: aim proof needs items.lua"); return end
  local t0, done = khy.time(), false
  hook.Add("Tick", "cb.proof.aim", function()
    if done or khy.time() - t0 < 1 then return end
    done = true
    player.teleport(Vec(-6, 0, 12), Vec(1, 0, 0))
    shared.cb.equip(me, "pistol")
    print("proof aim: pistol in hand on the open field")
  end)
  print("zz_proof.lua: aim proof")
  return
end
if mode == "shot" then
  local P = shared.cb and shared.cb.people
  if not (P and P.p1 and P.p2 and shared.cb.equip and shared.cb.useHeld) then
    print("zz_proof.lua: shot proof needs two players (KHY_OPTION_COOP=2) and items.lua")
    return
  end
  local at, face = Vec(-6, 0, 12), Vec(1, 0, 0)
  local t0, shots, nextShot = khy.time(), 0, 0
  -- SAME=1: player 2 on your own team (friendly fire, D49): hurt with
  -- data/match.json friendly_fire on, untouched with KHY_OPTION_FRIENDLY_FIRE=0
  local same = khy.option("same") == "1"
  hook.Add("CbHurt", "cb.proof.shot", function(who, amount, why, left)
    print(string.format("proof shot: %s took %d (%s), health %d", who, amount, tostring(why), left))
  end)
  hook.Add("Tick", "cb.proof.shot", function()
    local now = khy.time() - t0
    if now < 3 then return end
    if shots == 0 and nextShot == 0 then
      P.p1.teleport(at, face)
      P.p2.teleport(at + face * 6, face * -1)
      -- after player 2 has joined (its join logs "blue team"; nothing resets the field)
      if same then P.p2.team = P.p1.team end
      shared.cb.equip(P.p1, "pistol")
      if shared.cb.attack then shared.cb.attack("p2") end -- joined late: its spawn protection would block the hits
      -- first person, level, a second before the first shot (switched in the same frame as a shot, that shot still
      -- went along the old chase camera's look, at the feet, and missed: PC clip 2026-11-30)
      player.view("first", 0)
      nextShot = khy.time() + 1
    elseif shots < 3 and khy.time() >= nextShot then
      shots = shots + 1
      P.p2.teleport(at + face * 6, face * -1)
      print(string.format("proof shot: shot %d, you %s, player 2 %s", shots, tostring(P.p1.team), tostring(P.p2.team)))
      shared.cb.useHeld("p1")
      nextShot = khy.time() + 1
    end
  end)
  print("zz_proof.lua: shot proof")
  return
end
-- KHY_OPTION_PROOF=wallfight (Kees 2026-11-26): you stand with an outer wall right behind you, so your camera is
-- on the wall's far side, and the rival slaps it out with you. The camera's see-through hides the wall in a circle
-- round you (80% of the screen; the wall left at the edges); you and the rival, arms and all, are never hidden.
-- It stays on the whole time (CB never turns it off: the player is always seen). Run it with the rival.
--   KHY_OPTION_PROOF=seefilm  (Kees 2026-11-26 13:01: show the see-through moving, not stills) you stand with
--                            an outer wall 0.9 m behind you while the camera swings round you through it and out
--                            again, twice, with the rival parked in front; a parachute (if its pack is installed)
--                            falls far in front, and a small one hangs between the camera and you, following the camera
--                            as it swings (G117, PC round 2: it was out of frame): it must stay whole, never faded. Record it with KHY_SHOTS=@<folder>.
if mode == "seefilm" then
  if not (shared.cb and shared.cb.rivalPark and player.seeThrough) then
    print("zz_proof.lua: seefilm proof needs player.seeThrough and the rival (run it WITHOUT KHY_OPTION_RIVAL=0)")
    return
  end
  -- (the level moved since MVP45's spot -37,0,-5.2: the nearest wall to the red spawn is looked for instead)
  local at = shared.cb.bases and shared.cb.bases.red and shared.cb.bases.red.spawn or Vec(-37, 0, -5.2)
  at = Vec(at.x, at.y, at.z)
  local face, near = Vec(1, 0, 0), 1e9
  for k = 0, 15 do
    local a = k * math.pi / 8
    local d = Vec(math.sin(a), 0, math.cos(a))
    local hit = physics.raycast(at + Vec(0, 1.2, 0), d, 12)
    if hit and (hit.pos - (at + Vec(0, 1.2, 0))):length() < near then
      near = (hit.pos - (at + Vec(0, 1.2, 0))):length()
      face = d * -1
    end
  end
  if near < 1e8 then at = at - face * (near - 0.9); near = 0.9 end -- 0.9 m off that wall, facing away from it
  local yaw0 = math.deg(math.atan(face.x, -face.z)) -- the camera behind you: in the wall
  local chute = models.load("POLYGON_BattleRoyale/SM_Prop_Parachute_01", { twoSided = true })
  -- (as crates.lua: no bigger than a canopy; without the pack a wire coil, scaled up, stands in so the film still
  -- shows a model falling behind the faded wall: Kees 2026-11-26 17:01, the parachute hidden by a see-through wall)
  local chuteScale = chute and shared.cb.fitScale and shared.cb.fitScale(chute, Vec(4, 3.5, 4), "parachute model") or 1
  local standIn = not chute
  if standIn then chute, chuteScale = models.load("models/barbed_wire_coil.obj"), 3 end
  local t0, step, inst, inst2 = khy.time(), 0, nil, nil
  hook.Add("Tick", "cb.proof.seefilm", function()
    local now = khy.time() - t0
    if step == 0 and now >= 10.5 then
      step = 1
      player.teleport(at, face)
      shared.cb.rivalPark(at + face * 1.6, face * -1, 30)
      if chute then inst = models.spawn(chute, { pos = at + face * 14 + Vec(0, 16, 0), scale = chuteScale }) end
      -- G117: one behind you, over the wall, where the camera passes: as the game's own chutes, kept out of the fade
      if chute then
        -- (PC 12 Dec: at 9 m up it was above every frame) low, 1.8 m behind you, between you and the camera as it swings
        -- through the wall: a faded chute would show here
        inst2 = models.spawn(chute, { pos = at - face * 1.8 + Vec(0, 3.2, 0), scale = chuteScale * 0.6 })
        if inst2 and models.seeThrough then models.seeThrough(inst2, false) end
      end
      print(string.format("proof seefilm: wall %.2f m behind you; %s", near, standIn and "a wire coil falls (no parachute pack)" or "parachute falling"))
      -- G117 (camera fade): a prop beside you, where the camera swings past it, so it ends up between camera and you
      local side = Vec(face.z, 0, -face.x)
      local coil = models.load("models/barbed_wire_coil.obj")
      if coil then models.spawn(coil, { pos = at + side * 1.7 + Vec(0, 0.2, 0), scale = 2.2 }) end
      -- and a crate on the other side: only the Walls layer fades, so the coil and the crate stay solid (Kees 2026-12-07)
      if shared.cb.spawnCrate then shared.cb.spawnCrate(at - side * 1.7 + Vec(0, 0.4, 0)) end
    elseif step == 1 then
      local s = now - 11
      if s > 0 and s < 16 then
        -- twice round: from behind you (in the wall) out to one side, back through it, out to the other side
        player.view("third", -12, yaw0 + 110 * math.sin(s * math.pi / 4))
      end
      if inst then models.move(inst, at + face * 14 + Vec(0, math.max(0.5, 16 - 1.2 * s), 0), 0, chuteScale) end
      -- (PC round 2: with the camera behind you nothing showed 2-3 m up, it was out of the frame) on the line from the
      -- camera to your head, 45% of the way out, small: in the middle of the frame, right where the wall fades
      if inst2 then
        -- (PC round 3: logged on that line but not in the frame) now 1.6 m straight out along the camera's own look
        -- (camera.forward), a little up and to the side so your head shows beside it, and the log says where it lands
        -- on screen (camera.toScreen: 0..1 across and down, nil = behind the camera) so a missing chute reads in the log
        local head = at + Vec(0, 1.6, 0)
        local cam = camera and camera.position and camera.position()
        local fwd = camera and camera.forward and camera.forward()
        -- (PC round 3: "on screen 0.61 0.42" but only the brick wall in the frame: the chute was off the faded circle)
        -- (PC round 4: "first thing ahead 0.98 m" was your own see-through body, the chute at 0.49 m from the camera and
        -- not drawn) from you, not the camera: 0.6 m out of your head toward the camera and a little to the side, small,
        -- so it hangs in the faded circle with the wall behind it (camera side) and you beside it in the frame
        local spot, wallAt, youAt = nil, nil, nil
        if cam then
          local back = cam - head
          youAt = back:length()
          back = youAt > 0.01 and back * (1 / youAt) or face * -1
          local side = Vec(back.z, 0, -back.x)
          spot = head + back * 0.6 + side * 0.35 + Vec(0, -0.1, 0)
          -- what the look meets first, past you (your body skipped): the wall's camera side should read here
          if fwd then
            local from = cam
            for _ = 1, 3 do
              local hit = physics.raycast(from, fwd, 1.6)
              if not hit then break end
              local flat = Vec(hit.pos.x - at.x, 0, hit.pos.z - at.z):length()
              if flat > 0.5 then wallAt = (hit.pos - cam):length(); break end
              from = hit.pos + fwd * 0.05
            end
          end
        else
          spot = at - face * 1.8 + Vec(0, 2.2, 0)
        end
        models.move(inst2, spot, 0, chuteScale * 0.12)
        if s > 0 and math.floor(s * 2) ~= math.floor((s - 1 / 60) * 2) then
          local sx, sy
          if camera and camera.toScreen then sx, sy = camera.toScreen(spot) end
          -- (PC round 6: the frame checked, chute-6s.png, was 6 s into the run: before the proof starts at 10.5 s, no rival
          -- parked yet) the line says how long into the run, so the frame to check is the one at that time
          print(string.format("proof seefilm: t=%.1f s into the run: chute between camera and you at %.1f %.1f %.1f (camera %s, %s m from you), on screen %s, first thing ahead past you %s",
            now, spot.x, spot.y, spot.z, cam and string.format("%.1f %.1f %.1f", cam.x, cam.y, cam.z) or "unknown",
            youAt and string.format("%.2f", youAt) or "?",
            sx and string.format("%.2f %.2f", sx, sy) or "no (behind the camera)",
            wallAt and string.format("%.2f m", wallAt) or "none in 1.6 m"))
        end
      end
      -- then from low down looking up (pitch +35): the camera rides over the ground, never under it (G117)
      if s >= 16 then player.view("third", 35, yaw0 + 90) end
      if s >= 16 and s < 16.05 then print("proof seefilm: looking up from low down") end
      if s >= 20 then step = 2; print("proof seefilm: done") end
    end
  end)
  print("zz_proof.lua: seefilm proof")
  return
end
if mode == "wallfight" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.slapAs and shared.cb.rivalPark and player.seeThrough) then
    print("zz_proof.lua: wallfight proof needs slap.lua, player.seeThrough and the rival (run it WITHOUT KHY_OPTION_RIVAL=0)")
    return
  end
  local at = Vec(-37, 0, -5.2) -- MVP45's spot: an outer wall 0.9 m behind you
  -- which way the wall is: the nearest hit of four rays at chest height; you face away from it
  local face, near = Vec(1, 0, 0), 1e9
  for _, d in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }) do
    local hit = physics.raycast(at + Vec(0, 1.2, 0), d, 4)
    if hit and (hit.pos - (at + Vec(0, 1.2, 0))):length() < near then
      near = (hit.pos - (at + Vec(0, 1.2, 0))):length()
      face = d * -1
    end
  end
  local plan = {
    { t = 10.5, f = function()
      player.teleport(at, face)
      shared.cb.rivalPark(at + face * 1.3, face * -1, 30)
      print(string.format("proof wallfight: wall %.2f m behind you, facing %.0f %.0f", near, face.x, face.z))
    end },
    { t = 11.5, f = function() shared.cb.slapAs("p1", 0.3) end },
    { t = 13.0, f = function() shared.cb.rivalPark(at + face * 1.3, face * -1, 30) end },
    { t = 16.5, f = function() shared.cb.slapAs("p1", 1.05) end },
  }
  local t0, step = khy.time(), 0
  hook.Add("Tick", "cb.proof.wallfight", function()
    local now = khy.time() - t0
    local nxt = plan[step + 1]
    if nxt and now >= nxt.t then step = step + 1; nxt.f() end
  end)
  print("zz_proof.lua: wallfight proof")
  return
end
if mode == "slap" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.slapAs and shared.cb.rivalPark) then
    print("zz_proof.lua: slap proof needs slap.lua and the rival (run it WITHOUT KHY_OPTION_RIVAL=0)")
    return
  end
  local at, face = Vec(-6, 0, 12), Vec(1, 0, 0)
  local plan = {
    { t = 10.5, f = function()
      player.teleport(at, face)
      shared.cb.rivalPark(at + face * 1.3, face * -1, 20)
      camera.hold(at + face * 0.65 + Vec(0, 1.8, 4.5), at + face * 0.65 + Vec(0, 1, 0), { blend = 0.3 })
      shared.cb.proofAim = face -- the camera films from the side: the slap goes at the rival, not the camera's way (slap.lua)
    end },
    { t = 11.5, f = function() shared.cb.slapAs("p1", 0.3) end },   -- light: a shove
    { t = 13.5, f = function() shared.cb.rivalPark(at + face * 1.3, face * -1, 20) end },
    { t = 14.0, f = function() shared.cb.slapAs("p1", 1.05) end },  -- on the sweet spot
    { t = 17.0, f = function() shared.cb.rivalPark(at + face * 8, face * -1, 20) end },
    { t = 17.5, f = function() shared.cb.slapAs("p1", 0.6) end },   -- at nobody: a miss
  }
  local t0, step, nextLog = khy.time(), 0, 0
  hook.Add("Tick", "cb.proof.slap", function()
    local now = khy.time() - t0
    local nxt = plan[step + 1]
    if nxt and now >= nxt.t then step = step + 1; nxt.f() end
    if step >= 2 and khy.time() >= nextLog then
      nextLog = khy.time() + 0.5
      local r = shared.cb.rival()
      local p = player.position()
      print(string.format("proof slap: t %.1f rival %s at %.2f %.2f, you at %.2f %.2f speed %.2f", now, r.state, r.pos.x, r.pos.z, p.x, p.z,
        player.speedScale and player.speedScale() or 1))
    end
  end)
  print("zz_proof.lua: slap proof")
  return
end
-- KHY_OPTION_PROOF=slide (TASKS 1.33): on the open field, you sprint at the
-- parked rival, crouch into a slide and slap it while sliding (a slide slap:
-- it is stunned); then again, jumping out of the slide and slapping in the
-- air (a slide-jump slap). Camera from the side. Run it with the rival.
if mode == "slide" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.slapAs and shared.cb.rivalPark and player.crouch) then
    print("zz_proof.lua: slide proof needs slap.lua, player.crouch and the rival (run it WITHOUT KHY_OPTION_RIVAL=0)")
    return
  end
  local at, face = Vec(-10, 0, 12), Vec(1, 0, 0)
  local t0, phase, mark, nextLog = khy.time(), 0, 0, 0
  local function rivalDist()
    local r = shared.cb.rival()
    local d = r.pos - player.position()
    return Vec(d.x, 0, d.z):length()
  end
  local function start(jump)
    player.crouch(false)
    player.teleport(at, face)
    shared.cb.rivalPark(at + face * 11, face * -1, 30)
    camera.hold(at + face * 7 + Vec(0, 1.6, 8), at + face * 7 + Vec(0, 0.8, 0), { blend = 0.3 })
    player.steer(face, { fast = true })
    print("proof slide: run " .. (jump and "2, slide jump" or "1, slide"))
  end
  hook.Add("Tick", "cb.proof.slide", function()
    local now = khy.time() - t0
    local slide = player.slide and player.slide()
    if phase == 0 and now >= 10.5 then phase = 1; start(false)
    elseif phase == 1 and rivalDist() < 4.2 then phase = 2; player.crouch(true)
    elseif phase == 2 and slide == "slide" and rivalDist() < 2.3 then
      phase = 3; mark = now; shared.cb.slapAs("p1", 0.2)
    elseif phase == 3 and now > mark + 3.5 then phase = 4; start(true)
    elseif phase == 4 and rivalDist() < 5.0 then phase = 5; player.crouch(true)
    elseif phase == 5 and slide == "slide" then phase = 6; mark = now
    elseif phase == 6 and now > mark + 0.12 then phase = 7; player.jump()
    elseif phase == 7 and slide == "slidejump" and rivalDist() < 2.6 then
      phase = 8; mark = now; shared.cb.slapAs("p1", 0.2)
    elseif phase == 8 and now > mark + 3 then
      phase = 9; player.steer(nil); player.crouch(false); print("proof slide: done")
    end
    if phase >= 1 and phase < 9 and khy.time() >= nextLog then
      nextLog = khy.time() + 0.1
      local p = player.position()
      local r = shared.cb.rival()
      print(string.format("proof slide: t %.2f phase %d slide %s feet %.2f %.2f %.2f rival %s %.2f m", now, phase, tostring(slide),
        p.x, p.y, p.z, r.state, rivalDist()))
    end
  end)
  print("zz_proof.lua: slide proof")
  return
end
-- KHY_OPTION_PROOF=vehicle (Kees 2026-11-28): a motorbike ordered for red comes down by parachute beside the red pad;
-- you stand by and watch it land, get on with its Ride button (E), ride it out of the base for 6 s and get off.
-- "proof vehicle:" lines say where it is; shots: KHY_SHOTS.
if mode == "vehicle" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  local red = shared.cb and shared.cb.bases and shared.cb.bases.red
  if not (me and red and shared.cb.dropVehicle and vehicle) then print("zz_proof.lua: vehicle proof needs vehicles.lua"); return end
  local clock, step, v, rodeAt = 0, 0, nil, nil -- game seconds (the cloud runs a few frames a second)
  local maxLean, leanLog, offLogged = 0, 0, false
  local out = red.gate.out
  local side = Vec(-out.z, 0, out.x)
  -- BUILD 18d740028 (bad spawn at the start, "stands inside another body" 1.5 m up at -39.8 5.1): a spot is clear when
  -- no ray at knee, waist or head height meets anything within 0.6 m of it, from it or from outside in (a ray that
  -- starts inside a body does not see it), and ground lies under it
  local function clearAt(p)
    for _, h in ipairs({ 0.4, 1.0, 1.6 }) do
      local c = Vec(p.x, p.y + h, p.z)
      for k = 0, 7 do
        local a = k * math.pi / 4
        local d = Vec(math.sin(a), 0, math.cos(a))
        if physics.raycast(c, d, 0.6) or physics.raycast(c + d * 0.9, d * -1, 0.9) then return false end
      end
    end
    local g = physics.raycast(Vec(p.x, p.y + 0.3, p.z), Vec(0, -1, 0), 1.0)
    return g ~= nil
  end
  local function clearNear(want, around)
    if clearAt(want) then return want end
    for r = 1, 4 do
      for k = 0, 15 do
        local a = k * math.pi / 8
        local q = want + Vec(math.sin(a), 0, math.cos(a)) * r
        if clearAt(q) and (not around or (q - around):length() > 2.5) then return q end
      end
    end
    print(string.format("proof vehicle: no clear spot near %.1f %.1f, used as it is", want.x, want.z))
    return want
  end
  local function freeAlong(from, d)
    local hit = physics.raycast(from + Vec(0, 0.8, 0), d, 25)
    return hit and hit.pos and (Vec(hit.pos.x, 0, hit.pos.z) - Vec(from.x, 0, from.z)):length() or 25
  end
  local lastEye, lastLook = nil, nil
  hook.Add("Think", "cb.proof.vehicle", function(dt)
    clock = clock + math.min(dt or 0, 0.1)
    local now = clock
    -- G541: from the mount to getting off, a close chase camera off the bike's left side (BUILD e9955afe5: a rear
    -- camera, and inside a wall at 2-3 s); camera.clear pulls it in front of walls. BUILD 1bad4bd02 ("most lean 0.0",
    -- the camera inside the bike at times): the curve's step is 41, which "step < 6" left out, so the curve had no
    -- camera and no lean reading; and camera.clear started at the rider, met the bike and the body, and pulled the eye
    -- into them. Now the curve counts, and the clear test starts 1.2 m out to the bike's left, clear of it.
    if v and rodeAt and ((step >= 3 and step < 6) or step == 41) and camera and camera.hold then
      local s = vehicle.state(v.id)
      local fwd = s.forward or Vec(math.sin(math.rad(s.yaw or 0)), 0, math.cos(math.rad(s.yaw or 0)))
      fwd = Vec(fwd.x, 0, fwd.z):normalized() -- (forward tips with the lean)
      local left = Vec(fwd.z, 0, -fwd.x)
      local look = s.pos + Vec(0, 0.8, 0)
      if step == 41 and s.lean and math.abs(s.lean) > math.abs(maxLean) then maxLean = s.lean end
      if step == 41 and khy.time() >= (leanLog or 0) then
        leanLog = khy.time() + 0.5
        print(string.format("proof vehicle: curve lean %.1f deg, speed %.1f m/s, yaw %.0f", s.lean or 0, s.speed or 0, s.yaw or 0))
      end
      local eye = s.pos + left * 3.5 - fwd * 2 + Vec(0, 1.4, 0)
      if camera.clear then eye = camera.clear(s.pos + left * 1.2 + Vec(0, 1.2, 0), eye, { radius = 0.3, rays = 6 }) or eye end
      camera.hold(eye, look, { blend = 0 })
      lastEye, lastLook = eye, look
    elseif step >= 5 and step ~= 41 and lastEye and camera and camera.hold then
      -- BUILD 18d740028: the release after getting off put the gameplay camera into the wall corner the bike stopped
      -- in. The last chase view stays to the run's end, turned to you.
      local me1 = player.position()
      camera.hold(lastEye, Vec(me1.x, me1.y + 1.0, me1.z), { blend = 0 })
    end
    if step == 0 and now >= 1 then
      step = 1
      local pad = red.pad.centre
      -- G748 r5 (BUILD c53eef97d: the bike fell through your head at 3.5-5.5 s): drops land in a parking bay or the
      -- garage now, not beside the pad, and that was where you stood. You stand 5 m off where it lands, watching it.
      local _, lands = shared.cb.dropVehicle("red", khy.option("vkey") or "motorbike", pad)
      lands = lands or (Vec(pad.x, 0, pad.z) + side * 4.5)
      local flat = Vec(lands.x, 0, lands.z)
      local want = flat + side * 5
      if (want - flat):length() < 4 or not clearAt(want) then want = flat - side * 5 end
      local at = clearNear(want, flat)
      if (Vec(at.x, 0, at.z) - flat):length() < 3.5 then at = clearNear(flat - out * 5, flat) end
      player.teleport(at, flat - Vec(at.x, 0, at.z))
      player.view("third", 25, nil)
      print(string.format("proof vehicle: it lands at %.1f %.1f, you stand %.1f m off", lands.x, lands.z, (Vec(at.x, 0, at.z) - flat):length()))
    elseif step == 1 then
      v = shared.cb.vehicles[1]
      if v then
        step = 2
        local s = vehicle.state(v.id)
        print(string.format("proof vehicle: landed at %.1f %.1f %.1f, %d wheels on the ground", s.pos.x, s.pos.y, s.pos.z, s.wheelsOnGround or -1))
        -- beside it on its left, 1.6 m off its middle (BUILD 1bad4bd02: 1.5 m behind along the gate's way stood in the
        -- bike when it landed turned, "stands inside another body")
        local r = s.right and Vec(s.right.x, 0, s.right.z):normalized() or side
        player.teleport(clearNear(Vec(s.pos.x, s.pos.y, s.pos.z) - r * 1.6, Vec(s.pos.x, s.pos.y, s.pos.z)), out)
        player.view("third", -10, nil)
      end
    elseif step == 2 then
      step = 3
      shared.cb.rideVehicle(v) -- what its Ride button's E does
      rodeAt = now
    elseif step == 3 and now - rodeAt >= 1 then
      -- G541/G748 (BUILD e9955afe5: a straight ride, and at ~4 s you stood on the bike in a T-pose): the proof got off
      -- and on again in one frame (player.ride() then player.ride(id)), and vehicles.lua's own driving overwrote its
      -- throttle. Now you stay on from the Ride button and vehicles.lua drives from shared.cb.autoDrive: 2 s straight
      -- out, then 4 s in a curve (steer 0.6), so the lean shows
      step = 4
      shared.cb.autoDrive = { throttle = 0.6, steer = 0, till = khy.time() + 2 }
      print(string.format("proof vehicle: riding %s, straight out", tostring(player.riding and player.riding())))
    elseif step == 4 and now - rodeAt >= 3 then
      step = 41
      -- (BUILD 18d740028: the right-hand curve ended in a wall corner) the curve turns to the side with more room
      local s = vehicle.state(v.id)
      local r = s.right and Vec(s.right.x, 0, s.right.z):normalized() or side
      local fr, fl = freeAlong(s.pos, r), freeAlong(s.pos, r * -1)
      local steer = fr >= fl and 0.6 or -0.6
      shared.cb.autoDrive = { throttle = 0.6, steer = steer, till = khy.time() + 4 }
      print(string.format("proof vehicle: the curve, to the %s (room %.1f m right, %.1f m left)", steer > 0 and "right" or "left", fr, fl))
    elseif step == 41 and now - rodeAt >= 7 then
      step = 5
      local s = vehicle.state(v.id)
      shared.cb.autoDrive = { throttle = 0, steer = 0, till = khy.time() + 2 }
      vehicle.drive(v.id, { throttle = 0, brake = 1 })
      print(string.format("proof vehicle: the curve's most lean %.1f deg (+ right), fallen %s", maxLean, tostring(s.fallen)))
      print(string.format("proof vehicle: rode to %.1f %.1f %.1f at %.1f m/s, wheels on the ground %d, the player at %.1f %.1f %.1f",
        s.pos.x, s.pos.y, s.pos.z, s.speed, s.wheelsOnGround or -1, player.position().x, player.position().y, player.position().z))
    elseif step == 5 and now - rodeAt >= 9 then
      step = 6
      -- (BUILD b302d76a4: you stood in the air beside the bike: player.ride() alone skipped vehicles.lua's exit spot and
      -- left it thinking you still rode) the game's own get-off, as Y does
      if shared.cb.getOffAs then shared.cb.getOffAs() else player.ride() end
    elseif step == 6 and now - rodeAt >= 9.6 and not offLogged then
      offLogged = true
      local p = player.position()
      local g = physics.raycast(p + Vec(0, 0.3, 0), Vec(0, -1, 0), 5)
      print(string.format("proof vehicle: got off at %.1f %.1f %.1f, feet %.2f m over the ground, riding %s", p.x, p.y, p.z,
        g and g.pos and (p.y - g.pos.y) or -1, tostring(player.riding and player.riding())))
    end
  end)
  print("zz_proof.lua: vehicle proof")
  return
end
-- KHY_OPTION_PROOF=carry (G155, Kees 2026-11-28: "his arms go through" the crate): you (player 1) on the open
-- field carry a crate the game's size, stand, then walk; the camera goes round you (front, side, back, other side,
-- from above), 3 s each. The body logs "crate arms: N mm in the crate" every 2 s (0 = clear).
-- KHY_OPTION_PROOF=windup (Kees 2026-11-28, the charged slap): the slap's wind-up held as at 0.2, 0.5, 0.8 and 1.2 s
-- of charge (the hand further back, the chest turned with it; shared.cb.slapPose), each from the front-left and from
-- above, then a full slap let go. A game-time clock (slow software frames).
if mode == "windup" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and shared.cb.slapPose and player.windup) then print("zz_proof.lua: windup proof needs the player and slap.lua"); return end
  local holds = { 0.2, 0.5, 0.8, 1.2 }
  local views = { { 135, -8, "front-left" }, { 180, -85, "above" } }
  local clock, step = 0, 0
  hook.Add("Think", "cb.proof.windup", function(dt)
    clock = clock + math.min(dt or 0, 0.1)
    if step == 0 and clock >= 1 then
      step = 1
      player.teleport(Vec(0, 0, 30), Vec(0, 0, -1))
    end
    if step >= 1 and step <= #holds * #views then
      local h = holds[(step - 1) // #views + 1]
      local v = views[(step - 1) % #views + 1]
      local cs = shared.cb.slapPose("p1", h)
      if not v.shown or v.shown ~= step then
        v.shown = step
        player.view("third", v[2], v[1])
        print(string.format("proof windup: held %.1f s, charge %.2f, windBack %.2f, sweet %s, view %s", h, cs.charge, cs.windBack, tostring(cs.sweet), v[3]))
      end
      if clock >= 1 + step * 2.5 then step = step + 1 end
    elseif step == #holds * #views + 1 then
      step = step + 1
      player.view("third", -8, 100)
      shared.cb.slapAs("p1", 1.05) -- plays on from the held full wind-up
      print("proof windup: a full slap let go")
    end
  end)
  print("zz_proof.lua: windup proof")
  return
end
if mode == "carry" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  if not (me and player.carry) then print("zz_proof.lua: carry proof needs the player"); return end
  local size = shared.cb.crateSize and shared.cb.crateSize() or 0.7
  local t0, step = khy.time(), 0
  local worst, worstBone, runDir = 0, nil, Vec(0, 0, -1)
  local handOff, handOffAt, handFrames, handLoose = 0, "", 0, 0 -- the hands off the crate's faces (C1: "the arms still flail")
  local perStage = {} -- stage -> {frames, loose, worst}: which part of the run the hands leave the crate in
  local bodyStage = {} -- stage -> {frames, inside, worst, bone}: which part of the run the body enters the crate in
  local settleUntil = 0 -- the frames right after the teleport (the bones are still where the body was) are not counted
  local views = { { 180, -10, "front" }, { 90, -10, "left" }, { 0, -10, "back" }, { -90, -10, "right" }, { 150, -45, "above" } }
  hook.Add("Tick", "cb.proof.carry", function()
    local now = khy.time() - t0
    if step == 0 and now >= 1 then
      step = 1
      -- an open stretch: the spot and heading with the longest clear run at chest height (grid every 8 m, 4 headings)
      local at, dir, best = Vec(0, 0, 30), Vec(0, 0, -1), -1
      for gx = -40, 40, 8 do
        for gz = -40, 40, 8 do
          local p = Vec(gx, 1.2, gz)
          local down = physics.raycast(p + Vec(0, 3, 0), Vec(0, -1, 0), 6)
          if down and down.pos.y < 0.5 then
            for _, d in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }) do
              local back = physics.raycast(p, d * -1, 2)
              local h = physics.raycast(p, d, 80)
              local free = h and h.distance or 80
              if not back and free > best then at, dir, best = Vec(gx, 0, gz), d, free end
            end
          end
        end
      end
      print(string.format("proof carry: %.0f m clear ahead", best))
      runDir = dir
      player.teleport(at, dir)
      print(string.format("proof carry: start %.0f %.0f facing %.0f %.0f", at.x, at.z, dir.x, dir.z))
      me.carry(size, Vec(0.78, 0.3, 0.22), true)
      settleUntil = khy.time() + 0.5
      print(string.format("proof carry: carrying a %.2f m crate", size))
      -- KHY_OPTION_CARRYRUN=1: skip the turn round, straight to walking and running (shorter films)
      if khy.option and khy.option("carryrun") == "1" then step = #views + 1; t0 = t0 - (2 + step * 3 - now) end
    elseif step >= 1 and step <= #views and now >= 2 + step * 3 then
      local v = views[step]
      player.view("third", v[2], v[1])
      print(string.format("proof carry: view %s", v[3]))
      step = step + 1
    elseif step == #views + 1 and now >= 2 + step * 3 then
      step = step + 1
      player.view("third", -15, 120)
      player.steer(runDir)
      print("proof carry: walking")
    elseif step == #views + 2 and now >= 2 + step * 3 + 6 then
      -- running (C1, Kees voice note 3-4 Dec: "when running the body leans forward and the box goes through the
      -- character"), filmed from the side
      step = step + 1
      player.view("third", -8, 90)
      player.steer(runDir, { fast = true })
      print("proof carry: running")
    elseif step == #views + 3 and now >= 2 + step * 3 + 12 then
      step = step + 1
      player.steer(nil); me.carry(nil)
      print(string.format("proof carry: done; body in the crate at worst %.0f mm (%s), 0 = clear", worst * 1000, worstBone or "-"))
      print(string.format("proof carry: hands off the crate at worst %.0f mm (%s); more than 5 cm off in %d of %d frames",
        handOff * 1000, handOffAt, handLoose, handFrames))
      -- G409 r2 (BUILD 149e44c85: b walked 707 frames, a 532, so one worst frame decided): the share of frames and the 95th
      -- percentile too, the same in both runs whatever the frame rate
      local function p95(list)
        if not list or #list == 0 then return 0 end
        table.sort(list)
        return list[math.max(1, math.ceil(#list * 0.95))]
      end
      for _, st in ipairs({ "turning", "walking", "running" }) do
        local r = perStage[st]
        if r then print(string.format("proof carry: %s: hands more than 5 cm off in %d of %d frames (%.0f%%), worst %.0f mm, 95%% of frames under %.0f mm",
          st, r.loose, r.frames, r.frames > 0 and 100 * r.loose / r.frames or 0, r.worst * 1000, p95(r.offs) * 1000)) end
        local q = bodyStage[st]
        if q then print(string.format("proof carry: %s: body in the crate in %d of %d frames (%.0f%%), worst %.0f mm (%s)", st, q.inside, q.frames,
          q.frames > 0 and 100 * q.inside / q.frames or 0, q.worst * 1000, q.bone)) end
      end
    end
    -- walking and running: the camera from the side every frame (steer() would ease it round behind)
    if step == #views + 2 or step == #views + 3 then
      player.view("third", -8, math.deg(math.atan(runDir.x, -runDir.z)) + 90)
    end
    -- every frame: how far the chest, neck, head and pelvis are inside the crate (past its back face, within its
    -- width and height); the crate is player.carry()'s cube of `size`, facing the way the body faces
    local c = player.carry and player.carry()
    if c and player.bone then
      local f = c - player.position()
      f = Vec(f.x, 0, f.z)
      if f:length() > 0.01 then
        f = f:normalized()
        local side = Vec(-f.z, 0, f.x)
        local stage = step <= #views + 1 and "turning" or (step == #views + 2 and "walking" or "running")
        local body = bodyStage[stage] or { frames = 0, inside = 0, worst = 0, bone = "-" }
        bodyStage[stage] = body
        body.frames = body.frames + 1
        local inThisFrame = false
        for _, b in ipairs({ "spine_03", "neck_01", "head", "pelvis", "calf_l", "calf_r" }) do -- calf: the knee (running)
          local p = player.bone(b)
          if p then
            local d = p - c
            local into = size * 0.5 - math.abs(d:dot(f)) -- > 0: between the front and back faces
            local inside = into > 0 and math.abs(d:dot(side)) < size * 0.5 and math.abs(d.y) < size * 0.5
            if inside and into > worst then worst, worstBone = into, b end
            if inside then
              inThisFrame = true
              if into > body.worst then body.worst, body.bone = into, string.format("%s at %.2f m, crate bottom %.2f m", b, p.y - player.position().y, c.y - size * 0.5 - player.position().y) end
            end
          end
        end
        if inThisFrame then body.inside = body.inside + 1 end
        -- each hand's distance from the crate's surface (0 = on a face or inside it)
        local loose = false
        local counted = khy.time() >= settleUntil
        local r = perStage[stage] or { frames = 0, loose = 0, worst = 0 }
        perStage[stage] = r
        for _, b in ipairs(counted and { "hand_l", "hand_r" } or {}) do
          local p = player.bone(b)
          if p then
            local d = p - c
            local h = size * 0.5
            local ox = math.max(0, math.abs(d:dot(f)) - h)
            local oy = math.max(0, math.abs(d.y) - h)
            local oz = math.max(0, math.abs(d:dot(side)) - h)
            local off = math.sqrt(ox * ox + oy * oy + oz * oz)
            if off > handOff then handOff, handOffAt = off, b .. " " .. stage end
            if off > r.worst then r.worst = off end
            r.offs = r.offs or {}
            r.offs[#r.offs + 1] = off
            if off > 0.05 then loose = true end
          end
        end
        if counted and step >= 1 and step <= #views + 3 then
          handFrames = handFrames + 1
          r.frames = r.frames + 1
          if loose then handLoose = handLoose + 1; r.loose = r.loose + 1 end
        end
      end
    end
  end)
  print("zz_proof.lua: carry proof")
  return
end
-- KHY_OPTION_PROOF=soak (long cloud soak): a bot plays player 1 (red)
-- against the rival (blue) for as long as the run lasts, cycling through
-- every move: carrying crates home, the sledgehammer on the blue wall, a C4
-- thrown and set off, slide slaps and slide-jump slaps on the rival, the
-- pistol, grenades, the bazooka, the meteor hammer, the morning star and
-- jumping at the barbed wire. Every 10 s one "soak:" line (task, where you
-- are, health, the rival, the Lua heap); "soak: STUCK" when you or the rival
-- haven't moved for a while in a task that walks.
if mode == "soak" then
  local me = shared.cb and shared.cb.people and shared.cb.people.p1
  local bases = shared.cb and shared.cb.bases
  if not (me and bases and bases.red and bases.blue and shared.cb.equip and shared.cb.useHeld and player.crouch) then
    print("zz_proof.lua: soak needs the bases, items.lua and the player")
    return
  end
  local home, foe = bases.red, bases.blue
  local function sideOf(b) return Vec(-b.gate.out.z, 0, b.gate.out.x) end
  local function flatDist(a, b) local d = a - b; return Vec(d.x, 0, d.z):length() end
  -- walking: along nav.path's corners with player.steer
  local path, pathTo, corner, pathAt = nil, nil, 1, -1
  local function walkTo(p, fast)
    local here = player.position()
    -- a new path when the goal moved, at most twice a second (chasing the rival asked for one every tick)
    if not pathTo or (flatDist(pathTo, p) > 0.5 and khy.time() - pathAt > 0.5) then
      path, pathTo, corner, pathAt = nav and nav.path and nav.path(here, p) or nil, p, 1, khy.time()
    end
    local target = p
    if path and path[corner] then
      -- corners taken exactly (cutting them early runs into door jambs: the rival's nav lesson)
      while path[corner + 1] and flatDist(here, path[corner]) < 0.3 do corner = corner + 1 end
      target = path[corner]
    end
    local d = target - here
    d = Vec(d.x, 0, d.z)
    if flatDist(here, p) < 0.8 then player.steer(nil); return true end
    -- at the end of the path but not at p: p is off the mesh (beside a wall, inside a base it can't enter); this is
    -- as near as it gets (soak 2026-11-29: stood 0.3 m from its last corner in "sledge", and "pistol" timed out)
    if path and not path[corner + 1] and flatDist(here, path[corner]) < 0.3 then player.steer(nil); return true end
    player.steer(d:normalized(), fast and { fast = true } or nil)
    return false
  end
  local function stop() player.steer(nil); path, pathTo = nil, nil end
  local function face(dir) player.teleport(player.position(), dir) end
  local function rivalPos() local r = shared.cb.rival and shared.cb.rival(); return r and r.pos end

  -- tasks: {name, run(ctx, now) -> true when done}
  local tasks = {}
  local function add(name, fn) tasks[#tasks + 1] = { name = name, fn = fn } end
  add("carry", function(c)
    if not c.crate then
      local best, bd = nil, 1e9
      for _, k in ipairs(shared.cb.cratesNear(player.position(), 60)) do
        if k.state == "rest" then local d = flatDist(k.pos, player.position()); if d < bd then best, bd = k, d end end
      end
      if not best then return true end
      c.crate = best
    end
    if not c.carrying then
      if c.crate.state ~= "rest" then return true end
      if walkTo(c.crate.pos) or flatDist(c.crate.pos, player.position()) < 1.3 then
        stop(); c.carrying = shared.cb.pickUpAs("p1", c.crate)
        if not c.carrying then return true end
      end
      return false
    end
    if walkTo(home.pad.centre + home.gate.out * 2.6) then stop(); shared.cb.dropCarried("p1"); return true end
    return false
  end)
  local function wallSpot(out) return foe.gate.pos + sideOf(foe) * -8 + foe.gate.out * out end
  add("sledge", function(c, now)
    if not c.at then
      if not c.equipped then c.equipped = true; shared.cb.equip(me, "sledgehammer") end
      if walkTo(wallSpot(1.4)) then stop(); face(foe.gate.out * -1); c.at = now end
      return false
    end
    if now - (c.hit or 0) > 1.0 then c.hit = now; shared.cb.useHeld("p1") end
    return now - c.at > 9
  end)
  add("c4", function(c, now)
    if not c.thrown then
      if not c.equipped then c.equipped = true; shared.cb.equip(me, "c4") end
      if walkTo(wallSpot(6) + sideOf(foe) * 4) then
        stop(); face(foe.gate.out * -1); player.view("third", -14); shared.cb.useHeld("p1"); c.thrown = now
      end
      return false
    end
    if not c.away then
      if walkTo(wallSpot(15) + sideOf(foe) * 4) or now - c.thrown > 8 then c.away = now end
      return false
    end
    shared.cb.detonate("p1")
    return true
  end)
  local function slideAt(jump)
    return function(c, now)
      local r = rivalPos()
      if not r then return true end
      local d = flatDist(r, player.position())
      if not c.go then
        if d < 10 then c.go = now else walkTo(r) end
        return false
      end
      local to = r - player.position()
      if not c.slid then
        player.steer(Vec(to.x, 0, to.z):normalized(), { fast = true })
        if d < (jump and 5 or 4.2) then player.crouch(true); c.slid = now end
        return now - c.go > 6
      end
      local s = player.slide and player.slide()
      if jump and s == "slide" and not c.jumped and now - c.slid > 0.1 then c.jumped = true; player.jump() end
      if not c.slapped and s and d < 2.5 then c.slapped = true; shared.cb.slapAs("p1", 0.2) end
      if now - c.slid > 2.5 then player.crouch(false); stop(); return true end
      return false
    end
  end
  add("slide", slideAt(false))
  add("slidejump", slideAt(true))
  local function shoot(key, times, every)
    return function(c, now)
      local r = rivalPos()
      if not c.ready then
        if not c.equipped then c.equipped = true; shared.cb.equip(me, key) end
        -- near enough, or as near as the path gets: shoot from there. The rival inside its base: from outside its gate
        -- (the bot chased it through its closed person door: STUCK at the door, then "pistol timed out", 2026-11-29)
        local inside = r and foe.centre and flatDist(r, foe.centre) < (foe.radius or 13)
        local goal = inside and (foe.gate.pos + foe.gate.out * 8) or r
        if not r or (not inside and flatDist(r, player.position()) < 14) or walkTo(goal) then c.ready = now end
        return false
      end
      stop()
      if r then local to = r - player.position(); face(Vec(to.x, 0, to.z):normalized()) end
      if now - (c.last or 0) > every then
        c.last = now; c.n = (c.n or 0) + 1
        local h = shared.cb.held("p1")
        -- a knockout drops what you hold (knockout.lua): take it again
        if not h or h.key ~= key then shared.cb.equip(me, key) end
        shared.cb.useHeld("p1")
      end
      return (c.n or 0) >= times and now - c.last > 1.5
    end
  end
  add("pistol", shoot("pistol", 6, 0.5))
  add("grenade", shoot("grenade", 3, 1.2))
  add("bazooka", shoot("bazooka", 2, 1.6))
  add("meteor", function(c, now)
    if not c.go then shared.cb.equip(me, "meteor_hammer"); c.go = now; shared.cb.meteorAs("p1", 1.2) end
    return now - c.go > 4
  end)
  add("star", function(c, now)
    if not c.go then shared.cb.equip(me, "morning_star"); c.go = now; shared.cb.starAs("p1", 1.4) end
    return now - c.go > 4
  end)
  add("wire", function(c, now)
    if not c.at then
      if walkTo(wallSpot(1.2) + sideOf(foe) * -6) then stop(); c.at = now end
      return false
    end
    player.steer(foe.gate.out * -1)
    if now - (c.jump or 0) > 0.9 then c.jump = now; player.jump() end
    return now - c.at > 6
  end)

  local t0, idx, ctx, started = khy.time(), 0, {}, 0
  local nextLog, lastPos, lastMove = 0, nil, 0
  local rivalLast, rivalMove = nil, 0
  local counts, stuck, overAt, finished, doorOpen = {}, 0, nil, false, false
  hook.Add("Tick", "cb.proof.soak", function()
    local now = khy.time() - t0
    if now < 8 then return end
    if not doorOpen and shared.cb.door then doorOpen = true; shared.cb.door.set("red", true) end -- out through our own gate
    if shared.cb.over then
      -- a match won: play again after 5 s (the soak goes on over several matches)
      stop()
      overAt = overAt or now
      if now - overAt > 5 and cb.restart then print("soak: match over, playing again"); overAt = nil; cb.restart() end
      return
    end
    local p = player.position()
    if shared.cb.isDown and shared.cb.isDown("p1") then stop(); lastMove = now; return end
    if idx == 0 or finished or now - started > 45 then
      if idx > 0 and not finished then print("soak: task " .. tasks[idx].name .. " timed out") end
      finished = false
      player.crouch(false); stop()
      idx = idx % #tasks + 1; ctx = {}; started = now; lastMove = now
      counts[tasks[idx].name] = (counts[tasks[idx].name] or 0) + 1
    end
    local ok, done = pcall(tasks[idx].fn, ctx, now)
    if not ok then print("soak: ERROR in " .. tasks[idx].name .. ": " .. tostring(done)); done = true end
    if done then finished = true end -- the next task on the next tick
    -- stuck: you (walking a task) or the rival not moving
    if not lastPos or flatDist(p, lastPos) > 0.5 then lastPos, lastMove = p, now end
    if pathTo and now - lastMove > 8 then
      stuck = stuck + 1
      local pts = {}
      for i, q in ipairs(path or {}) do pts[#pts + 1] = string.format("%s%.1f %.1f", i == corner and "*" or "", q.x, q.z) end
      print(string.format("soak: STUCK p1 in %s at %.1f %.1f %.1f, path %s", tasks[idx].name, p.x, p.y, p.z, table.concat(pts, " | ")))
      -- out on the open field (not the spawn: the items it drops there pile up as stand-in boxes in the cloud)
      player.teleport(nav and nav.nearest and nav.nearest(Vec(0, 0, 0)) or Vec(0, 0, 0), home.gate.out); lastMove = now; path, pathTo = nil, nil
    end
    local r = shared.cb.rival and shared.cb.rival()
    if r then
      if not rivalLast or flatDist(r.pos, rivalLast) > 0.5 then rivalLast, rivalMove = r.pos, now end
      if now - rivalMove > 30 and r.state ~= "stunned" and r.state ~= "fetch" then
        print(string.format("soak: STUCK rival (%s) at %.1f %.1f %.1f for %.0f s", r.state, r.pos.x, r.pos.y, r.pos.z, now - rivalMove)); rivalMove = now
      end
    end
    if now >= nextLog then
      nextLog = now + 10
      local done = {}
      for _, t in ipairs(tasks) do if counts[t.name] then done[#done + 1] = t.name .. " " .. counts[t.name] end end
      print(string.format("soak: t %.0f task %s at %.1f %.1f %.1f health %s rival %s lua %.0f KB stuck %d (%s)", now, tasks[idx].name, p.x, p.y, p.z,
        tostring(shared.cb.health and shared.cb.health("p1")), r and r.state or "-", collectgarbage("count"), stuck, table.concat(done, ", ")))
    end
  end)
  print("zz_proof.lua: soak (bot player 1 against the rival)")
  return
end
--   KHY_OPTION_PROOF=slapfeel  you (player 1) on the open field take three slaps from 1.2 m in front, as the
--                              rival's would be: a tap shove (push 3), a half charge (push 7) and a sweet-spot
--                              slap (push 11). Every frame for 2.5 s after each: how far the feet moved, the
--                              ragdoll's state, its tilt and rise (the per-frame numbers of the slap's feel).
if mode == "slapfeel" then
  local t0 = khy.time()
  local plan = { { t = 11, push = 3, note = "a tap shove" }, { t = 15, push = 7, note = "a half-charged slap" },
    { t = 19, push = 11, sweet = true, note = "a sweet-spot slap" } }
  local i, watch = 1, nil
  local frame = 0
  hook.Add("Tick", "cb.proof.slapfeel", function()
    frame = frame + 1
    local now = khy.time() - t0
    if now >= 8 and not watch and i == 1 and not plan.placed then
      plan.placed = true
      player.teleport(Vec(-6, 0, 12), Vec(1, 0, 0))
    end
    local step = plan[i]
    if step and step.t > 11 and not step.placed and now >= step.t - 1 then
      step.placed = true -- back to the spot a second before (the body settles there first)
      player.teleport(Vec(-6, 0, 12), Vec(1, 0, 0))
    end
    if step and now >= step.t and not (shared.cb.isDown and shared.cb.isDown("p1")) then
      i = i + 1
      local me = player.position()
      local from = me + player.facing() * 1.2 + Vec(0, 1.1, 0)
      hook.Run("CbSlap", from, player.facing() * -1, step.push, 4, 1.4, "rival", { sweet = step.sweet })
      watch = { at = now, start = me, frame = frame, peak = 0, far = 0, note = step.note }
      print(string.format("proof slapfeel: %s (push %d) at frame %d", step.note, step.push, frame))
    end
    if watch then
      local p = player.position()
      local d = Vec(p.x - watch.start.x, 0, p.z - watch.start.z):length()
      local body = player.body and player.body()
      local info = body and ragdoll and ragdoll.info(body)
      watch.far = math.max(watch.far, d)
      watch.peak = math.max(watch.peak, p.y - watch.start.y)
      local fd = info and info.feet and Vec(info.feet.x - watch.start.x, 0, info.feet.z - watch.start.z):length() or 0
      local pel = info and info.pelvis
      if pel then
        watch.pelFar = math.max(watch.pelFar or 0, Vec(pel.x - watch.start.x, 0, pel.z - watch.start.z):length())
        watch.pelUp = math.max(watch.pelUp or 0, pel.y - watch.start.y)
      end
      print(string.format("slapfeel f %d t %.3f moved %.2f body %.2f pelvis %s up %.2f %s tilt %.0f rise %.2f speed %.2f %s", frame - watch.frame, now - watch.at, d,
        fd, pel and string.format("%.2f/%.2f", Vec(pel.x - watch.start.x, 0, pel.z - watch.start.z):length(), pel.y - watch.start.y) or "-",
        p.y - watch.start.y, info and info.state or "-", info and info.tilt or 0, info and info.rise or 1, khy.timeScale and khy.timeScale() or 1,
        (shared.cb.isDown and shared.cb.isDown("p1")) and "down" or (shared.cb.isStaggered and shared.cb.isStaggered("p1")) and "staggered" or "free"))
      if now - watch.at >= 2.5 then
        print(string.format("proof slapfeel: %s: feet moved at most %.2f m; pelvis at most %.2f m out, %.2f m high", watch.note, watch.far,
          watch.pelFar or 0, watch.pelUp or 0))
        watch = nil
      end
    end
  end)
  print("zz_proof.lua: slapfeel proof")
  return
end
if mode == "knockout" then
  local t0, done, moved = khy.time(), false, false
  local downAt = nil
  -- the time it lay, in the log (BUILD e9955afe5: no lie time to read)
  hook.Add("CbKnockedOut", "cb.proof.knockout", function(who) if who == "p1" then downAt = khy.time() end end)
  hook.Add("CbGotUp", "cb.proof.knockout", function(who)
    if who == "p1" and downAt then print(string.format("proof knockout: lay %.1f s, got up at %.1f s", khy.time() - downAt, khy.time() - t0)) end
  end)
  hook.Add("Tick", "cb.proof.knockout", function()
    local now = khy.time() - t0
    -- from 9 s: a side view, level with the body, 5 m off its side (BUILD e9955afe5: the camera behind you showed the
    -- ragdoll for a second and the feet against the floor could not be judged); it follows the body along the ground
    if moved and camera and camera.hold then
      local p = player.position()
      camera.hold(Vec(p.x, 0.9, p.z + 5), Vec(p.x, 0.5, p.z), { blend = 0 })
    end
    if not moved and now >= 8 then
      moved = true -- out on the open field between the bases, so it falls on grass
      player.teleport(Vec(-6, 0, 12), Vec(1, 0, 0))
    end
    if not done and now >= 11 then -- after the spawn protection
      done = true
      -- a real sweet-spot slap from 1.2 m in front (as the rival's would be):
      -- slap.lua takes its health (the red edge flashes), knockout.lua drops you
      local me = player.position()
      local from = me + player.facing() * 1.2 + Vec(0, 1.1, 0)
      hook.Run("CbSlap", from, player.facing() * -1, 11, 8, 1.4, "rival", { sweet = true })
      print("proof knockout: knocked out " .. tostring(shared.cb.isDown("p1")) .. ", health " .. tostring(shared.cb.health and shared.cb.health("p1")))
    end
  end)
  print("zz_proof.lua: knockout proof")
  return
end
if mode == "climb" then
  local base = shared.cb and shared.cb.bases and shared.cb.bases.red
  if not (base and player and player.steer) then
    print("zz_proof.lua: climb proof needs the red base and the player")
    return
  end
  -- the red gate's wall, and which way is out of the base
  local out = base.gate.out
  local wallX = base.gate.pos.x
  local side = Vec(-out.z, 0, out.x)
  local function at(along, outward, y) return Vec(wallX, 0, base.gate.pos.z) + side * along + out * outward + Vec(0, y, 0) end
  -- two crate-coloured steps against the wall, 12 m along from the gate:
  -- 1 m and 2 m tall, 1.4 m deep (stand-ins for a crate stack)
  local ALONG = -12
  local CRATE = Vec(0.6, 0.42, 0.3)
  physics.box { pos = at(ALONG, 0.15 + 0.7 + 1.4, 0.5), size = Vec(1.4, 1.0, 1.4), static = true, color = CRATE }
  physics.box { pos = at(ALONG, 0.15 + 0.7, 1.0), size = Vec(1.4, 2.0, 1.4), static = true, color = CRATE }
  -- a low slab against the wall, 18 m along (a stand-in for rubble at its
  -- foot): the engine's wall climb ran up the wall from there (TASKS 1.44)
  physics.box { pos = at(-18, 0.15 + 0.9, 0.175), size = Vec(1.8, 0.35, 1.8), static = true, color = Vec(0.5, 0.2, 0.15) }
  local plan = {
    { t = 0, go = at(-6, 9, 0), dir = -out, note = "run and jump at the bare 4.5 m wall" },
    { t = 8, go = at(ALONG, 9, 0), dir = -out, note = "up the steps and jump for the top" },
    { t = 22, go = at(-18, 6.8, 0), dir = -out, note = "run onto the slab and jump at the wall (the wall climb ran up from here)" },
    { t = 29, go = at(ALONG + 2, 0, 4.6), dir = side, nojump = true, still = true, note = "stood on the wall's top, in the wire" },
    { t = 33, stop = true },
  }
  -- KHY_OPTION_FROM=22: start the plan that many seconds in (skip the first tries)
  local from = tonumber(khy.option and khy.option("from") or "") or 0
  local start, step, nextJump, nextLog = khy.time() - from, 0, 0, 0
  hook.Add("Tick", "cb.proof.wire", function()
    local now = khy.time() - start
    local nxt = plan[step + 1]
    if nxt and now >= nxt.t then
      step = step + 1
      if nxt.stop then
        player.steer(nil)
        print("proof wire: done, health " .. tostring(shared.cb.health and shared.cb.health("p1")))
      else
        player.teleport(nxt.go, nxt.dir)
        print("proof wire: " .. nxt.note)
        nextJump = khy.time() + 1.6
      end
    end
    local cur = plan[step]
    if not cur or cur.stop then return end
    player.steer(not cur.still and cur.dir or nil)
    if not cur.nojump and khy.time() >= nextJump then
      player.jump()
      nextJump = khy.time() + 0.9
    end
    if khy.time() >= nextLog then
      nextLog = khy.time() + 0.5
      local p = player.position()
      print(string.format("proof wire: t %.1f feet %.2f %.2f %.2f grip %s health %s", now, p.x, p.y, p.z,
        tostring(player.grip()), tostring(shared.cb.health and shared.cb.health("p1"))))
    end
  end)
  print("zz_proof.lua: climb proof (three tries at the red wall, then on its top)")
  return
end
--   KHY_OPTION_PROOF=online  two copies of the game, one KHY_NET=host and one
--                            KHY_NET=join:127.0.0.1 (online.lua): both log once a
--                            second who they see and how much of each base's
--                            wall stands. 4 s after joining the joiner sets off a
--                            C4 on the red wall (the host must break it, both
--                            logs show it go down), at 7 s it shoots through
--                            the host's body (the host's log: "p1 shot by net...").
--                            The host steps 2 m at 10 s and blows the blue house
--                            down at 14 s: both logs say the match is over.
if mode == "online" and cbnet then
  local bases = shared.cb.bases
  local joinedAt, did = nil, {}
  local function standing(id)
    if not (id and breakable.standing) then return -1 end
    local s, total = breakable.standing(id)
    return total > 0 and s / total or -1
  end
  local function wallSpot()
    local b = bases.red
    for _, part in ipairs(b.wall.parts) do
      if part.kind == "panel" then return b.centre + part.pos end
    end
    return b.centre + b.wall.parts[1].pos
  end
  timer.Create("cb.proof.online", 1, 0, function()
    local r, on = cbnet.state()
    local rs = cbnet.remotes()
    local seen = {}
    for _, x in ipairs(rs) do seen[#seen + 1] = string.format("%s#%d at %.1f,%.1f held %d", x.name, x.id, x.pos.x, x.pos.z, x.held) end
    local me = shared.cb.people.p1
    print(string.format("proof online: %s %s, me %s at %.1f,%.1f; red wall %.3f, blue wall %.3f; sees %s",
      r, on and "on" or "off", me.team, me.pos().x, me.pos().z, standing(bases.red.wall.structure), standing(bases.blue.wall.structure),
      #seen > 0 and table.concat(seen, "; ") or "nobody"))
  end)
  hook.Add("MatchOver", "cb.proof.online", function(winner) print("proof online: match over, " .. winner .. " wins") end)
  hook.Add("Think", "cb.proof.online", function()
    local r, on = cbnet.state()
    if not on or #cbnet.remotes() == 0 then return end
    joinedAt = joinedAt or khy.time()
    local t = khy.time() - joinedAt
    if r == "host" then
      -- the host walks 2 m (the joiner's log sees its body follow), then blows the blue house down
      if t > 10 and not did.walk then
        did.walk = true
        player.teleport(player.position() + Vec(2, 0, 0))
        print("proof online: the host steps 2 m along x")
      end
      if t > 14 and not did.demolish then
        did.demolish = true
        local b = bases.blue
        for _, part in ipairs(b.parts) do
          if part.kind ~= "footing" then breakable.blast(b.centre + part.pos, 2.2, 4e6, 8) end
        end
        print("proof online: the host blows the blue house down")
      end
      return
    end
    if t > 4 and not did.c4 then
      did.c4 = true
      local at = wallSpot()
      print(string.format("proof online: the joiner's C4 goes off on the red wall at %.1f,%.1f,%.1f", at.x, at.y, at.z))
      if shared.cb.attack then shared.cb.attack("p1") end
      shared.cb.boom(at, shared.cb.file("items").c4, "p1")
    end
    if t > 7 and not did.shot then
      did.shot = true
      local host = cbnet.remotes()[1]
      local from = host.pos + Vec(3, 1.2, 0)
      print(string.format("proof online: the joiner shoots through %s at %.1f,%.1f", host.name, host.pos.x, host.pos.z))
      hook.Run("CbShot", host.pos + Vec(-1, 1.2, 0), Vec(-1, 0, 0), 12, "p1", from)
    end
  end)
end

-- KHY_OPTION_PROOF=ring (KHY_OPTION_LEVEL=ring): the Ring map from above, then one house close up as a blast takes a
-- corner out (town.lua's houses break like the bases); the log says how much of each house stands.
if mode == "ring" then
  local t0 = khy.time()
  local blasted = false
  hook.Add("Tick", "cb.proof.ring", function()
    if not (camera and camera.hold) then return end
    local now = khy.time() - t0
    local town = shared.cb.town or {}
    local h = town[1]
    if now < 3 or now > 9 or not h then -- (after 9 s the whole map again: the buddies dropping onto every base)
      camera.hold(Vec(0, 95, 80), Vec(0, 0, 0), { blend = 0 })
    else
      local c = h.centre
      camera.hold(c + Vec(-14, 12, -20), c + Vec(0, 3, 0), { blend = 0 })
      if now > 4.5 and not blasted then
        blasted = true
        -- the same corner of the house however town.TURN turned it (G499)
        local a = math.rad(shared.cb.townTurn or 0)
        local off = Vec(-6 * math.cos(a) + -5 * math.sin(a), 2, 6 * math.sin(a) + -5 * math.cos(a))
        local n = breakable.blast(c + off, 3.5, 900, 8)
        print(string.format("proof ring: %.1f s: blast on house 1, %d bonds broke", now, n or 0))
      end
    end
  end)
  timer.Create("cb.proof.ring.log", 2, 0, function()
    local parts = {}
    for i, h in ipairs(shared.cb.town or {}) do
      local s, t = breakable.standing(h.structure)
      parts[#parts + 1] = string.format("house %d %.0f%%", i, t > 0 and 100 * s / t or 0)
    end
    print(string.format("proof ring: %.1f s: %s", khy.time() - t0, table.concat(parts, ", ")))
  end)
end

-- KHY_OPTION_PROOF=basefps (phones; with KHY_OPTION_PERFOFF and KHY_OPTION_CAMERA_FADE=0 to take parts out): you stand
-- in your base's house looking in, and every 5 s the log gives the frame rate (average and worst frame) of those 5 s.
-- BUILD n133: 22-23 FPS in the base on the phone; one run per switch tells what costs.
if mode == "basefps" then
  local t0, placed = khy.time(), false
  local frames, sum, worst = 0, 0, 0
  hook.Add("Tick", "cb.proof.basefps", function()
    local b = shared.cb.bases and shared.cb.bases.red
    if not placed and b and b.house and khy.time() - t0 > 1 then
      placed = true
      player.teleport(b.house + Vec(-2, 0.1, 0))
    end
    local dt = khy.dt()
    frames, sum, worst = frames + 1, sum + dt, math.max(worst, dt)
  end)
  timer.Create("cb.proof.basefps.log", 5, 0, function()
    if frames > 0 then
      print(string.format("proof basefps: %.0f s: %.1f fps average, worst frame %.1f ms (%d frames; perfoff '%s', camera_fade %s)",
        khy.time() - t0, frames / sum, worst * 1000, frames, khy.option("perfoff") or "", khy.option("camera_fade") or "on"))
    end
    frames, sum, worst = 0, 0, 0
  end)
end

-- KHY_OPTION_PROOF=reequip (G503): a bazooka, one rocket fired, a second bazooka given: the log says what the hand holds,
-- how many rockets, and how many items went down on the ground (the smash film's second bazooka dropped the first).
if mode == "reequip" then
  local me = shared.cb.people and shared.cb.people.p1
  local dropped = 0
  hook.Add("CbPickupPlaced", "cb.proof.reequip", function(_, team) if team == "loose" then dropped = dropped + 1 end end)
  local function say(what)
    local h = shared.cb.held and shared.cb.held("p1")
    print(string.format("proof reequip: %s: holds %s, %s left, %d dropped on the ground", what, h and h.key or "nothing",
      tostring(h and h.left), dropped))
  end
  timer.Simple(1, function() shared.cb.equip(me, "bazooka"); say("bazooka given") end)
  timer.Simple(1.5, function() shared.cb.useHeld("p1"); say("one rocket fired") end)
  timer.Simple(3, function() shared.cb.equip(me, "bazooka"); say("second bazooka given") end)
  timer.Simple(3.2, function() shared.cb.equip(me, "sledgehammer"); shared.cb.equip(me, "sledgehammer"); say("two sledgehammers given") end)
end

if mode ~= "chase" then return end
local rival = shared.cb and shared.cb.rival
if not rival then
  print("zz_proof.lua: no rival to follow (KHY_OPTION_RIVAL=0?)")
  return
end

local BACK, UP, AHEAD = 4.5, 2.2, 3.0 -- metres behind, above, and how far ahead it looks
local EASE = 3.0                      -- 1/s: how fast the camera swings round after a turn
local heading = rival().facing
local nextLog = 0
local dist -- m from the head to the eye now (eased back out after a pull-in)
if ui.crosshair then ui.crosshair(false) end -- the player's aim mark would sit on the rival

hook.Add("Tick", "cb.proof", function(dt)
  local r = rival()
  -- ease the heading, so a corner on the rival's path is a smooth swing
  local k = math.min(1, EASE * (dt or 1 / 60))
  local h = heading + (r.facing - heading) * k
  if h:length() > 1e-3 then heading = h:normalized() end
  local head = r.pos + Vec(0, 1.6, 0)
  local want = r.pos - heading * BACK + Vec(0, UP, 0)
  local to = want - head
  local dir, len = to:normalized(), to:length()
  -- pulled in front of anything between it and the rival: standing wall parts
  -- and physics bodies. Not the boxes of broken parts any more: after a breach
  -- they kept the eye so close the rival's back filled a third of the frame
  -- (PC MVP14 at 170 s). Passing through loose pieces is the engine's camera
  -- collision (engine thread).
  local target
  local clear = camera.clear -- the engine's camera test: poles, cracks, solid pieces
  if clear then
    target = math.max(0.6, ((clear(head, want, { radius = 0.2, rays = 6 }) or want) - head):length())
  else
    local hit = physics.raycast(head, dir, len)
    local part = shared.cb.rayParts and shared.cb.rayParts(head, dir, len)
    local d = math.min(hit and hit.distance or len, part and not part.inside and part.distance or len)
    target = d < len and math.max(0.6, d - 0.3) or len
  end
  -- in at once, back out gently to the normal distance (the list thread:
  -- after the breach it stayed so close the rival's back filled the frame)
  dist = math.min(target, (dist or target) + 2.5 * (dt or 1 / 60))
  local eye = head + dir * dist
  local look = r.pos + heading * AHEAD + Vec(0, 1.0, 0)
  camera.hold(eye, look, { blend = 0 })
  if khy.time() >= nextLog then
    nextLog = khy.time() + 5
    print(string.format("proof: rival %s at %.1f %.1f, facing %.2f %.2f%s", r.state, r.pos.x, r.pos.z,
      r.facing.x, r.facing.z, r.carrying and ", carrying a crate" or ""))
  end
end)
print("zz_proof.lua: chase camera behind the rival")


