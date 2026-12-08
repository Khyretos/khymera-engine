-- wreck_bake.lua (test, Kees 2026-12-08 22:53): the wreck's bake run. Run with KHY_OPTION_BAKE_WRECK=1 (and
-- KHY_OPTION_BAKE_QUICK=1 on the cloud: the fire stands 6 s, not a minute): the meteorite strikes the house, the fire
-- burns and the char spreads from where it landed, then the wreck is put to sleep and saved (meteor_house.lua,
-- B.meteorHouse.bakeFire). --frames 1500; the run starts at f520. TEST lines: the fire, the char as it spreads, the bake.
-- Shots (frames from the run start): f640 the strike, f900 burning, f1200 out, f1480 the saved wreck.
local f, O = 0, 520
local baked
hook.Add("WreckBaked", "zz_wreck_bake", function(n, file) baked = { n = n, file = file } end)
hook.Add("Think", "zz_wreck_bake", function()
  f = f + 1
  local H = shared.meteorHouse
  if not H then return end
  if f % 60 == 0 and f > O then
    print(("TEST f%d smashed %s, fires %d, burnt pieces %d"):format(f, tostring(H.smashed), shared.burn and shared.burn.count() or -1,
      breakable.char and H.id and breakable.char(H.id) or -1))
  end
  if f == O + 970 then
    print(("TEST baked: %s"):format(baked and ("%s breakables to %s"):format(tostring(baked.n), tostring(baked.file)) or "no"))
    print("TEST " .. ((baked and baked.n and baked.n > 0) and "PASS" or "FAIL") .. " wreck_bake")
  end
  -- the camera on the house from the side the rock came in, high
  local at = H.hit or H.pos
  if at and f > O + 100 then
    camera.hold(Vec(at.x, 0, at.z) + Vec(-14, 9, 10), Vec(at.x, 1.2, at.z), { blend = 0 })
  end
end)
