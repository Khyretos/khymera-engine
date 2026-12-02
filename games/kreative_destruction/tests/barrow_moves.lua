-- barrow_moves.lua (test): the wheelbarrow's hard turn from standstill and a jump while pushing (Round 7b, BUILD
-- 2026-12-02 asked for both). Takes the barrow where the level stands it (scripts/wheelbarrow.lua), then:
--   turn: from standing still, the stick hard back (180 degrees) for 2 s. TEST lines: the body's fastest turn (deg/s, from
--         one frame's turn and khy.dt: a snap is one big frame; the barrow turns at most B.cart.turn deg/s), the
--         body's and the barrow's headings after, the worst hand-to-grip gap.
--   jump: pushing on a straight for 1 s, then Jump (as the button: it lets go, then jumps). TEST lines: let go or not,
--         where the feet land (the ground or the barrow) and how deep in what is under them (never sunk in).
local f, phase, c = 0, "take", nil
local lastFacing, maxRate, worstHand, at, turnFrom, groundY = nil, 0, 0, 0, nil, 0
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
    phase, at = "turn", f
    turnFrom, groundY = heading(st), me.y
    player.steer(turnFrom * -1)
  elseif phase == "turn" then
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
      shared.cartLetGo() -- what the Jump button does while pushing (wheelbarrow.lua), then the jump (the engine's, same press)
      player.jump()
      phase, at = "air", f
      log("jump while pushing: let go %s; worst hand to grip on the straight %.2f m", tostring(not shared.pushingCart()), worstHand)
    end
  elseif phase == "air" and f >= at + 90 then
    -- landed: the feet against the yard (flat here: where they stood before the turn) and against the surface under them (a
    -- ray down: the barrow's floor or back if it stopped on it). The test sheet: "land: no sinking into the barrow".
    local over = me.y - groundY
    local hit = physics.raycast(me + Vec(0, 1.0, 0), Vec(0, -1, 0), 3)
    local onIt = hit and hit.body == st.body
    local d = me - st.pos
    log("after the jump: on %s, feet %.2f m over the yard, %.2f m ahead of the tray's middle; feet to the surface under them %.2f m (below 0: sunk in)",
      onIt and "the BARROW" or "the ground", over, d:dot(st.forward), hit and me.y - hit.pos.y or 0)
    phase = "done"
  end
  -- every frame: the body's turn this frame, the hands on the grips while pushing
  local fa = flat(player.facing())
  if lastFacing and phase == "turn" and khy.dt() > 0 then maxRate = math.max(maxRate, deg(fa, lastFacing) / khy.dt()) end
  lastFacing = fa
  if shared.pushingCart() and (phase == "turn" or phase == "push") then
    local hl, hr = player.bone("hand_l"), player.bone("hand_r")
    if hl and hr then worstHand = math.max(worstHand, (hl - st.grips.left):length(), (hr - st.grips.right):length()) end
  end
end)
