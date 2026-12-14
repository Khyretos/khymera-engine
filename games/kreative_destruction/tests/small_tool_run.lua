-- small_tool_run.lua: a small tool rides the run (Kees 14 Dec 15:13: "the walk with the hammer ... just give it the
-- regular run animation with the hammer in it ... I don't know why the wrist has a 90-degree bend"). From the game's
-- start spot on town 1's street he walks 2 s and runs 2 s with empty hands, turns round, and does the same with the
-- claw hammer. A side camera follows him all the way. --frames 330.
-- TEST lines per stretch: the right wrist's bend (degrees between the forearm and the hand: most and mean) and how far the
-- right hand swings fore and aft in the body's frame (mm). PASS: with the claw the wrist bends at most 15 deg more than
-- with empty hands, and the hand swings at least half as far (the run's own arm swing, the hammer in the hand).
-- Shots: f125 empty run, f215 claw walk, f280 claw run (the log's 'shoot this frame' lines). Before/after:
-- KHY_OPTION_SMALL_TOOL_SWING=0 is the old held-still hammer.
local f = 0
local stats = {}
local function angle(a, b)
  local c = a:normalized():dot(b:normalized())
  return math.deg(math.acos(math.max(-1, math.min(1, c))))
end
local function measure(name)
  local lo, ha, fi = player.bone("lowerarm_r"), player.bone("hand_r"), player.bone("middle_01_r")
  if not (lo and ha and fi) then return end
  local me, fw = player.position(), player.facing()
  fw = Vec(fw.x, 0, fw.z):normalized()
  local bend = angle(ha - lo, fi - ha)
  local ahead = (ha - me):dot(fw)
  local s = stats[name] or { most = 0, sum = 0, n = 0, lo = ahead, hi = ahead }
  s.most, s.sum, s.n = math.max(s.most, bend), s.sum + bend, s.n + 1
  s.lo, s.hi = math.min(s.lo, ahead), math.max(s.hi, ahead)
  stats[name] = s
end
local function report(name)
  local s = stats[name]
  if not s then print("TEST " .. name .. ": no bones measured") return end
  print(("TEST %s: wrist bend most %.0f deg, mean %.0f deg; the hand swings %.0f mm fore and aft (%d frames)")
    :format(name, s.most, s.sum / s.n, (s.hi - s.lo) * 1000, s.n))
end
local away
hook.Add("Think", "zz_small_tool_run", function()
  f = f + 1
  if f == 10 then
    if player.cameraFade then player.cameraFade(false) end
    player.hold(nil)
    local fw = player.facing()
    away = Vec(fw.x, 0, fw.z):normalized()
    print("TEST start at " .. tostring(player.position()) .. ", hands empty")
  end
  if f == 30 then player.steer(away, { slow = true, upTo = 16 }) end
  if f == 90 then player.steer(away, { upTo = 13 }) end
  if f == 150 then
    player.steer(nil)
    shared.state.tools.claw = true
    shared.tools.equip("claw")
    print("TEST holding " .. tostring(shared.state.tool))
  end
  if f == 165 then player.steer(away * -1, { slow = true, upTo = 16 }) end
  if f == 225 then player.steer(away * -1, { upTo = 13 }) end
  if f == 290 then player.steer(nil) end
  if f > 45 and f < 90 then measure("empty walk") end
  if f > 105 and f < 150 then measure("empty run") end
  if f > 180 and f < 225 then measure("claw walk") end
  if f > 240 and f < 290 then measure("claw run") end
  if f == 125 or f == 215 or f == 280 then print(("TEST side view, shoot this frame (f%d)"):format(f)) end
  if f > 12 then
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 2.6 + fw * 0.4 + Vec(0, 1.2, 0), me + Vec(0, 1.0, 0), { blend = 0 })
  end
  if f == 300 then
    for _, n in ipairs({ "empty walk", "empty run", "claw walk", "claw run" }) do report(n) end
    local e, c = stats["empty run"], stats["claw run"]
    if e and c then
      local okBend = c.most <= e.most + 15
      local okSwing = (c.hi - c.lo) >= 0.5 * (e.hi - e.lo)
      print(("TEST %s small tool run: wrist %s, swing %s"):format((okBend and okSwing) and "PASS" or "FAIL",
        okBend and "as the empty run's" or "bent past the empty run's", okSwing and "the run's own" or "held still"))
    else
      print("TEST FAIL small tool run: no measures")
    end
  end
end)
