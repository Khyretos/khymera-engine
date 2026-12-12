-- luacheck: read globals cb
-- zz_vn1212.lua: KHY_OPTION_PROOF=vnbugs, the proof run of the bugs in Kees's 10 Dec voice notes (TASKS VN-1212), off
-- otherwise. Run it 70 s on the Ring, no rival, white and purple as player 1's colours:
--   KHY_OPTION_PROOF=vnbugs KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 KHY_OPTION_TEAM_COLOURS=White,Purple
-- A "zzvn:" log line for each step; pictures at the times in brackets (s after the match starts):
--    2 s  in front of your base: its sign is a warehouse icon and "White base", no part counts (G588)   [3-5]
--    6 s  a pistol in hand: "LT aim" one row above "RT shoot", neither under the other (G590)           [7-9]
--   10 s  a C4 used: the detonator in hand, the corner says "RT detonate", no "0" count (G579)          [11-14]
--   15 s  a grenade offered while the C4 is out: refused, "SET OFF YOUR C4 FIRST" (G579)                [15-17]
--   18 s  two C4 2 m apart, a grenade blast on the first: both go ("set off by a blast" logged) (G579)
--   24 s  a C4 shot: it goes at once ("shot ... charge" logged) (G579)
--   30 s  a buddy sent for the crate you look at: it walks over and lifts it ("sent ... for the crate", then
--         "zzvn: buddy holds the crate") (G560)                                                        [30-45]
--   48 s  the buddy card's portrait: the team's white, not black (G586)                                 [48-50]
--   52 s  a pistol in hand, then a new match (cb.restart): "items: new match 1: slots and hands empty", the hands
--         empty in the new match (G585)                                                                 [55-58]
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("proof") == "vnbugs") then return end

local function say(fmt, ...) print("zzvn: " .. string.format(fmt, ...)) end
local items = shared.cb.file and shared.cb.file("items") or {}

-- the second match of the run (G585): what is in the hands now
if shared.cb.vnRestarted then
  local t0
  hook.Add("Think", "cb.proof.vn1212", function()
    local me = shared.cb.people and shared.cb.people.p1
    if not (me and me.playing()) then return end
    t0 = t0 or khy.time()
    if t0 and khy.time() - t0 > 3 then
      local h = shared.cb.itemHeld and shared.cb.itemHeld.p1
      say("new match %s: in p1's hand %s (want none)", tostring(cb and cb.match and cb.match()), h and h.key or "none")
      t0 = math.huge
    end
  end)
  return
end

local t0, step = nil, 0
local buddy, crate = nil, nil
hook.Add("Think", "cb.proof.vn1212", function()
  local s = shared.cb
  local me = s and s.people and s.people.p1
  if not (me and me.playing() and s.equip and s.summon) or s.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  local ahead = me.facing()
  ahead = Vec(ahead.x, 0, ahead.z):normalized()
  local b = s.bases and s.bases[me.team]
  if step == 0 and t > 2 and b then
    local out = b.gate and b.gate.out or Vec(1, 0, 0)
    local stand = (b.gate and b.gate.pos or me.pos()) + out * 14
    me.teleport(stand + Vec(0, 0.1, 0), stand - out)
    say("in front of the %s base (sign: icon + team name)", s.teamName and s.teamName(me.team) or me.team)
    say("buddy summoned: %s (it comes down by parachute on the pad)", tostring(s.summon(me.team, "ally")))
    step = 1
  elseif step == 1 and t > 6 then
    s.equip(me, "pistol")
    s.useSlot("p1", "weapon")
    say("pistol in hand: aim above shoot")
    step = 2
  elseif step == 2 and t > 10 then
    s.equip(me, "c4", 2)
    s.useSlot("p1", "tool")
    say("C4 used: %s; detonator in hand %s", tostring(s.useHeld("p1")), tostring((s.itemHeld.p1 or {}).detonator))
    step = 3
  elseif step == 3 and t > 15 then
    say("grenade while the C4 is out: blocked %s", tostring(s.equipBlocked(me, "grenade")))
    step = 4
  elseif step == 4 and t > 18 then
    s.detonate("p1") -- (the first one goes)
    for k = 1, 2 do
      local at = me.pos() + ahead * (4 + 2 * k) + Vec(0, 1.0, 0)
      s.throwC4(at, Vec(0, -3, 0), items.c4, "p1")
    end
    say("two C4 dropped 2 m apart")
    step = 5
  elseif step == 5 and t > 20 then
    local first = s.charges[1]
    if first and s.boom then s.boom(first.pos, items.grenade, "p1") end
    say("a grenade blast on the first C4 at %s", first and string.format("%.1f %.1f", first.pos.x, first.pos.z) or "none")
    step = 6
  elseif step == 6 and t > 24 then
    local at = me.pos() + ahead * 5 + Vec(0, 1.0, 0)
    s.throwC4(at, Vec(0, -3, 0), items.c4, "p1")
    step = 7
  elseif step == 7 and t > 26 then
    local c = s.charges[#s.charges]
    if c then
      local from = me.pos() + Vec(0, 1.5, 0)
      hook.Run("CbShot", c.pos + (c.pos - from):normalized() * 0.5, (c.pos - from):normalized(), 0, "p1", from, 0)
    end
    say("a shot through the C4: %s", c and "fired" or "no C4")
    step = 8
  elseif step == 8 and t > 30 then
    crate = s.spawnCrate and s.spawnCrate(me.pos() + ahead * 7 + Vec(0, 3, 0))
    step = 9
  elseif step == 9 and t > 33 then
    buddy = s.buddiesOf and s.buddiesOf(me.team)[1]
    local a = buddy
    if crate and a then
      me.teleport(me.pos(), crate.pos)
      s.giveOrder("p1", a, "take", me)
      say("buddy %s sent for the crate at %.1f %.1f", a.id, crate.pos.x, crate.pos.z)
    else
      say("no buddy (%s) or crate (%s)", tostring(a), tostring(crate))
    end
    step = 10
  elseif step == 10 and t > 34 then
    local a = buddy
    if a and a.held then
      say("buddy holds the crate after %.1f s", t - 33)
      step = 11
    elseif t > 46 then
      say("buddy did not lift the crate in 12 s (at %.1f %.1f, crate %.1f %.1f)", a and a.pos.x or 0, a and a.pos.z or 0,
        crate and crate.pos.x or 0, crate and crate.pos.z or 0)
      step = 11
    end
  elseif step == 11 and t > 48 then
    say("buddy card: the portrait in the team colour (%s)", s.teamHex and s.teamHex(me.team) or "?")
    step = 12
  elseif step == 12 and t > 52 then
    s.equip(me, "pistol")
    s.useSlot("p1", "weapon")
    say("pistol in hand, a new match next")
    step = 13
  elseif step == 13 and t > 54 then
    s.vnRestarted = true
    cb.restart()
    step = 14
  end
end)
print("zz_vn1212.lua: voice-note bugs proof (KHY_OPTION_LEVEL=ring KHY_OPTION_RIVAL=0 KHY_OPTION_TEAM_COLOURS=White,Purple)")
