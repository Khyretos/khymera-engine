-- carry_hands.lua: the hands on a carried plank, close up (Kees 2026-11-29: "the hands are floating ... the fingers
-- don't wrap ... the thumb goes straight through the plank"). Run as nail_pull.lua with KHY_CARRY_LOG=1 and
-- --frames 300: a wall plank is freed whole and picked up; the camera holds close on the hands from the side and from
-- the front (KHY_OPTION_SIDECAM=1). TEST lines: what was picked up and how deep the hands' skin went into it.
-- Runs on the plank hut: run with KHY_OPTION_HUT_MODEL=none (the level's Synty shed has other nails).
local f, body = 0, nil
local hut = shared.hut
local function plank()
  for _, n in ipairs(shared.nails.list) do
    if n.out.z > 0.5 and n.pos.y > 0.9 and n.pos.y < 1.4 and not n.gone then return n end
  end
end
hook.Add("Think", "zz_carry", function()
  f = f + 1
  if f == 20 then shared.look.setHour(13) end
  if f == 30 then
    local n = plank()
    local bodies = breakable.release(hut.id, n.plank, Vec(0, 0, 0.6))
    body = bodies and bodies[1]
    player.teleport(Vec(n.pos.x + 0.2, 0, n.pos.z + 1.6), Vec(0, 0, -1))
    print(("TEST freed plank %d: %d bodies"):format(n.plank, bodies and #bodies or 0))
  end
  if f == 70 and body then player.stow(true); print("TEST pick up: " .. tostring(carry.pickUp(body))) end -- the hands free first, as carry.lua does
  local me = player.position()
  local fwd = player.facing and player.facing() or Vec(0, 0, -1)
  local right = Vec(-fwd.z, 0, fwd.x)
  if f == 140 and khy.option("sidecam") then camera.hold(me + right * 1.3 + fwd * 0.6 + Vec(0, 1.2, 0), me + fwd * 0.45 + Vec(0, 1.0, 0), { blend = 0 }) end
  if f == 200 and khy.option("sidecam") then camera.hold(me + fwd * 1.5 + Vec(0, 1.3, 0), me + fwd * 0.3 + Vec(0, 1.0, 0), { blend = 0 }) end
  if f == 260 and khy.option("sidecam") then camera.hold(me + right * -1.3 + fwd * 0.6 + Vec(0, 1.2, 0), me + fwd * 0.45 + Vec(0, 1.0, 0), { blend = 0 }) end
  if f == 290 then print("TEST carrying: " .. tostring(carry.held and carry.held())) end
end)
