-- loadout.lua (test): tools are physical (Kees 2026-12-06 15:43, agreed 16:08; G313/G314). He owns every tool and
-- carries only the hammer; in the base he takes the tools off the wall in the shop's order. The belt takes 4 small
-- tools, the back 2 big ones (B.loadout); the rest are refused with a reason. Then he hangs the one in his hands back.
-- TEST lines: each take (ok or why), what he carries, what hangs on the wall, after the hang-back. --frames 520.
-- KHY_OPTION_SIDECAM=1 holds a camera behind and beside him, 80 frames a view from f240: his right (f240-319), his left
-- (f320-399, the belt magnet's side), behind (f400-479). Shots 300, 360, 440 show all three.
local f = 0
local startAt, startFacing
local B, S = shared.balance, shared.state
local function carried()
  local out = {}
  for _, t in ipairs(B.tools) do if S.tools[t.id] then out[#out + 1] = t.id .. "(" .. shared.loadout.where(t.id) .. ")" end end
  return table.concat(out, " ")
end
local function onWall()
  local out = {}
  for _, pg in ipairs(shared.base.pegs) do if pg.tool then out[#out + 1] = pg.tool end end
  return table.concat(out, " ")
end
hook.Add("Think", "zz_loadout", function()
  f = f + 1
  if f == 2 then startAt, startFacing = player.position(), player.facing() end
  if f == 30 then
    for _, t in ipairs(B.tools) do S.owned[t.id] = true end
    hook.Run("ToolBought", "all")
    local base = shared.base
    -- the room's middle, clear of the desk and the tool wall (BUILD e9955afe5: at (0, 0.8, -0.6) the spawn guard found
    -- him inside body 8389515 at waist height, 0.25 m toward the board, and failed the run)
    player.teleport(base.toWorld(Vec(0.4, 0.8, 0.2)), Vec(0, 0, -1))
    print(("TEST start: carries %s; on the wall: %s"):format(carried(), onWall()))
  end
  if f == 60 then
    for _, t in ipairs(B.tools) do
      if not S.tools[t.id] then
        local ok, why = shared.base.take(t.id)
        print(("TEST take %s (%s): %s"):format(t.id, shared.loadout.where(t.id), ok and "taken" or ("refused, " .. tostring(why))))
      end
    end
    local belt, back = shared.loadout.counts()
    print(("TEST carries %s (belt %d/%d, back %d/%d), in his hands %s"):format(carried(), belt, B.loadout.belt, back, B.loadout.back, tostring(S.tool)))
    print("TEST on the wall: " .. onWall())
  end
  if f == 200 then
    local was = S.tool
    local ok = shared.base.putBack(was)
    print(("TEST hang back %s: %s; in his hands now %s; carries %s"):format(tostring(was), tostring(ok), tostring(S.tool), carried()))
    print("TEST on the wall: " .. onWall())
  end
  if f == 230 then shared.base.take("breaker") end -- a big one into the free back slot: it goes in his hands, the others are drawn on him
  if f == 236 then player.teleport(startAt, startFacing) end -- back where he started (open ground), for the camera
  if khy.option("sidecam") and f > 240 then
    local me = player.position()
    local fw = player.facing()
    local right = Vec(-fw.z, 0, fw.x)
    local views = { right * 2.0 - fw * 1.2, right * -2.0 - fw * 1.2, fw * -2.4 }
    local v = views[math.floor((f - 240) / 80) % 3 + 1]
    camera.hold(me + v + Vec(0, 1.3, 0), me + Vec(0, 1.05, 0), { blend = 0 })
  end
end)
