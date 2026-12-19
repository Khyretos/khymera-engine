-- board_sign.lua: the tool board's sign in the base ("On you: belt 0/4 ..."; BUILD r2 16 Dec: it lay under the mission
-- card; chunk E moved it to the board's lower third, faint over your body; now overBody, read from 5 m. KHY_OPTION_BOARD_SIGN=old/third).
-- --frames 200. You are put 2 m in front of the board, facing it; a shot at f150 (KHY_SHOTS=@150).
-- TEST line: where the board is, where you stand, how far.
local f = 0
hook.Add("Think", "zz_boardsign", function()
  f = f + 1
  local base = shared.base
  if not (base and base.board) then
    if f == 60 then print("TEST FAIL: no base board (shared.base.board)") end
    return
  end
  local b = base.board
  local r = math.rad(base.yaw or 0)
  -- the board's face: toward the base's middle from the board (it hangs on a wall inside)
  local mid = base.inside and (base.inside.min + base.inside.max) * 0.5 or base.pos
  local out = Vec(mid.x - b.x, 0, mid.z - b.z)
  if out:length() < 0.1 then out = Vec(math.sin(r), 0, math.cos(r)) end
  out = out * (1 / out:length())
  if f == 40 then
    -- on the floor 2 m in front of it: a ray down from the board's own height (under the roof; BUILD r5 stood you on the
    -- roof at y 3.6 against a board at 1.7), else the terrain
    local at = Vec(b.x, 0, b.z) + out * 2
    local hit = physics.raycast(Vec(at.x, b.y, at.z), Vec(0, -1, 0), 6)
    local y = hit and hit.pos.y
    if not y then
      local ok, h = pcall(function() return terrain and terrain.height and terrain.height(at.x, at.z) end)
      y = ok and h or 0
    end
    player.teleport(Vec(at.x, y, at.z), out * -1)
    print(("TEST you on the %s at y %.2f"):format(hit and "floor under the board" or "terrain", y))
  end
  if f >= 40 and khy.option("signcam") ~= "game" then
    -- the camera on the board from beside you (BUILD r6: the game camera sat fogged in the office with the foreman)
    local me = player.position()
    local side = Vec(out.z, 0, -out.x)
    camera.hold(Vec(me.x, b.y + 0.4, me.z) + out * 0.6 + side * 0.4, b, { blend = 0 })
  end
  if f == 140 then
    local me = player.position()
    print(("TEST board at %.1f %.1f %.1f, you at %.1f %.1f %.1f, %.1f m (board sign %s)"):format(b.x, b.y, b.z, me.x, me.y, me.z,
      (Vec(b.x - me.x, 0, b.z - me.z)):length(), khy.option("board_sign") or "overBody"))
  end
end)
