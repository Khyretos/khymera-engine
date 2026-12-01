-- carry_poses.lua (from ENGINE's local test, 2026-12-01): the carry grips on a wall plank (Kees 2026-12-01: "you try the three main poses and compare which sits
-- better for each thing you pick up"). A wall plank is freed and picked up: the body chooses a grip (the log's "carry
-- grip:" line has each grip's score), then it is held in front, under the arm, over the head and on the back, 2.7 s each, standing then
-- walking. TEST lines per grip: how deep the arms and hands went into the plank as drawn (player.handsInPiece) and
-- whether it is still held. KHY_OPTION_SIDECAM=1: a camera beside him. Runs on the plank hut (KHY_OPTION_HUT_MODEL=none).
local f, body = 0, nil
local hut = shared.hut
local GRIPS = { "front", "top", "under", "back" }
local function plank()
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.9 and n.pos.y < 1.4 and not n.gone then return n end
  end
end
hook.Add("Think", "zz_carry_poses", function()
  f = f + 1
  if f == 20 and shared.look then shared.look.setHour(13) end
  if f == 30 then
    local n = plank()
    local bodies = breakable.release(hut.id, n.plank, Vec(0, 0, 0.6))
    body = bodies and bodies[1]
    player.teleport(Vec(n.pos.x + 0.2, 0, n.pos.z + 1.6), Vec(0, 0, -1))
  end
  if f == 70 and body then player.stow(true); print("TEST pick up: " .. tostring(carry.pickUp(body))) end
  if f == 150 then print("TEST chosen: " .. carry.grip()) end
  -- Each grip: set at 150 + 160 k, measured from 40 frames on (the hands settled) for 120 frames: 60 standing, 60 walking.
  for k, g in ipairs(GRIPS) do
    local at = 150 + 160 * (k - 1)
    if f == at then carry.grip(g); player.steer(nil) end
    if f == at + 40 then player.handsInPiece(true) end
    if f == at + 100 then player.steer(Vec(0, 0, (k % 2 == 1) and 1 or -1), { slow = true }) end
    if f == at + 159 then
      local c = player.handsInPiece()
      print(("TEST grip %s: arms %.1f mm, hands and arms %.1f mm at worst (%s), %d of %d frames over 0.5 mm, held %s"):format(
        g, c.arm or 0, c.worst, c.part ~= "" and c.part or "-", c.inFrames, c.frames, tostring(carry.held() ~= nil)))
    end
    if khy.option("sidecam") and f == at + 1 then
      local me, fw = player.position(), player.facing()
      local right = Vec(-fw.z, 0, fw.x)
      camera.hold(me + right * 1.6 + fw * 0.5 + Vec(0, 1.4, 0), me + fw * 0.25 + Vec(0, 1.2, 0), { blend = 0 })
    end
  end
  if f == 800 then player.steer(nil) end
end)
