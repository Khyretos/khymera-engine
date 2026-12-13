-- celebrate.lua: the win celebration (G584, Kees 2026-12-10 22:42: "the winning team in the centre cheering and
-- high-fiving, the other teams disappointed"). When the match is over (hook MatchOver, rules.lua) the winners' players,
-- buddies (ally.lua) and the rival (when it won) stand in a ring on the centre drop square facing each other and cheer
-- (Dance_Loop, Celebration, Yes: the first the body has; "Yes" is the stand-in for a high five until there is a clip
-- for it); everyone else stays where they are, hanging their heads. The camera holds a shot of the centre till the
-- win screen takes you back. shared.cb.celebrateSpot() -> the centre, shared.cb.celebrateClips -> {win = {...}, lose = {...}}.
-- Tunables: Inspector > Game settings > Win celebration.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local K = tune.table("celebrate", {
  ON = 1,              -- 1: the celebration; 0: the match just stops where it is
  RING_M = 2.0,        -- m from the centre the winners stand
  CAM_BACK_M = 9,      -- m the camera stands off the centre
  CAM_UP_M = 3.5,      -- m over the ground
  CHEER_EVERY_S = 2.4, -- s between a player's cheers (each clip plays once)
  START_S = 0.1,       -- s after the match ends: every other MatchOver hook has run (ally.lua stops the buddies)
  WHOLE_BODY = 1,      -- 1: the cheer moves the whole body (legs too); 0: from the chest up, as a strike
}, "Win celebration")
shared.cb.celebrateClips = {
  win = { "Dance_Loop", "Celebration", "Yes" },
  lose = { "Defeated", "Sad_Idle", "Idle_Loop" },
}
shared.cb.celebrateSpot = function()
  for _, d in ipairs(shared.cb.drops or {}) do
    if d.kind == "centre" then return d.pos end
  end
  return Vec(0, 0, 0)
end
-- the i-th of n spots in the ring round the centre, and the way to face (in, at the others)
shared.cb.celebrateRing = function(i, n)
  local c = shared.cb.celebrateSpot()
  local a = (i - 1) / math.max(1, n) * math.pi * 2
  local at = c + Vec(math.sin(a) * K.RING_M, 0, math.cos(a) * K.RING_M)
  if nav and nav.ready and nav.ready() and nav.nearest then at = nav.nearest(at) or at end
  return at, Vec(c.x - at.x, 0, c.z - at.z)
end

local party = nil -- { winner, people = {id -> "win" | "lose"}, next }
-- (a new match: the last one's shot is let go, and the players can move again)
pcall(camera.release, 0)
if shared.cb.each then shared.cb.each(function(p) if p.still then p.still(false) end end) end

local function start(winner)
  local winners, others = {}, {}
  shared.cb.each(function(p)
    if p.playing() then if p.team == winner then winners[#winners + 1] = p else others[#others + 1] = p end end
  end)
  local buddies = {}
  for _, a in ipairs(shared.cb.buddiesOf and shared.cb.buddiesOf(winner) or {}) do if not a.out then buddies[#buddies + 1] = a end end
  local rivalWins = shared.cb.rival and shared.cb.rival() ~= nil and winner == (shared.cb.rivalTeam and shared.cb.rivalTeam() or "blue")
  local n = #winners + #buddies + (rivalWins and 1 or 0)
  party = { winner = winner, people = {}, next = 0, said = {} }
  local i = 0
  for _, p in ipairs(winners) do
    i = i + 1
    local at, face = shared.cb.celebrateRing(i, n)
    p.teleport(at + Vec(0, 0.1, 0), face)
    if p.still then p.still(true) end
    party.people[p.id] = "win"
  end
  for _, a in ipairs(buddies) do
    i = i + 1
    if shared.cb.allyCelebrate then shared.cb.allyCelebrate(a, shared.cb.celebrateRing(i, n)) end
  end
  if rivalWins and shared.cb.rivalPark then
    i = i + 1
    local at, face = shared.cb.celebrateRing(i, n)
    shared.cb.rivalPark(at, face, 60)
  end
  for _, p in ipairs(others) do
    if p.still then p.still(true) end
    party.people[p.id] = "lose"
  end
  -- the shot: from the winners' base side of the centre, a little up
  local c = shared.cb.celebrateSpot()
  local b = shared.cb.bases and shared.cb.bases[winner]
  local away = b and b.centre and Vec(b.centre.x - c.x, 0, b.centre.z - c.z) or Vec(0, 0, 1)
  away = away:length() > 0.1 and away:normalized() or Vec(0, 0, 1)
  pcall(camera.hold, c + away * K.CAM_BACK_M + Vec(0, K.CAM_UP_M, 0), c + Vec(0, 1.0, 0), { blend = 1.0 })
  print(string.format("celebrate: %s wins: %d cheering in the centre (%d players, %d buddies%s), %d others", winner, n, #winners,
    #buddies, rivalWins and ", the rival" or "", #others))
end
-- G584 (BUILD 92cc6a0dd vnui: "two figures standing still, no cheering"): hook order is not fixed, so ally.lua's
-- MatchOver (stop every buddy) could run after allyCelebrate and undo it. The party starts a moment later instead.
hook.Add("MatchOver", "cb.celebrate", function(winner)
  if K.ON ~= 1 then return end
  timer.Simple(K.START_S, function() start(winner) end)
end)

hook.Add("Think", "cb.celebrate", function()
  if not party then return end
  local now = khy.time()
  if now < party.next then return end
  party.next = now + K.CHEER_EVERY_S
  for id, how in pairs(party.people) do
    local p = shared.cb.people and shared.cb.people[id]
    if p and p.strike then
      -- (G584, BUILD 2059f887c: "no clip played" while the emote ring's dance, same clips, plays: the person's strike gave
      -- no answer, and the whole-body mask is untried on the PC) each clip in turn, whole body first, then from the chest
      -- up as the emotes do; the line names the clip and the way it went
      local played, way = nil, nil
      for _, clip in ipairs(shared.cb.celebrateClips[how]) do
        if K.WHOLE_BODY == 1 then
          local ok, r = pcall(p.strike, { clip }, { rate = 1.0, mask = { "pelvis" } })
          if ok and r then played, way = clip, "whole body"; break end
        end
        local ok, r = pcall(p.strike, { clip }, { rate = 1.0 })
        if ok and r then played, way = clip, "chest up"; break end
      end
      if not party.said[id] then
        party.said[id] = true
        -- one line a person: a body without any of the clips stands still, and this says so
        print(string.format("celebrate: %s %s: %s", id, how, played and ("playing " .. played .. " (" .. way .. ")")
          or ("no clip played (" .. table.concat(shared.cb.celebrateClips[how], ", ") .. ")")))
      end
    end
  end
end)
