-- carry_pick_grip.lua: where the hands go while a board is picked up (Kees 16 Dec 00:22: grip points "near-instant,
-- side by side round the centre, never crossed"; PlayerBody gripCentreOn, KHY_OPTION_GRIP_CENTRE=0 the before).
-- carry_grips.lua measures the grips once held, which gripCentreOn does not touch (BUILD 8041047ae: before = after
-- there); this one measures the bend down. --frames 280, before and after.
-- A 1.0 x 0.08 x 0.45 m board (two hands, Front: the centre grip is for two hands only) is turned 0, 45 and 90 degrees
-- to you, one at a time; from 20 to 60 frames after it is held (the quick pick holds it in a frame: BUILD 16 Dec
-- measured only the frame before it, the hands still at the body 1.46 m from the board) the hands' gap, their middle
-- against the board's middle and which side each is on (in your own right axis) are logged.
-- TEST lines per board: frames to held, the hands' gap (mean, widest), the hands' middle from the board's middle (m,
-- worst), and CROSSED frames (the left hand right of the right hand).
local f, body, at, turn, s = 0, nil, 0, 0, nil
local turns = { 0, 45, 90 }
local EACH = 80
local function reset() s = { n = 0, gap = 0, wide = 0, off = 0, crossed = 0, held = nil } end
hook.Add("Think", "zz_pickgrip", function()
  f = f + 1
  local i = math.floor((f - 20) / EACH) + 1
  local t = (f - 20) % EACH
  if f < 20 or i > #turns + 1 then return end
  if t == 0 and s and turn then
    print(("TEST board at %d deg: held after %s frames, hands apart mean %.2f widest %.2f m, hands' middle off the board's middle %.2f m worst, crossed %d frames, held in %s with %s hands (grip centre %s)"):format(
      turn, s.held and tostring(s.held) or "never", s.n > 0 and s.gap / s.n or 0, s.wide, s.off, s.crossed, tostring(s.grip), tostring(s.hands),
      khy.option("grip_centre") == "0" and "off" or "on"))
    carry.drop()
  end
  if i > #turns then return end
  if t == 0 then
    turn = turns[i]
    reset()
    player.teleport(Vec(0, 0, 10), Vec(0, 0, -1))
    local r = math.rad(turn)
    local st = breakable.structure { pos = Vec(0, 0, 8.6), ground = false, parts = {
      { pos = Vec(0, 0.05, 0), size = Vec(1.0, 0.08, 0.45), quat = { x = 0, y = math.sin(r / 2), z = 0, w = math.cos(r / 2) }, material = "wood", chunk = 1.0, grain = "x" } } }
    body = st and (breakable.release(st, 1, Vec(0, 0, 0)) or {})[1]
  end
  if t == 10 and body then
    player.stow(true)
    at = f
    shared.carryPickUp(carry.piece(body))
  end
  if t > 10 and body and not s.held and carry.held() then
    s.held = f - at
    s.hands = carry.hands and carry.hands() or -1
    local g = { carry.grip and carry.grip() }
    s.grip = tostring(g[1])
  end
  -- (measured once held: before it the hands are still at your body)
  if body and s.held and f - at >= s.held + 20 and f - at <= s.held + 60 then -- (settled: BUILD r3 read 1.46 m right after, the board still on its way up)
    local l, r = player.bone("hand_l"), player.bone("hand_r")
    local p = carry.held() or carry.piece(body)
    if l and r and p and p.pos then
      local fw = player.facing()
      local right = Vec(-fw.z, 0, fw.x)
      local gap = (Vec(r.x - l.x, 0, r.z - l.z)):length()
      local mid = (l + r) * 0.5
      s.n, s.gap, s.wide = s.n + 1, s.gap + gap, math.max(s.wide, gap)
      s.off = math.max(s.off, (Vec(mid.x - p.pos.x, 0, mid.z - p.pos.z)):length())
      if (l - r):dot(right) > 0 then s.crossed = s.crossed + 1 end
    end
  end
end)
