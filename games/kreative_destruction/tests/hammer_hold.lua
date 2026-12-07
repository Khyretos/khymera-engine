-- hammer_hold.lua (test): how the hammers sit in the hand (G333, Kees n89 2026-12-06 23:47: "the hammer is held the
-- wrong way (it points left), the wrist looks odd"). The player stands still on the pavement with the claw hammer:
-- at rest from the right side, from the front, from behind as the game's camera sees it, then mid-swing from behind and
-- from the right. TEST lines: the head's way from the hand (right / forward / up shares) at rest and mid-swing.
-- KHY_OPTION_METEOR=off, --frames 260. Shots: f80 right side, f100 front, f120 behind, f175 swing behind, f185 swing right.
-- What you can edit: Animation Studio > Holding (interactions.json "carry" rest_tilt and the handle's grab turn).
local f = 0
local function headWay(what)
  local hand = player.hand("right")
  local _, face = player.held()
  if not (hand and face) then print("TEST " .. what .. ": no head point") return end
  local d = (face - hand):normalized()
  print(("TEST %s: head from the hand: right %.2f, forward %.2f, up %.2f"):format(what, d.x, -d.z, d.y))
end
hook.Add("Think", "zz_hammer_hold", function()
  f = f + 1
  if f == 10 then
    player.teleport(Vec(0, 0, 10), Vec(0, 0, -1))
    if player.cameraFade then player.cameraFade(false) end
    shared.state.tools.claw = true
    shared.tools.equip("claw")
    print("TEST holding " .. tostring(shared.state.tool))
  end
  local p = player.position()
  if f == 125 then headWay("at rest") end
  if f == 160 then shared.tools.swing() end
  if f == 172 then headWay("mid-swing") end
  if f >= 20 then
    local side, front, behind = p + Vec(1.6, 1.1, 0.0), p + Vec(0.3, 1.2, -1.6), p + Vec(0.4, 1.7, 2.6)
    local at = (f < 90 and side) or (f < 110 and front) or (f < 180 and behind) or side
    camera.hold(at, p + Vec(0.2, 0.9, 0), { blend = 0 })
  end
end)
