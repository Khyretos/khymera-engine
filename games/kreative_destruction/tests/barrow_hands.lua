-- barrow_hands.lua (test, G335 Kees n89 2026-12-06 23:47: "the hands are not on the handles"): takes the barrow's
-- handles, stands, then pushes ahead 1 s. TEST lines: each hand's gap to its grip (player.hand to cart.state grips),
-- standing, pushing and backing up 1 s. Shots: f150 from the right side, f160 from above. What you can edit: B.cart (handleUp, handleAhead;
-- the grips gripX/gripY/gripAt in shape) in the editor's Game settings.
local f, c, worst = 0, nil, 0
local function flat(v) return Vec(v.x, 0, v.z):normalized() end
local function gaps(st)
  local l, r = player.hand("left"), player.hand("right")
  return l and (l - st.grips.left):length() or -1, r and (r - st.grips.right):length() or -1
end
hook.Add("Think", "zz_barrow_hands", function()
  f = f + 1
  if f == 20 then c = shared.carts and shared.carts[1] end
  if not c then return end
  local st = cart.state(c.id)
  local mid = shared.cartGripMid(c)
  local fwd = flat(st.pos - mid)
  if f == 40 then
    player.teleport(mid - fwd * 0.5, fwd)
    if player.cameraFade then player.cameraFade(false) end -- the shots see the barrow, not faded
  elseif f == 50 then print("TEST took the handles: " .. tostring(shared.cartUse()))
  elseif f == 140 then
    local l, r = gaps(st)
    print(("TEST standing: left hand %.3f m from its grip, right %.3f m; grips %.2f m up"):format(l, r, mid.y - player.position().y))
    print(("TEST hands %s %s, grips %s %s, held %s, stowed %s"):format(tostring(player.hand("left")), tostring(player.hand("right")),
      tostring(st.grips.left), tostring(st.grips.right), tostring(shared.state.tool), tostring(player.stowed and player.stowed())))
  elseif f >= 145 and f <= 150 then
    local right = Vec(-fwd.z, 0, fwd.x)
    camera.hold(mid + right * 2.0 + Vec(0, 0.3, 0), mid, { blend = 0 })
  elseif f >= 155 and f <= 160 then
    camera.hold(mid + Vec(0, 2.6, 0) - fwd * 0.3, mid + fwd * 0.2, { blend = 0 })
  elseif f == 162 then
    camera.release(0)
    player.steer(fwd)
  elseif f > 165 and f < 225 then
    local l, r = gaps(st)
    worst = math.max(worst, l, r)
  elseif f == 225 then
    player.steer(nil)
    print(("TEST pushing 1 s: worst hand to grip %.3f m"):format(worst))
    worst = 0
    player.steer(fwd * -1) -- the stick straight back: back up holding the handles (G334)
  elseif f > 230 and f < 290 then
    local l, r = gaps(st)
    worst = math.max(worst, l, r)
    if f == 270 then print(("TEST backing: left %.3f m, right %.3f m"):format(l, r)) end
  elseif f == 290 then
    player.steer(nil)
    print(("TEST backing up 1 s: worst hand to grip %.3f m"):format(worst))
  end
end)
