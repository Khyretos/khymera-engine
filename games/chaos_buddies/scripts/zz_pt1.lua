-- KHY_OPTION_PROOF=pt1 (personal-1215, Kees 15 Dec play-test 1): how far a throw lands (flat ground, from the hand's height).
--   Crate at charge 0 / 0.5 / 1, aim level and looking up 40 deg; a grenade (fixed throw) level and aimed up 40 deg.
-- "zzpt1:" lines. Run with KHY_OPTION_PROOF=pt1 KHY_OPTION_RIVAL=0 KHY_OPTION_LEVEL=ring, 12 s.
if khy.option("proof") ~= "pt1" then return end
local done, t0 = false, nil
local function land(v, h) -- m ahead where a body leaving the hand at height h with velocity v comes down on flat ground
  local g = 9.81
  local tt = (v.y + math.sqrt(v.y * v.y + 2 * g * h)) / g
  return math.sqrt(v.x * v.x + v.z * v.z) * tt
end
hook.Add("Think", "zz.pt1", function()
  local s = shared.cb
  local me = s and s.people and s.people.p1
  if done or not (me and me.playing() and s.throwVel) or s.inSetup then return end
  t0 = t0 or khy.time()
  if khy.time() - t0 < 2 then return end
  done = true
  local base = me.pos()
  local f = me.facing()
  local ahead = Vec(f.x, 0, f.z):normalized()
  local function look(deg, aim)
    local r = math.rad(deg)
    local eye = base + Vec(0, 1.6, 0)
    s.testAim = function() return eye, (ahead * math.cos(r) + Vec(0, math.sin(r), 0)):normalized() end
    s.proofAim = s.proofAim or {}
    s.proofAim.p1 = aim or nil
  end
  local function say(name, v) print(string.format("zzpt1: %s lands %.1f m ahead", name, land(v, 1.3))) end
  for _, deg in ipairs({ 0, 40 }) do
    look(deg, false)
    for _, k in ipairs({ 0, 0.5, 1 }) do say(("crate charge %.1f, look %d deg"):format(k, deg), s.throwVel(me, k, "crate")) end
    say(("crate full charge, LT aim at %d deg"):format(deg), (function() look(deg, true); return s.throwVel(me, 1, "crate") end)())
    look(deg, false)
    say(("grenade/C4 fixed throw, look %d deg"):format(deg), s.throwVel(me, 1))
    look(deg, true)
    say(("grenade/C4 aimed (LT), look %d deg"):format(deg), s.throwVel(me, 1))
  end
  s.testAim = nil
  s.proofAim.p1 = nil
end)
