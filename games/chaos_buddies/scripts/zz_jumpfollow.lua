-- luacheck: read globals cb
-- zz_jumpfollow.lua: KHY_OPTION_PROOF=jumpfollow, the G631 (jump) and G632 (buddy follow) proof run, off otherwise.
-- It stands in for BUILD's unnamed probe that wrote fu2.txt's JUMP and FOLLOW lines, so the before and after runs are
-- the same script in the head. Player 1 on the field, the times after the match starts:
--    2 s   runs ahead (player.steer); 3.8 s a jump held 0.5 s at the run     -> "JUMP at <t> s (run): ..."
--    6 s   sprints ahead;               7.8 s a jump held 0.5 s at the sprint -> "JUMP at <t> s (sprint): ..."
--   10 s   a ninja buddy summoned; 11.5 s told to follow you
--   12-27 s you run a 12 m square (2.4 s a side, then 0.6 s stood still) -> "FOLLOW t <t> buddy <m> m away" every 0.5 s
-- A JUMP line: length = flat metres from take-off to landing, height = the feet's top over the take-off, the seconds in
-- the air; a jump still in the air 3 s after the press says so ("JUMP ... no landing"). Before/after: G631 r2 before is
-- KHY_OPTION_SQUAT_SPEED=0, G632 before is KHY_OPTION_FOLLOW_MATCH=0. Run 30 s:
--   KHY_OPTION_PROOF=jumpfollow KHY_OPTION_RIVAL=0
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("proof") == "jumpfollow") then return end

local t0, step, nextFollow = nil, 0, 12
local base, jump = nil, nil -- base: the way you faced at the start (flat); jump: the one being measured
local function say(fmt, ...) print(string.format(fmt, ...)) end
local function flat(v) return Vec(v.x, 0, v.z) end
local function startJump(kind, t)
  if shared.cb.rubbleGuard then shared.cb.rubbleGuard.jumped() end -- (a script's rise is not a throw: zz_round1212)
  player.jump({ hold = 0.5 })
  jump = { kind = kind, t = t, pressY = player.position().y }
end
-- each frame of a jump: off when the feet are 3 cm over where it was pressed, landed when back within 3 cm after 0.1 s
local function followJump(t)
  local p = player.position()
  if not jump.off then
    if p.y > jump.pressY + 0.03 then jump.off, jump.offAt, jump.top = p, t, p.y end
  else
    jump.top = math.max(jump.top, p.y)
    if t - jump.offAt > 0.1 and p.y < jump.off.y + 0.03 then
      say("JUMP at %.2f s (%s): length %.2f m, height %.2f m, %.2f s in the air", jump.t, jump.kind, (flat(p) - flat(jump.off)):length(),
          jump.top - jump.off.y, t - jump.offAt)
      jump = nil
      return
    end
  end
  if t - jump.t > 3 then
    say("JUMP at %.2f s (%s): no landing 3 s after the press (off the ground %s, feet %.2f m over the press)", jump.t, jump.kind,
        tostring(jump.off ~= nil), p.y - jump.pressY)
    jump = nil
  end
end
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
  if not (me and me.playing() and cb.summon and cb.buddiesOf and cb.giveOrder) or cb.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  if not base then base = flat(me.facing()):normalized() end
  if jump then followJump(t) end
  if step == 0 and t > 2 then
    player.steer(base); step = 1
  elseif step == 1 and t > 3.8 then
    startJump("run", t); step = 2
  elseif step == 2 and t > 6 then
    player.steer(base, { fast = true }); step = 3
  elseif step == 3 and t > 7.8 then
    startJump("sprint", t); step = 4
  elseif step == 4 and t > 9.5 then
    player.steer(nil); step = 5
  elseif step == 5 and t > 10 then
    say("FOLLOW summon ninja: %s", tostring(cb.summon(me.team, "ninja"))); step = 6
  elseif step == 6 and t > 11.5 then
    for _, a in ipairs(cb.buddiesOf(me.team)) do cb.giveOrder("p1", a, "follow", me) end
    step = 7
  elseif step == 7 and t >= 12 and t < 27 then
    -- the square: a side every 3 s (2.4 s running, 0.6 s stood), each a quarter turn left of the last
    local k = math.floor((t - 12) / 3)
    local r = math.rad(90 * k)
    local dir = Vec(base.x * math.cos(r) + base.z * math.sin(r), 0, base.z * math.cos(r) - base.x * math.sin(r))
    if (t - 12) % 3 < 2.4 then player.steer(dir) else player.steer(nil) end
  elseif step == 7 and t >= 27 then
    player.steer(nil); step = 8
  end
  if step >= 7 and t >= nextFollow and t < 27 then
    nextFollow = nextFollow + 0.5
    local d = nearestBuddy(me)
    if d then say("FOLLOW t %.1f buddy %.1f m away", t, d) else say("FOLLOW t %.1f no buddy", t) end
  end
end)
