-- any_tool.lua (test): G319 (Kees 2026-12-06 16:08): any tool breaks any material, the wrong one just slower. In front of
-- the meteor house's brick front wall (KHY_OPTION_METEOR=off), --frames 520: the grinder (only cuts steel before) and
-- then the basic hammer hit one spot every 20 frames, 10 blows each. TEST lines: each blow's bonds broken and the
-- spot's wear (blows on it that broke nothing); the grinder should break through after B.anyTool.hits blows.
local f = 0
local B = shared.balance
local spotA, spotB
hook.Add("Think", "zz_anytool", function()
  f = f + 1
  local h = shared.meteorHouse
  if not h then return end
  if f == 20 then
    local o = h.pos
    local d = (B.meteorHouse.rows * B.meteorHouse.grid) / 2
    spotA = o + Vec(-1.25, 0.45, d)
    spotB = o + Vec(-1.25, 1.0, d)
    player.teleport(o + Vec(0, 0, d + 1.0), Vec(0, 0, -1))
    shared.state.owned.grinder = true; shared.state.tools.grinder = true
  end
  if f >= 40 and f < 240 and (f - 40) % 20 == 0 then
    local t = shared.tools.byId.grinder
    shared.tools.land(t, spotA, nil)
    local w = shared.tools.lastWear
    print(("TEST grinder on brick blow %d: broken %d, wear %d%s%s"):format((f - 40) / 20 + 1, w and w.broken or -1, w and w.n or -1,
      w and w.wrong and " (wrong tool)" or "", w and w.worn and " WORN THROUGH" or ""))
  end
  if f >= 260 and f < 460 and (f - 260) % 20 == 0 then
    local t = shared.tools.byId.hammer
    shared.tools.land(t, spotB, nil)
    local w = shared.tools.lastWear
    print(("TEST hammer on brick blow %d: broken %d, wear %d%s"):format((f - 260) / 20 + 1, w and w.broken or -1, w and w.n or -1,
      w and w.worn and " WORN THROUGH" or ""))
  end
end)
