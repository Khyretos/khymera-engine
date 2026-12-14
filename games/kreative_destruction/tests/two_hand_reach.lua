-- two_hand_reach.lua (test, G516, QW 13 Dec): both hands on one bar, the way KD's drawbar holds them (trailer.lua: a
-- player.reach a hand, every frame). A bar (a thin static box) 0.45 m in front of the player at hip height; from f420
-- each frame player.reach puts the left hand 0.12 m left of its middle and the right hand 0.12 m right; the camera
-- looks from the player's side. With one reach slot (before G516) the right hand's call took the left's place and only
-- the right hand held. TEST lines: each hand's distance to its point. --frames 560; shots f520 side, f540 front.
local f = 0
local L, R, me, fw, bar
hook.Add("Think", "zz_two_hand_reach", function()
  f = f + 1
  if f == 400 then
    me, fw = player.position(), player.facing()
    local side = Vec(-fw.z, 0, fw.x)
    -- (G516, BUILD 1bad4bd02: the hands 0.15-0.26 m short of a bar 0.45 m ahead at 0.85 m: that is about an arm's full
    -- length from the shoulder, and the hammer in the right hand. The tool is put away (both hands on the bar), and the
    -- bar comes where hands hang holding one: 0.35 m ahead, 0.9 m up. Over 0.05 m off here is
    -- the arm IK's (HARD).)
    if player.stow then player.stow(true) end
    -- (QW G516 r2: the bar where trailer.lua's drawbar really is while dragged, 0.55 m ahead at 0.75 m: the back bends
    -- to it, player.gestures reachBend, instead of the bar coming up to where hands hang.)
    local mid = me + fw * 0.55 + Vec(0, 0.75, 0)
    L, R = mid - side * 0.12, mid + side * 0.12
    bar = physics.box { pos = mid, size = Vec(math.abs(side.x) * 0.6 + 0.04, 0.04, math.abs(side.z) * 0.6 + 0.04), static = true,
                        color = Vec(0.8, 0.2, 0.1) }
    print(("TEST two_hand_reach bar at %s"):format(tostring(mid)))
  end
  if f >= 420 and L then
    player.reach(L, { hand = "left", hold = 0.15, weight = 1 })
    player.reach(R, { hand = "right", hold = 0.15, weight = 1 })
  end
  if f == 500 or f == 540 then
    local l, r = player.hand("left"), player.hand("right")
    print(("TEST two_hand_reach f%d: left hand %.3f m from its point, right %.3f m"):format(f, (l - L):length(), (r - R):length()))
  end
  if f == 510 then
    local side = Vec(-fw.z, 0, fw.x)
    camera.hold(me + side * 2.2 + fw * 0.4 + Vec(0, 1.1, 0), me + fw * 0.35 + Vec(0, 0.9, 0))
  elseif f == 530 then
    camera.hold(me + fw * 2.4 + Vec(0, 1.2, 0), me + Vec(0, 0.95, 0))
  elseif f == 550 then
    camera.release()
    print("TEST two_hand_reach done")
  end
end)
