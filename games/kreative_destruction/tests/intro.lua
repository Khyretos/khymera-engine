-- intro.lua (test): the first morning (scripts/intro.lua, G231). --frames 2400, KHY_OPTION_SAVE=off (a new game),
-- KHY_OPTION_METEOR=off. The player walks up to the contractor and presses E, signs with E as a pad player does (the
-- name field left empty: "New guy"), then walks to the foreman when he calls; his lines move on by themselves.
-- TEST lines: each step and the frame it came, the name kept, the tool in the hands after the handover, how far the car got before it went, the foreman's work order hidden
-- during the intro and shown after, and its first task. With --shots the camera holds on the contractor, the contract,
-- the car and the foreman.
local f, called = 0, false
local talkLogged = false
local function nearContractor() return Vec(1.8, 0, 0.2) end
local SITE = shared.site
local start = SITE.start
local seen = {}
hook.Add("IntroStep", "zz_intro", function(step)
  seen[#seen + 1] = step
  print(("TEST f%d step %s"):format(f, step))
  if step == "handover" then print(("TEST handover: name %s, in the hands %s"):format(tostring(shared.state.playerName), tostring(shared.state.tool))) end
end)
hook.Add("IntroDone", "zz_intro", function(skipped)
  print(("TEST f%d intro done (skipped %s), work order task 1: %s"):format(f, tostring(skipped), shared.foreman.steps[1].task))
end)
local carX
hook.Add("Think", "zz_intro", function()
  f = f + 1
  local st = shared.intro.step()
  if f == 5 then print(("TEST start: step %s, introDone %s"):format(st, tostring(shared.state.introDone))) end
  if f == 30 then player.teleport(start + nearContractor(), Vec(0, 0, 1)) end
  if f == 40 and st == "greet" then shared.intro.press() end
  if f == 60 and st == "contract" then
    print("TEST contract open, panel " .. tostring(shared.panelOpen))
    camera.hold(start + Vec(1, 1.7, -0.5), start + Vec(1.8, 1.4, 1.4), { blend = 0 })
  end
  if f == 70 and st == "contract" then shared.intro.press() end -- the pad's way: E signs with what the field holds
  if st == "leave" then
    local c = shared.intro.car()
    if c then carX = c.x end
  end
  if st == "leave" and f % 60 == 0 then camera.hold(start + Vec(0, 2.5, -3), shared.intro.car(), { blend = 0 }) end
  -- (15 Dec) the box comes before the foreman's call: open it and take the hammer and the magnet
  if st == "box" and f % 30 == 0 and shared.welcomeBox then
    local W = shared.welcomeBox.state and shared.welcomeBox.state()
    print(("TEST f%d box mission: open %s, items %s"):format(f, tostring(W and W.open), tostring(W and W.items)))
    shared.welcomeBox.open(); shared.welcomeBox.take("hammer"); shared.welcomeBox.take("magnet")
  end
  if st == "leave" and f % 30 == 0 and shared.intro.contractorSeated then
    print(("TEST f%d contractor seated in the car %s"):format(f, tostring(shared.intro.contractorSeated())))
  end
  if st == "call" and not called then
    called = true
    print(("TEST f%d the foreman calls; work order shown %s"):format(f, tostring(shared.foreman.cardShown and shared.foreman.cardShown())))
    camera.release()
    -- (G767, BUILD 322e12fe7: from spot + (0, 0, 2) facing -z the camera faced the base office's dark wall during his
    -- talk, him out of view: stand in front of him, the way he looks, facing him)
    local front = shared.foreman.front or (shared.foreman.spot + Vec(0, 0, 2))
    local toHim = Vec(shared.foreman.spot.x - front.x, 0, shared.foreman.spot.z - front.z)
    player.teleport(front, toHim:length() > 0.01 and toHim:normalized() or Vec(0, 0, -1))
    print(("TEST f%d the foreman's clip: %s"):format(f, tostring(shared.foreman.clip)))
  end
  -- (G767, BUILD 15ad44dee: the chase camera behind him showed the player's back, the foreman half hidden behind it.)
  -- While he calls: a camera over the player's right shoulder, on the foreman's face. During the talk the game holds
  -- its own camera on him (intro.lua talkCamera, G767): the test leaves it alone, so the shots show the game's view.
  if st == "talk" and not talkLogged then
    talkLogged = true
    print(("TEST f%d talk: the game's camera on the foreman %s (want false: you look round freely)"):format(f, tostring(shared.intro.cameraHeld and shared.intro.cameraHeld())))
  end
  if st == "call" and called then
    local sp, front = shared.foreman.spot, shared.foreman.front or (shared.foreman.spot + Vec(0, 0, 2))
    local to = Vec(sp.x - front.x, 0, sp.z - front.z)
    to = to:length() > 0.01 and to:normalized() or Vec(0, 0, -1)
    local right = Vec(-to.z, 0, to.x)
    local head = front + Vec(0, 1.6, 0)
    local want = front - to * 1.0 + right * 0.6 + Vec(0, 1.75, 0)
    local hit = physics.raycast(head, (want - head):normalized(), (want - head):length())
    if hit then want = head + (want - head):normalized() * math.max(0.2, hit.distance - 0.2) end -- kept out of a wall
    camera.hold(want, sp + Vec(0, 1.1, 0), { blend = 0.1 })
  end
  if st == "talk" and f % 90 == 0 then shared.intro.press() end -- E through his lines (one more since the waiver, G315)
  if f == 2350 then
    print(("TEST talk ended with the foreman's clip %s"):format(tostring(shared.foreman.clip)))
    print(("TEST end: steps %s, car got to x %.1f, step now %s, work order shown %s"):format(table.concat(seen, " > "),
      carX or -1, st, tostring(shared.foreman.cardShown())))
  end
end)
-- G315: signing is the waiver too (free run of the yard)
hook.Add("WaiverSigned", "zz_intro_waiver", function(name)
  print(("TEST waiver signed by %s at frame %d: yard access %s"):format(tostring(name), f, tostring(shared.state.yardAccess)))
end)
