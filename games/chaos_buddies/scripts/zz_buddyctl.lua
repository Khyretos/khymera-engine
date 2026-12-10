-- luacheck: read globals cb
-- zz_buddyctl.lua: KHY_OPTION_PROOF=buddyctl, the buddy controls proof run (Kees 10 Dec 14:39 / 14:41), off otherwise.
-- Player 1's team gets a ninja, a soldier and a cyborg buddy; then, a line in the log for each:
--   14 s  every buddy (landed by then) told to follow you: they come into view (team colours, badges over heads)
--   24 s  an SMG 12 m ahead of you, the ninja sent for it: a katana only, it can't use it, so it brings it to you
--         (its card reads BRINGING IT on the way back)
--   40 s  a grenade 3 m ahead, the cyborg sent for it: its tool slot is empty, so it keeps it (a tool square, x1)
--   55 s  buddy 2's orders ring held open for 4 s, "follow" picked (for the picture)
--   45 s  the soldier told to attack: it throws its grenade at a foe 4-18 m away; every 5 s how far its foe is
--   65 s  a drone launched, told to come to you (it hovers 5 m ahead of you, 3.2 m up), then (85 s) to get crates
-- Every 10 s: what each buddy holds. Run it with KHY_OPTION_RIVAL=1 (a foe to throw at), 120 s or more.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("proof") == "buddyctl") then return end

local t0, step, nextLog, nextFoe = nil, 0, 0, 45
local function kindOf(team, kind)
  for _, a in ipairs(shared.cb.buddiesOf(team)) do if a.kind == kind then return a end end
end
local function lying(key)
  for _, p in ipairs(shared.cb.allPickups and shared.cb.allPickups() or {}) do if p.key == key then return p end end
end
local function gearLine(a)
  local g = a.gear or {}
  return string.format("%s [%s] weapons {%s} tool %s x%d item %s order %s state %s", a.id, a.kind, table.concat(g.weapons or {}, ","),
    tostring(g.tool), g.toolLeft or 0, tostring(a.item), tostring(a.order), tostring(a.state))
end
local function send(me, kind, key)
  local a, it = kindOf(me.team, kind), lying(key)
  if a and it then shared.cb.giveOrder("p1", a, "take", me, it)
  else print(string.format("buddyctl: no %s or no %s lying", kind, key)) end
end
hook.Add("Think", "cb.proof.buddyctl", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.summon and cb.buddiesOf) or cb.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  local ahead = me.facing()
  if step == 0 and t > 3 then
    for _, k in ipairs({ "cyborg", "ninja", "soldier" }) do print("buddyctl: summon " .. k .. " " .. tostring(cb.summon(me.team, k))) end
    step = 1
  elseif step == 1 and t > 14 then
    for _, a in ipairs(cb.buddiesOf(me.team)) do cb.giveOrder("p1", a, "follow", me) end
    step = 2
  elseif step == 2 and t > 24 then
    cb.buddyPut("smg", me.pos() + ahead * 12); step = 3
  elseif step == 3 and t > 25 then
    send(me, "ninja", "smg"); step = 4
  elseif step == 4 and t > 40 then
    cb.buddyPut("grenade", me.pos() + ahead * 3); step = 5
  elseif step == 5 and t > 41 then
    send(me, "cyborg", "grenade"); step = 6
  elseif step == 6 and t > 45 then
    local a = kindOf(me.team, "soldier")
    if a then cb.giveOrder("p1", a, "attack", me) else print("buddyctl: no soldier") end
    step = 7
  elseif step == 7 and t > 55 then
    -- buddy 2's orders ring held open 4 s, FOLLOW picked (rings.lua; the soldier is not called back)
    local b2 = cb.buddiesOf(me.team)[2]
    local okR = b2 and cb.ringProof and cb.ringProof.open("orders", { who = "buddy", a = b2, title = "BUDDY 2" })
    if okR then cb.ringProof.pick(5) end
    print("buddyctl: orders ring open " .. tostring(okR))
    step = 75
  elseif step == 75 and t > 59 then
    if cb.ringProof then cb.ringProof.run() end
    step = 8
  elseif step == 8 and t > 65 then
    if cb.launchDrone then print("buddyctl: drone " .. tostring(cb.launchDrone(me.team, me.pos() + Vec(0, 2, 0), "p1"))) end
    step = 9
  elseif step == 9 and t > 67 then
    print("buddyctl: drone follow " .. tostring(cb.droneOrder and cb.droneOrder(me.team, "follow", "p1")))
    step = 10
  elseif step == 10 and t > 85 then
    print("buddyctl: drone crates " .. tostring(cb.droneOrder and cb.droneOrder(me.team, "crates", "p1")))
    step = 11
  end
  if t >= nextLog then
    nextLog = t + 10
    for _, a in ipairs(cb.buddiesOf(me.team)) do print("buddyctl: " .. gearLine(a)) end
  end
  if step >= 7 and t >= nextFoe then
    nextFoe = t + 5
    local s = kindOf(me.team, "soldier")
    if s then
      local e = s.attacking
      print(string.format("buddyctl: soldier %s, foe %s %s", tostring(s.state), e and tostring(e.id) or "none",
        e and e.pos and string.format("%.1f m", (Vec(e.pos.x - s.pos.x, 0, e.pos.z - s.pos.z)):length()) or ""))
    end
  end
end)
