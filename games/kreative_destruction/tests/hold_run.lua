-- hold_run.lua: a held tool while walking and running (Kees 2026-11-30: "when I run with the hammer the arm flings
-- around; held things should stay still"). The claw hammer in hand (KHY_OPTION_GIVE=claw or the start tool), --frames
-- 420. He walks 2 s and runs 3 s in a straight line. TEST line: how far the holding hand moves in the body's frame
-- (side, up, ahead; mm) over each stretch, and the most it moves in one frame. Still = a few cm of bob.
local f = 0
local stretch = {}
local function inBody(p)
  local me, fw = player.position(), player.facing()
  fw = Vec(fw.x, 0, fw.z):normalized()
  local right = Vec(-fw.z, 0, fw.x)
  local d = p - me
  return Vec(d:dot(right), d.y, d:dot(fw))
end
local function track(name, b)
  local s = stretch[name] or { lo = b, hi = b, worst = 0 }
  if s.last then s.worst = math.max(s.worst, (b - s.last):length()) end
  s.last = b
  s.lo = Vec(math.min(s.lo.x, b.x), math.min(s.lo.y, b.y), math.min(s.lo.z, b.z))
  s.hi = Vec(math.max(s.hi.x, b.x), math.max(s.hi.y, b.y), math.max(s.hi.z, b.z))
  stretch[name] = s
end
hook.Add("Think", "zz_hold_run", function()
  f = f + 1
  if f == 20 then player.teleport(Vec(-6, 0, 12), Vec(0, 0, -1)); print("TEST holding: " .. tostring(player.held and player.held())) end
  if f == 60 then player.steer(Vec(0, 0, -1), { slow = true }) end
  if f == 200 then player.steer(Vec(0, 0, -1)) end
  if f == 400 then player.steer(nil) end
  local hand = player.hand and player.hand()
  if hand then
    if f > 90 and f < 195 then track("walk", inBody(hand)) end
    if f > 230 and f < 395 then track("run", inBody(hand)) end
  end
  if khy.option("sidecam") and f > 40 then
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 2.4 + fw * 0.6 + Vec(0, 1.3, 0), me + Vec(0, 1.0, 0), { blend = 0 })
  end
  if f == 405 then
    for _, n in ipairs({ "walk", "run" }) do
      local s = stretch[n]
      if s then
        local r = s.hi - s.lo
        print(("TEST %s: hand range in the body side %.0f up %.0f ahead %.0f mm, most in a frame %.0f mm"):format(n, r.x * 1000, r.y * 1000, r.z * 1000, s.worst * 1000))
      end
    end
  end
end)
