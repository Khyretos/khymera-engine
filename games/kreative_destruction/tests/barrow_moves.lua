-- barrow_moves.lua (test): the wheelbarrow's hard turn from standstill and a jump while pushing (Round 7b, BUILD
-- 2026-12-02 asked for both). Takes the barrow where the level stands it (scripts/wheelbarrow.lua), then:
--   back: the stick straight back for 2 s: the barrow comes back with the body, neither turning (K1, 2026-12-03).
--   turn: from standing still, the stick hard round (120 degrees) for 2 s. TEST lines: the body's fastest turn (deg/s, from
--         one frame's turn and khy.dt: a snap is one big frame; the barrow turns at most B.cart.turn deg/s), the
--         body's and the barrow's headings after, the worst hand-to-grip gap.
--   jump: pushing on a straight for 1 s, then Jump (as the button: it lets go; the engine's jump on the same press does
--         nothing). TEST lines: let go or not, how high the feet went (no jump), then a jump a second later works again.
local f, phase, c = 0, "take", nil
local lastFacing, maxRate, worstHand, at, turnFrom, groundY, peak, backFrom, room = nil, 0, 0, 0, nil, 0, 0, nil, 0
local function log(fmt, ...) print("TEST " .. fmt:format(...)) end
local function flat(v) return Vec(v.x, 0, v.z):normalized() end
local function heading(st) return flat(st.pos - (st.grips.left + st.grips.right) * 0.5) end -- the grips to the tray: ahead
local function deg(a, b) return math.deg(math.acos(math.max(-1, math.min(1, a:dot(b))))) end

hook.Add("Think", "zz_barrow_moves", function()
  f = f + 1
  if f == 20 then
    c = shared.carts and shared.carts[1]
    if not c then log("no wheelbarrow") end
  end
  if not c then return end
  local st = cart.state(c.id)
  local me = player.position()
  if phase == "take" and f == 60 then
    local mid = shared.cartGripMid(c)
    local fwd = flat(st.pos - mid)
    player.teleport(mid - fwd * 0.5, fwd)
  elseif phase == "take" and f == 70 then
    log("Use took the handles: %s", tostring(shared.cartUse()))
    phase, at = "settle", f
  elseif phase == "settle" and f >= at + 60 then
    -- first 1.5 s ahead: the level's sign stands 0.6 m behind where he takes the handles
    phase, at = "ahead", f
    player.steer(heading(st))
  elseif phase == "ahead" and f >= at + 90 then
    -- K1 (Kees 2026-12-03, "you cannot walk backwards with it"): the stick straight back for 2 s pulls it back.
    phase, at = "back", f
    turnFrom, groundY, backFrom = heading(st), me.y, st.pos
    player.steer(nil)
    local hit = physics.raycast(me + Vec(0, 0.9, 0), turnFrom * -1, 6)
    room = hit and (hit.pos - (me + Vec(0, 0.9, 0))):length() or 6
    player.steer(turnFrom * -1)
  elseif phase == "back" then
    if f >= at + 120 then
      player.steer(nil)
      local moved = st.pos - backFrom
      log("pull back: barrow came %.2f m back (along it %.2f m; free room behind him was %.1f m), barrow turned %.0f deg, body %.0f deg; worst hand to grip %.2f m; still holding %s",
        Vec(moved.x, 0, moved.z):length(), -moved:dot(turnFrom), room, deg(heading(st), turnFrom), deg(flat(player.facing()), turnFrom),
        worstHand, tostring(shared.pushingCart()))
      phase, at, worstHand = "turn", f + 30, 0
    end
  elseif phase == "turn" and f == at then
    -- From standing still, the stick hard round (back and aside, 120 degrees: within 45 of straight back pulls it back now).
    turnFrom, groundY = heading(st), me.y
    local a = math.rad(120)
    player.steer(Vec(turnFrom.x * math.cos(a) - turnFrom.z * math.sin(a), 0, turnFrom.x * math.sin(a) + turnFrom.z * math.cos(a)))
  elseif phase == "turn" and f > at then
    if f >= at + 120 then
      player.steer(nil)
      log("turn from standstill: fastest %.0f deg/s (the barrow turns at most %d deg/s)", maxRate, shared.balance.cart.turn)
      log("turn: body %.0f deg from where it started, barrow %.0f deg; worst hand to grip %.2f m", deg(flat(player.facing()), turnFrom),
        deg(heading(st), turnFrom), worstHand)
      phase, at, worstHand = "push", f, 0
    end
  elseif phase == "push" then
    player.steer(heading(st))
    if f >= at + 60 then
      player.steer(nil)
      shared.cartLetGo() -- what the Jump button does while pushing (wheelbarrow.lua), and the engine's jump on the same press
      player.jump()
      phase, at, peak = "air", f, 0
      log("jump while pushing: let go %s; worst hand to grip on the straight %.2f m", tostring(not shared.pushingCart()), worstHand)
    end
  elseif phase == "air" then
    peak = math.max(peak, me.y - groundY)
    if f >= at + 60 then
      -- The feet against the yard (flat here: where they stood before the turn) and the surface under them (a ray down: the
      -- barrow if he ended up on it). Jump while pushing only lets go (Kees 2026-12-02, as the prompt says): no jump.
      local hit = physics.raycast(me + Vec(0, 1.0, 0), Vec(0, -1, 0), 3)
      local onIt = hit and hit.body == st.body
      log("Jump while pushing: highest the feet went %.2f m (a jump is about 0.5+), now on %s, %.2f m over the yard",
        peak, onIt and "the BARROW" or "the ground", me.y - groundY)
      player.jump() -- the button up again: the jump is back
      phase, at, peak = "again", f, 0
    end
  elseif phase == "again" then
    peak = math.max(peak, me.y - groundY)
    if f >= at + 60 then
      log("a jump after letting go: the feet went %.2f m up (%s)", peak, peak > 0.3 and "the jump is back" or "STILL NO JUMP")
      phase = "done"
    end
  end
  -- every frame: the body's turn this frame, the hands on the grips while pushing
  local fa = flat(player.facing())
  if lastFacing and phase == "turn" and khy.dt() > 0 then maxRate = math.max(maxRate, deg(fa, lastFacing) / khy.dt()) end
  lastFacing = fa
  if shared.pushingCart() and (phase == "back" or phase == "turn" or phase == "push") then
    local hl, hr = player.bone("hand_l"), player.bone("hand_r")
    if hl and hr then worstHand = math.max(worstHand, (hl - st.grips.left):length(), (hr - st.grips.right):length()) end
  end
end)
