-- site_look.lua (test): pictures of tonight's site changes (Kees 2026-12-06 23:05-23:07 and n89): the Synty street and
-- pavement tiles (tile_row), the grass out to 90 m and off the paving, the barrow walkway with its landing and 90 degree
-- turn (G344), the bigger shed (G345), the foreman's truck spot and route (G341). KHY_OPTION_METEOR=off, --frames 300.
-- Then a 1.2 m plank picked up (G330 the carried-item line, G337 the grips' pad low on the left).
-- Shots: f60 over the street, f120 the walkway, f180 the shed, f240 grass beside the pavement, f290 the truck, f420 carrying.
local f = 0
local plank
local function hold(from, at) camera.hold(from, at, { blend = 0 }) end
hook.Add("Think", "zz_site_look", function()
  f = f + 1
  if f == 5 then
    player.teleport(Vec(0, 0, 11), Vec(0, 0, -1))
    local R = shared.cartRamp and shared.cartRamp()
    print(("TEST walkway deck %s foot %s"):format(tostring(R and R.deck), tostring(R and R.foot)))
    local h = shared.hut
    print(("TEST shed size %s"):format(tostring(h and h.size)))
    local u = shared.uteSpot
    print(("TEST truck at %s route %d points"):format(tostring(u and u.pos), u and u.route and #u.route or 0))
  end
  -- KHY_OPTION_HORIZON=1 (G492): f6-99 a level look across the land to the hills instead (280 m; the old range cut it
  -- at 100 m: KHY_OPTION_VIEWRANGE=100 gives that before picture)
  if f >= 6 and f < 100 then
    -- (from 40 m up, over the yard's fence and trees: at eye height on 8c2c8d126 the fence 40 m off hid the land, and the
    -- before at 100 m looked the same as the after; from up here the land past ~100 m is gone in the before)
    if khy.option("horizon") then hold(Vec(0, 40, 60), Vec(0, 0, -200)) else hold(Vec(-6, 14, 30), Vec(0, 0, 10)) end
  end
  if f >= 100 and f < 160 then
    local R = shared.cartRamp and shared.cartRamp()
    if R and R.deck then hold(R.deck + Vec(7, 6, 7), R.deck + Vec(0, -0.5, 0)) end
  end
  if f >= 160 and f < 220 then
    local h = shared.hut
    if h then hold(h.pos + Vec(4.5, 2.6, 5.5), h.pos + Vec(0, 1.2, 0)) end
  end
  if f >= 220 and f < 260 then hold(Vec(4, 1.3, 7.2), Vec(-4, 0.1, 10.5)) end
  if f == 300 then
    camera.release()
    player.teleport(Vec(0, 0, 10), Vec(0, 0, -1))
    local st = breakable.structure { pos = Vec(0, 0, 9.3), ground = false, parts = {
      { pos = Vec(0, 0.03, 0), size = Vec(1.2, 0.04, 0.2), material = "wood", chunk = 1.2, grain = "x" } } }
    plank = (breakable.release(st, 1, Vec(0, 0, 0)) or {})[1]
  end
  if f == 315 and plank then player.stow(true); shared.carryPickUp(carry.piece(plank)) end
  if f == 410 then
    local h = carry.held()
    print(("TEST carried: %s; line: %s"):format(tostring(h ~= nil), tostring(h and shared.carryLine(carry.piece(h.body or plank)))))
  end
  if f >= 260 and f < 300 then
    local u = shared.uteSpot
    if u then hold(u.pos + Vec(6, 4, 7), u.pos) end
  end
end)
