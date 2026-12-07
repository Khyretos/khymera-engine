-- hammer_hold.lua (test): how the hammers sit in the hand (G333, Kees n89 2026-12-06 23:47: "the hammer is held the
-- wrong way, the wrist looks odd"). The player stands still on the pavement; the basic hammer, then the claw hammer, in
-- the right hand at rest, seen from his right side and from the front. KHY_OPTION_METEOR=off, --frames 260.
-- Shots: f80 hammer side, f100 hammer front, f180 claw side, f200 claw front. What you can edit: Animation Studio >
-- Holding (interactions.json "carry" and the handle's grab point) in the editor.
local f = 0
hook.Add("Think", "zz_hammer_hold", function()
  f = f + 1
  if f == 10 then
    player.teleport(Vec(0, 0, 10), Vec(0, 0, -1))
    shared.state.tools.hammer = true; shared.state.tools.claw = true
    shared.tools.equip("hammer")
    print("TEST holding " .. tostring(shared.state.tool))
  end
  if f == 120 then shared.tools.equip("claw"); print("TEST holding " .. tostring(shared.state.tool)) end
  local p = player.position()
  if f >= 20 then
    local front = (f % 100) >= 90 or ((f >= 90 and f < 110) or (f >= 190 and f < 210))
    if front then camera.hold(p + Vec(0.3, 1.2, -1.6), p + Vec(0.2, 0.9, 0), { blend = 0 })
    else camera.hold(p + Vec(1.6, 1.1, 0.0), p + Vec(0.2, 0.9, 0), { blend = 0 }) end
  end
end)
