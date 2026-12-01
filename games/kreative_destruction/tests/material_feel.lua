-- material_feel.lua (test): what a hit feels like by what it lands on (B.impact.materials; Kees 2026-12-01: "hitting a
-- cement wall giving out a little dust, it actually making contact and a mini bounce"). Two walls stand outside the
-- gate, concrete then wood; he hits each three times with the crowbar (KHY_OPTION_GIVE=crowbar: a two-handed swing that lands without a charge) from a step away. TEST lines per
-- hit: what it was, the hardness used (x force), how much of it held, the shake and hit-stop the engine gave.
-- The camera is beside him looking at the wall's face (the aim goes where it looks), close enough to see the dust.
local f, at = 0, nil
local walls = {
  { name = "concrete", x = -2.5 },
  { name = "wood", x = 2.5 },
}
local cur = 0
local function station(k)
  local w = walls[k]
  at = Vec(w.x, 1.2, 8.6)
  player.teleport(Vec(w.x + 0.15, 0, 9.75), Vec(0, 0, -1))
  print(("TEST station %s"):format(w.name))
end
hook.Add("Think", "zz_material_feel", function()
  f = f + 1
  if f == 10 then
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
    for _, w in ipairs(walls) do
      breakable.structure { pos = Vec(w.x, 0, 8.6), parts = {
        { pos = Vec(0, 1.0, 0), size = Vec(1.6, 2.0, 0.2), material = w.name, chunk = 0.25 } } }
    end
  end
  if f == 20 then cur = 1; station(1) end
  if f == 200 then cur = 2; station(2) end
  if at and f > 20 then
    camera.hold(at + Vec(2.3, 0.35, 1.0), at + Vec(0, -0.1, 0.1), { blend = 0 })
  end
  local base = cur == 1 and 20 or 200
  if cur > 0 and f > base and (f - base) % 50 == 0 and f - base <= 150 then
    shared.tools.lastFeel = nil
    local ok = shared.tools.swing()
    print(("TEST swing %s: %s"):format(walls[cur].name, tostring(ok)))
  end
  local lf = shared.tools.lastFeel
  if lf and not lf.told then
    lf.told = true
    print(("TEST hit %s at frame %d: hard x%.2f, held %.2f, force %.2f, rebound %.2f"):format(lf.material, f, lf.hard, lf.holds, lf.force, lf.rebound or 0))
  end
end)
