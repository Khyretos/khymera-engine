-- luacheck: read globals cb
-- zz_buddyctl.lua: KHY_OPTION_PROOF=buddyctl, the buddy controls proof run (Kees 10 Dec 14:39 / 14:41), off otherwise.
-- Player 1's team gets a ninja, a soldier and a cyborg buddy; then, a line in the log for each:
--   20 s  an SMG beside you, the ninja sent for it: a katana only, it can't use it, so it brings it to you
--   40 s  a grenade beside you, the cyborg sent for it: its tool slot is empty, so it keeps it
--   55 s  the wheel held open over buddy 2 for 4 s, "attack" picked (for the picture)
--   60 s  the soldier told to attack: it throws its grenade at a foe 4-14 m away
--   65 s  a drone launched, told to come to you, then (75 s) to get crates
-- Every 10 s: what each buddy holds. Run it with KHY_OPTION_RIVAL=1 (a foe to throw at).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("proof") == "buddyctl") then return end

local t0, step, nextLog = nil, 0, 0
local function kindOf(team, kind)
  for _, a in ipairs(shared.cb.buddiesOf(team)) do if a.kind == kind then return a end end
end
local function gearLine(a)
  local g = a.gear or {}
  return string.format("%s [%s] weapons {%s} tool %s x%d item %s order %s", a.id, a.kind, table.concat(g.weapons or {}, ","),
    tostring(g.tool), g.toolLeft or 0, tostring(a.item), tostring(a.order))
end
hook.Add("Think", "cb.proof.buddyctl", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.summon and cb.buddiesOf) or cb.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  local front = me.pos() + me.facing() * 1.5
  if step == 0 and t > 3 then
    for _, k in ipairs({ "ninja", "soldier", "cyborg" }) do print("buddyctl: summon " .. k .. " " .. tostring(cb.summon(me.team, k))) end
    step = 1
  elseif step == 1 and t > 20 then
    cb.buddyPut("smg", front); step = 2
  elseif step == 2 and t > 21 then
    local a = kindOf(me.team, "ninja")
    if a then cb.giveOrder("p1", a, "take", me) else print("buddyctl: no ninja") end
    step = 3
  elseif step == 3 and t > 40 then
    cb.buddyPut("grenade", front); step = 4
  elseif step == 4 and t > 41 then
    local a = kindOf(me.team, "cyborg")
    if a then cb.giveOrder("p1", a, "take", me) else print("buddyctl: no cyborg") end
    step = 5
  elseif step == 5 and t > 55 then
    print("buddyctl: wheel open " .. tostring(cb.proofWheel(me, 2, 7, 4)))
    step = 6
  elseif step == 6 and t > 60 then
    local a = kindOf(me.team, "soldier")
    if a then cb.giveOrder("p1", a, "attack", me) else print("buddyctl: no soldier") end
    step = 7
  elseif step == 7 and t > 65 then
    if cb.launchDrone then print("buddyctl: drone " .. tostring(cb.launchDrone(me.team, me.pos() + Vec(0, 2, 0), "p1"))) end
    step = 8
  elseif step == 8 and t > 67 then
    print("buddyctl: drone follow " .. tostring(cb.droneOrder and cb.droneOrder(me.team, "follow", "p1")))
    step = 9
  elseif step == 9 and t > 75 then
    print("buddyctl: drone crates " .. tostring(cb.droneOrder and cb.droneOrder(me.team, "crates", "p1")))
    step = 10
  end
  if t >= nextLog then
    nextLog = t + 10
    for _, a in ipairs(cb.buddiesOf(me.team)) do print("buddyctl: " .. gearLine(a)) end
  end
end)
