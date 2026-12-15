-- debris_e.lua (test, personal-1215): a loose plank lies 2.6 m ahead; for 180 frames count how often E's winner is the
-- carry script ("Pick up" shown, E would take the piece). Run as nail_pull.lua (--frames 330), KHY_OPTION_HUT_MODEL=none.
-- Before: KHY_OPTION_CARRY_OFFER=slow. TEST line: frames carry won / frames looked at.
local f, body, won, total = 0, nil, 0, 0
local function plank()
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.9 and n.pos.y < 1.4 and not n.gone then return n end
  end
end
hook.Add("Think", "zz_debris_e", function()
  f = f + 1
  if f == 30 then
    local n = plank()
    local bodies = breakable.release(shared.hut.id, n.plank, Vec(0, 0, 1.5))
    body = bodies and bodies[1]
    player.teleport(Vec(n.pos.x + 0.2, 0, n.pos.z + 2.6), Vec(0, 0, -1))
  end
  if f == 100 and body then
    local p = carry.piece(body)
    player.teleport(Vec(p.pos.x, 0, p.pos.z + 1.4), Vec(0, 0, -1))
    print(("TEST piece at %.2f %.2f %.2f"):format(p.pos.x, p.pos.y, p.pos.z))
  end
  if f > 105 and f <= 300 and body then
    local p = carry.piece(body)
    camera.hold(player.position() + Vec(0, 1.6, 0.3), p.pos, { blend = 0 })
  end
  if f > 120 and f <= 300 then
    total = total + 1
    if f % 40 == 0 then
      local w, l = shared.interact.winner()
      local a = carry.aim(camera.position(), camera.forward(), 6)
      print(("TEST f%d winner %s (%s); aim %s; worth %s; piece %.2f m from player"):format(f, tostring(w), tostring(l), tostring(a ~= nil),
        tostring(a and shared.carryWorth and shared.carryWorth(a)), (carry.piece(body).pos - player.position()):length()))
    end
    if shared.interact and shared.interact.mine and shared.interact.mine("carry") then won = won + 1 end
  end
  if f == 310 then print(("TEST debris E: carry won E on %d of %d frames (a piece lying 2.6 m ahead)"):format(won, total)) end
end)
