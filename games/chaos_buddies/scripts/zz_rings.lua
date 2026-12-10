-- luacheck: read globals cb
-- zz_rings.lua: KHY_OPTION_PROOF=rings, the D-pad rings proof run (Kees 10 Dec 15:36), off otherwise. Run it with
-- KHY_OPTION_RIVAL=1 for 110 s or more. Player 1 gets a cyborg, a ninja and a soldier, an SMG and a grenade, and a
-- drone; then, a "zzrings:" log line for each step (pictures at the times in brackets):
--   14 s  buddy ring open, buddy 2 picked            [15-16]
--   17 s  its orders ring, FOLLOW picked            [18-19]   20 s  done; 22 s EVERYONE -> FOLLOW
--   26 s  items ring open, the SMG picked           [27-28]   29 s  done: the SMG in hand
--   33 s  the map open, its cursor on the rival     [34-36]   37 s  a tap ping there [38-39]; 40 s map shut
--   42 s  the rival parked 20 m ahead; ping ring open over it, ATTACK HERE picked [43-44]; 45 s done
--   60 s  a grenade 8 m ahead, GET THIS pinged on it: a buddy fetches it
--   75 s  DEFEND HERE pinged 10 m to the side: the buddies go and hold there (90 s: how far each is from it)
--   95 s  COME TO ME: buddies and drone back to you
-- Every 5 s: each buddy's order, state and how far it is from its foe or spot.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("proof") == "rings") then return end

local t0, step, nextLog = nil, 0, 0
local spot -- the last ping's spot
local function flatDist(a, b) local dx, dz = a.x - b.x, a.z - b.z; return math.sqrt(dx * dx + dz * dz) end
local function lying(key)
  for _, p in ipairs(shared.cb.allPickups and shared.cb.allPickups() or {}) do if p.key == key then return p end end
end
local function say(fmt, ...) print("zzrings: " .. string.format(fmt, ...)) end

hook.Add("Think", "cb.proof.rings", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  local R = cb and cb.ringProof
  if not (me and me.playing() and cb.summon and R) or cb.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  local ahead = me.facing()
  local side = Vec(-ahead.z, 0, ahead.x)
  if step == 0 and t > 3 then
    for _, k in ipairs({ "cyborg", "ninja", "soldier" }) do say("summon %s %s", k, tostring(cb.summon(me.team, k))) end
    if cb.equip then pcall(cb.equip, me, "grenade"); pcall(cb.equip, me, "smg") end
    cb.useSlot("p1", "hand")
    step = 1
  elseif step == 1 and t > 6 then
    if cb.launchDrone then say("drone %s", tostring(cb.launchDrone(me.team, me.pos() + Vec(0, 2, 0), "p1"))) end
    step = 2
  elseif step == 2 and t > 14 then
    say("buddy ring %s", tostring(R.open("buddies"))); R.pick(2)
    local r = cb.ringNow()
    if r then
      local names = {}
      for i, e in ipairs(r.entries) do names[#names + 1] = i .. "=" .. e.word end
      say("buddy ring entries: %s", table.concat(names, ", "))
    end
    step = 3
  elseif step == 3 and t > 17 then
    R.run()
    local r = cb.ringNow()
    say("now the %s ring: %s", r and r.kind or "none", r and r.title or "")
    R.pick(5)
    step = 4
  elseif step == 4 and t > 20 then
    R.run()
    local b2 = cb.buddiesOf(me.team)[2]
    say("buddy 2 order %s", b2 and tostring(b2.order) or "none")
    step = 5
  elseif step == 5 and t > 22 then
    R.open("buddies")
    local r = cb.ringNow()
    local all
    for i, e in ipairs(r and r.entries or {}) do if e.who == "all" then all = i end end
    R.pick(all or 1); R.run()
    local r2 = cb.ringNow()
    for i, e in ipairs(r2 and r2.entries or {}) do if e.order == "follow" then R.pick(i) end end
    R.run()
    local o = {}
    for _, a in ipairs(cb.buddiesOf(me.team)) do o[#o + 1] = a.id .. "=" .. tostring(a.order) end
    say("everyone follow: %s", table.concat(o, " "))
    step = 6
  elseif step == 6 and t > 26 then
    say("items ring %s", tostring(R.open("items")))
    local r = cb.ringNow()
    local names = {}
    for i, e in ipairs(r and r.entries or {}) do names[#names + 1] = i .. "=" .. e.word; if e.word == "SMG" then R.pick(i) end end
    say("items ring entries: %s", table.concat(names, ", "))
    step = 7
  elseif step == 7 and t > 29 then
    R.run()
    local h = cb.held("p1")
    say("in hand: %s%s", h and h.key or "fists", h and h.stowed and " (away)" or "")
    step = 8
  elseif step == 8 and t > 33 then
    R.map(true)
    local rv = cb.rival and cb.rival()
    local at = rv and rv.pos or (me.pos() + ahead * 25)
    R.cursor(Vec(at.x, at.y, at.z))
    say("map open %s, cursor %.1f %.1f", tostring(cb.mapOpen("p1")), at.x, at.z)
    step = 9
  elseif step == 9 and t > 37 then
    spot = R.aimSpot()
    cb.ping(me, "look", spot)
    step = 10
  elseif step == 10 and t > 40 then
    R.map(false)
    step = 11
  elseif step == 11 and t > 42 then
    if cb.rivalPark then cb.rivalPark(me.pos() + ahead * 20, ahead * -1, 30) end
    spot = me.pos() + ahead * 20
    say("ping ring %s", tostring(R.pingRing(spot)))
    R.pick(2)
    step = 12
  elseif step == 12 and t > 45 then
    R.run()
    step = 13
  elseif step == 13 and t > 60 then
    -- on the walkable ground nearest that spot (PC check 0021: 8 m ahead lay off the navmesh by the garage door and no
    -- buddy could reach it)
    local p = me.pos() + ahead * 8
    p = nav and nav.nearest and nav.nearest(p) or p
    say("grenade put at %.1f %.1f %.1f", p.x, p.y, p.z)
    cb.buddyPut("grenade", p)
    step = 14
  elseif step == 14 and t > 61 then
    local it = lying("grenade")
    spot = it and it.pos or (me.pos() + ahead * 8)
    cb.ping(me, "get", spot)
    step = 15
  elseif step == 15 and t > 75 then
    spot = me.pos() + side * 10
    cb.ping(me, "defend", spot)
    step = 16
  elseif step == 16 and t > 95 then
    cb.ping(me, "come", me.pos())
    spot = nil
    step = 17
  end
  if t >= nextLog and step >= 4 then
    nextLog = t + 5
    for _, a in ipairs(cb.buddiesOf(me.team)) do
      local e = a.attacking
      say("%s [%s] order %s state %s item %s%s%s", a.id, tostring(a.kind), tostring(a.order), tostring(a.state), tostring(a.item),
        e and e.pos and string.format(", foe %.1f m", flatDist(e.pos, a.pos)) or "",
        spot and string.format(", spot %.1f m", flatDist(spot, a.pos)) or "")
    end
    say("pings %d, ring %s, map %s", #cb.pings(me.team), tostring(cb.ringNow() and cb.ringNow().kind), tostring(cb.mapOpen("p1")))
  end
end)
