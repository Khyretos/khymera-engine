-- impact_feel.lua: the engine's impact feedback as KD uses it (docs/IMPACT.md, B.impact). TEST lines: the kinds are
-- defined, a hard sledge hit shakes more than a light claw tap and stops the game a moment (khy.timeScale drops, then
-- comes back by itself), a tap gets no hit-stop.
local f, did = 0, {}
hook.Add("Think", "zz_impact", function()
  f = f + 1
  if not impact then if f == 10 then print("TEST no impact table in this build") end return end
  if f == 10 then
    local k = impact.get("sledge")
    print(("TEST kinds: sledge %s, hammer %s"):format(tostring(k ~= nil), tostring(impact.get("hammer") ~= nil)))
    did.tap = impact.hit { at = Vec(0, 1, -3), force = 0.2, kind = "hammer" }
    print(("TEST tap: shake %.2f, hit_stop %.3f"):format(did.tap.shake, did.tap.hit_stop))
  end
  if f == 40 then
    did.hard = impact.hit { at = Vec(0, 1, -3), force = 1, kind = "sledge" }
    print(("TEST hard: shake %.2f, hit_stop %.3f, lines %.2f, game speed now %.2f"):format(did.hard.shake, did.hard.hit_stop, did.hard.lines, khy.timeScale()))
  end
  if f == 41 then print(("TEST during the stop: game speed %.2f"):format(khy.timeScale())) end
  if f == 90 then print(("TEST after: game speed %.2f"):format(khy.timeScale())) end
end)
