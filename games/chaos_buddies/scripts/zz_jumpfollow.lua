-- luacheck: read globals cb
-- zz_jumpfollow.lua: KHY_OPTION_PROOF=jumpfollow, the G631 (jump) and G632 (buddy follow) proof run, off otherwise.
-- It stands in for BUILD's unnamed probe that wrote fu2.txt's JUMP and FOLLOW lines, so the before and after runs are
-- the same script in the head. The times after the match starts:
--    0.5 s player 1 put on open ground (the spawn guard below) facing the clear way; a ninja buddy summoned
--    1.5 s runs that way (player.steer); 3.3 s a jump held 0.5 s at the run, 4.6 s stops (about 13 m out)
--                                                                                     -> "JUMP at <t> s (run): ..."
--    5.5 s sprints back the other way;    7.3 s a jump held 0.5 s at the sprint, 8.5 s stops (about 8 m behind the start)
--                                                                                     -> "JUMP at <t> s (sprint): ..."
--   11.5 s the buddy told to follow (again every 3 s while it is over 6 m away)
--   12-27 s out and back along the same clear line (2.4 s a leg, then 0.6 s stood still): two legs at a run, then
--           three at a sprint (Windows f52693182: at a run alone a 5 m/s buddy keeps up with or without FOLLOW_MATCH, both
--           3.1-3.2 m; at 8 m/s the rush tops out at 5.1 m/s and MATCH's at 6.4)
--                                                     -> "FOLLOW t <t> buddy <m> m away (run|sprint)" every 0.5 s
-- G692 (FOLLOW1, Kees 13 Dec: keep up with a sprint, about 2 m back): a regular buddy is summoned too (its kind speed
-- 1, the slowest follower), and each 0.5 s line is followed by one "FOLLOWEACH t <t> <kind> <m> m <clip> x<rate>" per
-- buddy; at 27 s "FOLLOWSUM <kind> sprint legs: mean <m> m, worst <m> m over <n> frames; clips <name> <share>% ..."
-- over the steady part of the sprint legs (the last 1.2 s of each 2.4 s leg). Before: KHY_OPTION_FOLLOW_SPRINT=0.
-- A JUMP line: length = flat metres from take-off to landing, height = the feet's top over the take-off, the seconds in
-- the air, and where it landed against the take-off; a jump still in the air 3 s after the press says so ("JUMP ... no
-- landing"). Landed = falling, the feet's down speed drops by over 2 m/s in one frame (the ground stopped them; in the
-- air gravity only ever adds down speed), or they stop going down for 2 frames. (Windows f52693182: "back within 3 cm of
-- the take-off" read the sprint jump as 1.2 s in the air for a 0.74 m top; 8352c710c r3: "stopped going down" still read
-- 1.37 s [theory: running on down a gentle slope after the landing reads as still falling, 3% at 8 m/s = 4 mm a frame].)
-- KHY_OPTION_JUMP_TRACE=1: a "JUMPTRACE" line each frame of each jump (t, feet y, up speed, flat speed) to settle it.
-- Game time, not the wall clock (Windows 8352c710c trace: the sprint jump "floated" at 3.3 m/s^2 up and 5 down, the run
-- jump at about 11, against 15.7 and 23.5 asked): below 30 fps the engine runs at most 2 fixed 1/60 s steps a frame
-- (Application m_maxFixedStepsPerFrame 2), so the game runs slow against khy.time: 14 fps = 0.47x, 20 fps = 0.68x. Each
-- frame adds min(frame time, 2/60 s) of game time (the default cap; a game that raises it reads a little short), and
-- the JUMP line's air time, the trace's times and speeds are in it; the line also gives the frame rate over the jump.
-- Spawn guard (BUILD b97e6b78c: player 1 spawned inside the red base and ran into its wall, both jumps 0.00 m long):
-- candidates out of the red gate (14, 22, 30 m), each with open sky over it (a ray down from 40 m lands under 1 m up)
-- and the way with the most room of 16 at knee and chest height: 20 m clear ahead and 14 m behind, else the next one.
-- "JUMPFOLLOW start ..." says where and how much room; "JUMPFOLLOW no open ground" stops the run (no JUMP lines).
-- Before/after: G631 r2 before is KHY_OPTION_SQUAT_SPEED=0, G632 before is KHY_OPTION_FOLLOW_MATCH=0. Run 30 s:
--   KHY_OPTION_PROOF=jumpfollow KHY_OPTION_RIVAL=0
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("proof") == "jumpfollow") then return end

local TRACE = khy.option("jump_trace") == "1"
local AHEAD_M, BEHIND_M = 20, 14 -- clear room the run and the sprint back need (about 13 m out, then 21 m back)
local t0, step, nextFollow, nextOrder = nil, 0, 12, 11.5
local STEP_CAP = 2 / 60 -- s of game time a frame can move at most (2 fixed steps of 1/60 s, the engine default)
local game, lastWall = 0, nil -- game time so far, and the wall clock at the last frame
local base, jump = nil, nil -- base: the clear way (flat); jump: the one being measured
local function say(fmt, ...) print(string.format(fmt, ...)) end
local function flat(v) return Vec(v.x, 0, v.z) end
local function groundAt(p)
  local hit = physics.raycast(Vec(p.x, 40, p.z), Vec(0, -1, 0), 80)
  return hit and hit.pos and hit.pos.y or nil
