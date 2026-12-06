-- hit_kick.lua (test): the camera's kick on a hit (engine impact kick, B.impact kinds; KD 2026-12-05 game feel).
-- --frames 340, KHY_OPTION_HUT_MODEL=none. At frame 100 a sledge hit at force 1 on a wall ahead (its normal toward the
-- camera), at frame 180 a hammer hit, at frame 260 a hammer ringing off steel (kind ring). TEST lines: how far the view turned (degrees) and the field of view each frame of
-- the jolt, the peak, and that it is back within 0.1 degree. The kinds' kick alone: their shake is left out.
local f, base, peak, hitAt, label = 0, nil, 0, nil, nil
local function angle(a, b) return math.deg(math.acos(math.max(-1, math.min(1, a:dot(b))))) end
hook.Add("Think", "zz_kick", function()
  f = f + 1
  local fwd = camera.forward()
  if f == 99 or f == 179 or f == 259 then base = fwd end
  if f == 100 or f == 180 or f == 260 then
    label = ({ [100] = "sledge", [180] = "hammer", [260] = "ring" })[f]
    hitAt, peak = f, 0
    -- the kind's kick alone (no shake: its wobble would hide how far the kick turns the view)
    local K = shared.balance.impact.kinds[label]
    impact.define("zz_" .. label, { shake = 0, hit_stop = 0, lines = 0, kick = K.kick, kick_seconds = K.kick_seconds,
      fov_punch = K.fov_punch or 0, fx = false, sound = false })
    local did = impact.hit { at = player.position() + fwd * 1.2 + Vec(0, 1.4, 0), normal = fwd * -1, force = 1,
      kind = "zz_" .. label, fx = false, sound = false }
    print(("TEST %s hit: kick %.2f deg, shake %.2f"):format(label, did.kick or 0, did.shake or 0))
  end
  if hitAt and f > hitAt and f <= hitAt + 30 then
    local a = angle(fwd, base)
    peak = math.max(peak, a)
    if (f - hitAt) % 3 == 1 then print(("TEST %s frame +%d: view %.2f deg off, fov %.1f"):format(label, f - hitAt, a, camera.fov())) end
    if f == hitAt + 30 then print(("TEST %s peak %.2f deg, after 0.5 s %.2f deg off"):format(label, peak, a)) end
  end
end)
