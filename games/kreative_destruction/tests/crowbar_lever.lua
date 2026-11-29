-- crowbar_lever.lua: the crowbar lever test (Kees 2026-11-29). Copy the game's scripts/ with this file into a scratch folder
-- (with levels/, models/, interactions.json, assets/) and run tools/check_game kreative_destruction --headless --frames 440
-- --scripts <folder>/scripts. It prints TEST lines: a sweet-spot lever (every nail near the tip out), a full-force
-- lever off it (part of them). Run with KKE_OPTION_GIVE=crowbar.
local f, holding = 0, false
shared.tools.fakeInput = { held = function(a) return a == "aim" and holding end, pressed = function() return false end }
local N = shared.nails
local bar
for _, t in ipairs(shared.balance.tools) do if t.id == "crowbar" then bar = t end end
local function pick(y0, y1, x)
  local best
  for _, n in ipairs(N.list) do
    if n.out.z > 0.5 and n.pos.y > y0 and n.pos.y < y1 and not n.gone and n.pulled == 0 then
      if not best or math.abs(n.pos.x - x) < math.abs(best.pos.x - x) then best = n end
    end
  end
  return best
end
local a, b
local function report(tag, n)
  local out, part, all = 0, 0, 0
  for _, o in ipairs(N.list) do if o.plank == n.plank then all = all + 1; if o.gone then out = out + 1 elseif o.pulled > 0 then part = part + 1 end end end
  print(("TEST %s: plank %d: %d of %d nails out, %d part way"):format(tag, n.plank, out, all, part))
end
hook.Add("Think", "zz_lever", function()
  f = f + 1
  if f == 30 then a = pick(1.0, 1.5, -1.0); player.teleport(Vec(a.pos.x + 0.3, 0, a.pos.z + 0.75), Vec(-0.3, 0, -1)) end
  if f == 60 then print("TEST lever sweet start: " .. tostring(N.start(bar, { pos = a.pos }))); holding = true end
  if holding and f > 60 and f < 140 and N.pulling() and N.pulling().t >= 0.78 then holding = false end
  if f == 140 then report("after a sweet lever", a); b = pick(0.4, 0.9, -1.0)
    print("TEST lever full start: " .. tostring(N.start(bar, { pos = b.pos }))); holding = true end
  if f == 140 + 90 then holding = false end
  if f == 250 then report("after a full-force lever off the sweet spot", b) end
end)