end
-- metres clear from `at` along `dir` (flat), the nearer of a knee-high and a chest-high ray
local function room(at, dir, upTo)
  local best = upTo
  for _, h in ipairs({ 0.4, 1.3 }) do
    local hit = physics.raycast(at + Vec(0, h, 0), dir, upTo)
    if hit and hit.distance then best = math.min(best, hit.distance) end
  end
  return best
end
local function openGround(me)
  local red = shared.cb.bases and shared.cb.bases.red
  local cands = {}
  if red and red.gate then
    local out = flat(red.gate.out):normalized()
    for _, d in ipairs({ 14, 22, 30 }) do cands[#cands + 1] = flat(red.gate.pos) + out * d end
  end
  cands[#cands + 1] = flat(me.pos())
  for _, c in ipairs(cands) do
    local y = groundAt(c)
    if y and y < 1 then
      local at = Vec(c.x, y, c.z)
      local bestDir, bestRoom = nil, -1
      for i = 0, 15 do
        local r = math.rad(i * 22.5)
        local dir = Vec(math.sin(r), 0, math.cos(r))
        local ahead, behind = room(at, dir, AHEAD_M + 5), room(at, dir * -1, BEHIND_M + 5)
        if ahead >= AHEAD_M and behind >= BEHIND_M and ahead + behind > bestRoom then bestDir, bestRoom = dir, ahead + behind end
      end
      if bestDir then return at, bestDir, bestRoom end
    end
  end
end
local function startJump(kind, t)
  if shared.cb.rubbleGuard then shared.cb.rubbleGuard.jumped() end -- (a script's rise is not a throw: zz_round1212)
  player.jump({ hold = 0.5 })
  jump = { kind = kind, at = t, t = game, frames = 0, wall = t, pressY = player.position().y }
end
-- each frame of a jump: off when the feet are 3 cm over where it was pressed; landed the frame the ground catches the
-- fall (down speed over 1 m/s cut by over 2 m/s), else when, falling seen, the feet go down less than 2 mm for 2 frames
local function followJump(t)
  local p = player.position()
  if not jump.off then
    if p.y > jump.pressY + 0.03 then jump.off, jump.offAt, jump.top, jump.lastY = p, t, p.y, p.y end
  else
    jump.top = math.max(jump.top, p.y)
    local dt = t - (jump.lastT or t)
    local vy = dt > 0 and (p.y - jump.lastY) / dt or 0
    if TRACE and dt > 0 then
      say("JUMPTRACE %s t %.3f y %.3f up %.2f m/s flat %.2f m/s", jump.kind, t, p.y - jump.off.y, vy,
          (flat(p) - flat(jump.lastP or p)):length() / dt)
    end
    -- the ground caught them: falling, the down speed gone by over 2 m/s in one frame
    local caught = jump.fell and jump.vy and jump.vy < -1 and vy - jump.vy > 2 and t - jump.offAt > 0.1
    jump.lastT, jump.lastP, jump.vy = t, p, dt > 0 and vy or jump.vy
    if caught then jump.still = { p = p, t = t } end
    local falling = not caught and p.y < jump.lastY - 0.002
    if falling then jump.fell, jump.still = true, nil
    elseif jump.fell and t - jump.offAt > 0.1 then
      if jump.still then
        local land = jump.still
        local fps = jump.frames / math.max(jump.wallNow - jump.wall, 1e-3)
        say("JUMP at %.2f s (%s): length %.2f m, height %.2f m, %.2f s in the air (game time; %.0f fps%s), landed %+.2f m against the take-off",
            jump.at, jump.kind, (flat(land.p) - flat(jump.off)):length(), jump.top - jump.off.y, land.t - jump.offAt, fps,
            fps < 29 and string.format(", the game ran at %.2fx the wall clock", math.min(1, fps * STEP_CAP)) or "", land.p.y - jump.off.y)
        jump = nil
        return
      end
      jump.still = jump.still or { p = p, t = t }
    end
    jump.lastY = p.y
  end
  if t - jump.t > 3 then
    say("JUMP at %.2f s (%s): no landing 3 s after the press (off the ground %s, feet %.2f m over the press)", jump.at, jump.kind,
        tostring(jump.off ~= nil), p.y - jump.pressY)
    jump = nil
  end
end
-- G692: each buddy's kind, flat metres to you, clip and its rate
local function eachBuddy(me, fn)
  for _, a in ipairs(shared.cb.buddiesOf(me.team) or {}) do
    local at = a.pos and (type(a.pos) == "function" and a.pos() or a.pos)
    if at then fn((a.spec and a.spec.kind) or "?", (flat(at) - flat(me.pos())):length(), a.playing or "-", a.rate or 1) end
  end
end
local sums = {} -- kind -> { n, sum, worst, clips = { name -> frames } }
local function nearestBuddy(me)
  local best = nil
  for _, a in ipairs(shared.cb.buddiesOf(me.team) or {}) do
    local at = a.pos and (type(a.pos) == "function" and a.pos() or a.pos)
    if at then
      local d = (flat(at) - flat(me.pos())):length()
      if not best or d < best then best = d end
    end
  end
  return best
end
hook.Add("Think", "cb.proof.jumpfollow", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.summon and cb.buddiesOf and cb.giveOrder) or cb.inSetup or step < 0 then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  if lastWall then game = game + math.min(math.max(now - lastWall, 0), STEP_CAP) end
  lastWall = now
  if jump then jump.frames = jump.frames + 1; jump.wallNow = t; followJump(game) end
  if step == 0 and t > 0.5 then
    local at, dir, clear = openGround(me)
    if not at then say("JUMPFOLLOW no open ground with %d m clear ahead and %d m behind: no run", AHEAD_M, BEHIND_M); step = -1 return end
    base = dir
    player.teleport(at + Vec(0, 0.05, 0), dir)
    say("JUMPFOLLOW start at %s facing %s, %.1f m clear along that line", tostring(at), tostring(dir), clear)
    say("FOLLOW summon ninja: %s", tostring(cb.summon(me.team, "ninja")))
    say("FOLLOW summon regular: %s", tostring(cb.summon(me.team, "ally"))) -- (G692)
    step = 1
  elseif step == 1 and t > 1.5 then
    player.steer(base); step = 2
  elseif step == 2 and t > 3.3 then
    startJump("run", t); step = 3
  elseif step == 3 and t > 4.6 then
    player.steer(nil); step = 35
  elseif step == 35 and t > 5.5 then
    player.steer(base * -1, { fast = true }); step = 4
  elseif step == 4 and t > 7.3 then
    startJump("sprint", t); step = 5
  elseif step == 5 and t > 8.5 then
    player.steer(nil); step = 6
  elseif step == 6 and t >= 12 and t < 27 then
    -- out and back along the clear line, a leg every 3 s (2.4 s running, 0.6 s stood): out first (from about 8 m behind)
    local leg = math.floor((t - 12) / 3)
    local dir = leg % 2 == 0 and base or base * -1
    if (t - 12) % 3 < 2.4 then player.steer(dir, leg >= 2 and { fast = true } or nil) else player.steer(nil) end
  elseif step == 6 and t >= 27 then
    player.steer(nil); step = 7
    for kind, m in pairs(sums) do
      local parts = {}
      for name, n in pairs(m.clips) do parts[#parts + 1] = string.format("%s %.0f%%", name, 100 * n / m.n) end
      table.sort(parts)
      say("FOLLOWSUM %s sprint legs: mean %.2f m, worst %.2f m over %d frames; clips %s", kind, m.sum / m.n, m.worst, m.n,
          table.concat(parts, ", "))
    end
  end
  -- (G692) the steady part of each sprint leg: legs 2-4, 1.2-2.4 s into the leg
  if step == 6 and t >= 18 and t < 27 and (t - 12) % 3 >= 1.2 and (t - 12) % 3 < 2.4 then
    eachBuddy(me, function(kind, d, clip)
      local m = sums[kind] or { n = 0, sum = 0, worst = 0, clips = {} }
      sums[kind] = m
      m.n, m.sum, m.worst = m.n + 1, m.sum + d, math.max(m.worst, d)
      m.clips[clip] = (m.clips[clip] or 0) + 1
    end)
  end
  -- the follow order once it can be given (BUILD b97e6b78c: still under its chute at 11.5 s, it stood 10 m off till 21 s)
  if step >= 6 and step < 7 and t >= nextOrder then
    nextOrder = nextOrder + 3
    local d = nearestBuddy(me)
    if not d or d > 6 then
      for _, a in ipairs(cb.buddiesOf(me.team)) do cb.giveOrder("p1", a, "follow", me) end
      say("FOLLOW order at t %.1f (buddy %s m away)", t, d and string.format("%.1f", d) or "not down yet")
    end
  end
  if step == 6 and t >= nextFollow and t < 27 then
    nextFollow = nextFollow + 0.5
    local d = nearestBuddy(me)
    local kind = math.floor((t - 12) / 3) >= 2 and "sprint" or "run"
    if d then say("FOLLOW t %.1f buddy %.1f m away (%s)", t, d, kind) else say("FOLLOW t %.1f no buddy (%s)", t, kind) end
    eachBuddy(me, function(k, dd, clip, rate) say("FOLLOWEACH t %.1f %s %.1f m %s x%.2f", t, k, dd, clip, rate) end)
  end
end)
