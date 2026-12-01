-- meteor_fire.lua (test): the meteorite comes in through the side wall of the Synty house (scripts/meteor_house.lua,
-- Kees 2026-11-30: "falling right in the side of the house and charring part of the house ... burned down for a while
-- and then turning off"), then burn.lua sets it burning and lets it go out. Needs POLYGON_Town (not in git). The fire
-- is shortened here (B.burn: 4 s of flames, 3 s going out, 3 s of smoke) so a short run sees it start and end. TEST
-- lines: where it hit, the fires still burning each second. The camera looks at the side it came through.
local f, smashedAt, lastLine = 0, nil, -1
hook.Add("Think", "zz_meteor_fire", function()
  f = f + 1
  local B = shared.balance
  if f == 1 and B.burn and khy.option("burn") ~= "long" then B.burn.seconds, B.burn.fade, B.burn.smoke_after = 4, 3, 3 end
  local h = shared.meteorHouse
  if not h then if f == 5 then print("TEST meteor fire: no house") end return end
  local o = h.pos
  if f == 5 and player and player.teleport then player.teleport(o + Vec(-14, 0, 6), Vec(1, 0, -0.4)) end
  -- the side it comes in through (it comes from -x, a little +z): off that wall toward -z, clear of the hut
  if f >= 6 then camera.hold(o + Vec(-6.5, 2.0, -3.6), o + Vec(-2.2, 1.2, 0.2), { blend = 0 }) end
  if h.smashed and not smashedAt then
    smashedAt = f
    local at = h.hit or o
    print(("TEST meteor fire: hit at (%.1f %.1f %.1f) from the middle, %.1f m from the middle"):format(
      at.x - o.x, at.y - o.y, at.z - o.z, (Vec(at.x, o.y, at.z) - o):length()))
  end
  local sec = math.floor(khy.time())
  if smashedAt and shared.burn and sec ~= lastLine then
    lastLine = sec
    print(("TEST fire t=%d: %d fire(s) burning"):format(sec, shared.burn.count()))
  end
end)
