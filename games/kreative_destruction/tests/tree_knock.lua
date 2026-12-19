-- tree_knock.lua: the pickup driven into a known town 1 tree (Kees 16 Dec 00:33: "hit trees ... topple over the tree";
-- town1_props.lua knock, KHY_OPTION_KD_KNOCK=0 the before). --frames 600.
-- Into town; the tree nearest the pickup's parking spot is picked; the truck is set 14 m from it on the line from the
-- tree toward the parking spot (the street side), facing it, and driven at it with the throttle full, steered at its
-- trunk, from f 90. A side camera on the tree (KHY_OPTION_KNOCKCAM=chase: the game's).
-- TEST lines: the tree and the start, the speed when the nose got there, the tree's pieces before/after (a break shows
-- as more pieces) and how far its highest piece came down, the truck's health and dents after.
local f, S = 0, shared.state
local tree, did0, startAt, cam, hitSpeed, topY, topSpeed, nearest
local function treeTop(p)
  local best
  for _, q in ipairs(carry.inside and carry.inside(p.base - Vec(6, 0, 6), p.base + Vec(6, 20, 6)) or {}) do
    if not best or q.pos.y > best then best = q.pos.y end
  end
  return best
end
hook.Add("Think", "zz_treeknock", function()
  f = f + 1
  if f == 10 then
    S.yardAccess, S.vehicles = true, { pickup = true }
    shared.enterTown()
    if shared.look and shared.look.setHour then shared.look.setHour(13) end
  end
  local id = shared.pickup and shared.pickup.id()
  local st = id and vehicle.state(id)
  if not (st and st.pos) then return end
  if f == 60 then
    local best
    for d, p in pairs(shared.town1Props.props()) do
      if p.kind == "tree" and p.base then
        local dd = (Vec(p.base.x - st.pos.x, 0, p.base.z - st.pos.z)):length()
        if dd > 16 and (not best or dd < best) then best, tree, did0 = dd, p, d end
      end
    end
    if not tree then print("TEST FAIL: no town 1 tree"); return end
    local away = Vec(st.pos.x - tree.base.x, 0, st.pos.z - tree.base.z)
    away = away * (1 / away:length())
    startAt = tree.base + away * 14 + Vec(0, 0.8, 0)
    local face = away * -1
    vehicle.reset(id, startAt, math.deg(math.atan(face.x, face.z)))
    print(("TEST tree %d at %.1f %.1f %.1f, truck from %.1f %.1f, %.1f m"):format(did0, tree.base.x, tree.base.y, tree.base.z, startAt.x, startAt.z, best))
  end
  if not tree then return end
  if khy.option("knockcam") ~= "chase" and f > 60 and startAt then
    if not cam then
      local d = Vec(startAt.x - tree.base.x, 0, startAt.z - tree.base.z)
      d = d * (1 / d:length())
      cam = tree.base + Vec(d.z, 0, -d.x) * 11 + d * 3 + Vec(0, 3, 0)
    end
    camera.hold(cam, tree.base + Vec(0, 2, 0), { blend = 0 })
  end
  if f >= 90 and f < 400 then
    local to = Vec(tree.base.x - st.pos.x, 0, tree.base.z - st.pos.z)
    local steer = 0 -- (set facing it: steering by the sign guess could turn it away)
    if st.parked and vehicle.park then vehicle.park(id, false) end -- (parked: asleep; pedals alone do not wake it, BUILD 16 Dec: speed 0.0)
    vehicle.drive(id, { throttle = 1, brake = 0, steer = steer, handBrake = 0 })
    if not hitSpeed and tree.knocked then hitSpeed = math.abs(st.speed or 0) end
    topSpeed = math.max(topSpeed or 0, math.abs(st.speed or 0))
    nearest = math.min(nearest or 1e9, to:length())
  end
  if f == 85 then topY = treeTop(tree) end
  if f == 400 then vehicle.drive(id, { throttle = 0, brake = 1, steer = 0, handBrake = 1 }) end
  if f == 590 then
    local dmg = vehicle.damage and vehicle.damage(id) or {}
    local now = treeTop(tree)
    print(("TEST the truck: top speed %.1f m/s, nearest to the trunk %.1f m (its middle)"):format(topSpeed or 0, nearest or -1))
    print(("TEST knocked %s (speed then %.1f m/s), tree awake %s, pieces %d, highest piece %.1f -> %.1f m, truck health %.2f dents %d (knock %s)"):format(
      tostring(tree.knocked == true), hitSpeed or 0, tostring(tree.id ~= nil), tree.id and breakable.pieces(tree.id) or 0,
      topY or -1, now or -1, dmg.health or -1, dmg.dents or -1, khy.option("kd_knock") == "0" and "off" or "on"))
  end
end)
