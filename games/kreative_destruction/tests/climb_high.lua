-- climb_high.lua: climbing a 2.1 m block (BUILD's PC check 2026-12-01: "KD climbing a 2.1 m block floats up bent over, hands
-- never touch the edge", with the hammer and with empty hands; the same on KD before the shared player). --frames 400.
-- A static block 2.1 m high and 3 m deep, its near face at z 9.5; he walks at it and jumps 0.75 m short of it
-- (KHY_OPTION_PACE=walk|run, KHY_OPTION_JUMPAT=m, KHY_OPTION_HOLD=1: a stand-in tool in hand, =low: held low as the claw hammer, KHY_OPTION_TRACE=1: bones every 2 frames). TEST lines: each hand's
-- nearest approach to the edge (the top's near line) while he rises, and the frames a hand is within 6 cm of it.
local f = 0
local EDGE_Y, EDGE_Z = 2.1, 9.5
local best = { l = 9, r = 9 }
local near = { l = 0, r = 0 }
local jumped = false
hook.Add("Think", "zz_climb_high", function()
  f = f + 1
  if f == 15 then
    local g = terrain and terrain.exists and terrain.exists() and terrain.height(-6, 9) or 0
    physics.box { pos = Vec(-6, g + 1.05, 8), size = Vec(2.4, 2.1, 3.0), static = true, color = Vec(0.5, 0.35, 0.2) }
    EDGE_Y = g + 2.1
    local hit = physics.raycast(Vec(-6, 5, 9), Vec(0, -1, 0), 10)
    print(("TEST ground %.2f, the block's top hit at %s"):format(g, hit and string.format("%.2f", hit.point and hit.point.y or 5 - hit.distance) or "nothing"))
  end
  if f == 20 then
    player.teleport(Vec(-6, 0, 13), Vec(0, 0, -1))
    -- KHY_OPTION_HOLD=1: something held in the right hand (the cloud has no Synty hammer: KD's magnet model stands in)
    -- KHY_OPTION_HOLD=low: held as KD holds the claw hammer (00_balance.lua: low, restTilt 110, grip 0.12), the arm hanging
    local hold = khy.option("hold")
    if hold == "1" then player.hold(models.load("models/magnet.obj"), { grab = true, kg = 1.5 }) end
    if hold == "low" then player.hold(models.load("models/magnet.obj"), { grab = true, kg = 1.57, low = true, restTilt = 110, grip = 0.12 }) end
  end
  if f == 40 then print("TEST holding: " .. tostring(player.held and player.held())) end
  local pace = khy.option("pace") or "walk"
  local jumpAt = tonumber(khy.option("jumpat") or "0.75")
  if f == 60 then player.steer(Vec(0, 0, -1), { slow = pace == "walk" }) end
  local p = player.position()
  if f > 60 and not jumped and p.z < EDGE_Z + jumpAt then
    jumped = true
    player.jump()
    print(("TEST jump at frame %d, z %.2f"):format(f, p.z))
  end
  if jumped and f < 360 then
    for side, bone in pairs({ l = "middle_01_l", r = "middle_01_r" }) do
      local h = player.bone(bone)
      if h then
        local d = math.sqrt((h.y - EDGE_Y) ^ 2 + (h.z - EDGE_Z) ^ 2)
        if d < best[side] then best[side] = d end
        if d < 0.06 then near[side] = near[side] + 1 end
      end
    end
  end
  if f % 10 == 0 and jumped and f < 360 then
    local hl, hr = player.bone("middle_01_l"), player.bone("middle_01_r")
    print(("TEST f %d x %.2f body y %.2f z %.2f knuckles l y %.2f z %.2f r y %.2f z %.2f"):format(f, p.x, p.y, p.z, hl.y, hl.z, hr.y, hr.z))
  end
  if f == 300 then player.steer(nil) end
  if jumped and f % 2 == 0 and f < 260 and khy.option("trace") then
    local s = {}
    for _, b in ipairs({ "middle_01_l", "middle_01_r", "hand_l", "hand_r", "spine_03", "pelvis" }) do
      local q = player.bone(b)
      s[#s + 1] = ("%s %.2f %.2f"):format(b, q.y, q.z)
    end
    print("TEST trace " .. f .. " " .. table.concat(s, " "))
  end
  if khy.option("sidecam") and f > 40 then
    camera.hold(Vec(p.x + 2.8, p.y + 1.3, EDGE_Z + 0.3), Vec(p.x, p.y + 1.2, EDGE_Z), { blend = 0 })
  end
  if f == 365 then
    print(("TEST nearest to the edge: left %.0f mm, right %.0f mm; frames within 6 cm: left %d, right %d"):format(best.l * 1000, best.r * 1000, near.l, near.r))
    print(("TEST end: body y %.2f z %.2f"):format(p.y, p.z))
  end
end)
