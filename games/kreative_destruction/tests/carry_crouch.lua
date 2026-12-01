-- carry_crouch.lua (test): a board held overhead comes down with the body when it crouches (BUILD 2026-12-01: crouched,
-- the board floated at standing height above the hands). Board picked up, both arms, top grip; standing 60 frames,
-- crouched 90, standing again; then in one hand, standing and crouched. TEST lines: the board's middle height and how
-- far the hands are in or off it.
local f, body = 0, nil
local down = false -- what the test last asked for (player.crouch() alone is not in the Lua API: the checker flags it)
local function report(what)
  local p = carry.held()
  local c = player.handsInPiece()
  print(("TEST %s: board middle %.2f m up, hands in it %.1f mm (%s), asked to crouch %s"):format(what, p and p.pos.y or -1,
    c and c.worst or -1, c and c.part or "-", tostring(down)))
end
hook.Add("Think", "zz_carry_crouch", function()
  f = f + 1
  if f == 10 and shared.look then shared.look.setHour(13) end
  if f == 20 then
    player.teleport(Vec(0, 0, 10), Vec(0, 0, -1))
    local s = breakable.structure { pos = Vec(0, 0, 9.4), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.0, 0.04, 0.3), material = "wood", chunk = 1.0, grain = "x" } } }
    body = (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
  end
  if f == 40 and body then player.stow(true); carry.pickUp(body) end
  if f == 100 then carry.hands(2); carry.grip("top", 0) end
  if f == 160 then player.handsInPiece(true) end
  if f == 199 then report("standing") end
  if f == 200 then down = true; player.crouch(down) end
  if f == 250 then player.handsInPiece(true) end
  if f == 289 then report("crouched") end
  if f == 290 then down = false; player.crouch(down) end
  if f == 340 then player.handsInPiece(true) end
  if f == 379 then report("standing again") end
  -- In one hand at the side (Round 6c, BUILD 2026-12-01: crouched, it hung down to the ground): its middle stays at
  -- least half its width (0.06 m) and 20 cm over the ground (a small board, 0.5 x 0.12 m).
  if f == 380 then
    carry.drop()
    local s = breakable.structure { pos = Vec(0.5, 0, 9.4), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(0.5, 0.04, 0.12), material = "wood", chunk = 1.0, grain = "x" } } }
    body = (breakable.release(s, 1, Vec(0, 0, 0)) or {})[1]
  end
  if f == 400 and body then carry.pickUp(body) end
  if f == 410 then carry.hands(1) end
  if f == 479 then report("one hand standing") end
  if f == 480 then down = true; player.crouch(down) end
  if f == 569 then report("one hand crouched (middle at least 0.24 m: 20 cm clear, less the hold's sag)") end
  if f == 570 then down = false; player.crouch(down) end
  if khy.option("sidecam") and f > 20 then
    local me, fw = player.position(), player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    camera.hold(me + right * 2.4 + fw * 0.6 + Vec(0, 1.4, 0), me + Vec(0, 1.3, 0), { blend = 0 })
  end
end)
