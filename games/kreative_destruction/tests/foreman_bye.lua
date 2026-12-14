-- foreman_bye.lua (test): the foreman's goodbye when the tutorial is done (foreman.lua; Kees 2026-12-06 13:04: "Hey,
-- come over here, please" ... "you're on your own" ... walks to his truck, gets in, "wisdom is not for sale", drives off,
-- never seen again). --frames 700, KHY_OPTION_INTRO=off. The waits are shortened here (the game's are in the editor,
-- Game settings > foremanBye). TEST lines: seated at the start; each step of the goodbye; gone and saved at the end.
local f = 0
local S = shared.state
local FM = shared.foreman
local F = FM.farewell
F.byeFor, F.standFor, F.lastFor, F.walk = 1.5, 1.0, 1.5, 2.5
F.drive.seconds = 5
local was
local function say(what) print(("TEST f%d %s: step %s, foreman there %s, truck %s, gone %s"):format(f, what, tostring((FM.bye())),
  tostring((FM.man())), tostring(select(2, FM.ute())), tostring(S.foremanGone == true))) end
hook.Add("Think", "zz_bye", function()
  f = f + 1
  local sp = FM.spot
  if f == 10 then
    say("start (tutorial running)")
    local u = FM.ute()
    -- a camera outside the base that sees its door and the truck
    local mid = u and (sp + u) * 0.5 or sp
    camera.hold(mid + Vec(9, 6, 9), mid + Vec(0, 1, 0), { blend = 0 })
  end
  if f == 12 then S.tutorial = #FM.steps + 3 end
  if f == 20 then say("tutorial done") end
  -- (G767, 5d4b9a34d: put at his spot + (1.2, 0.5, 0.6) he stood half inside the foreman, and the spawn guard failed
  -- the run, exit 3. He is put where you stand to talk to him (shared.foreman.front, 1.6 m in front of him), or else
  -- the first spot 1.6-2.6 m round him with floor under it and 0.45 m clear round it at knee, chest and head height,
  -- and faces him. All of these are within the 3.2 m he calls you from.)
  if f == 40 then
    local function clear(c)
      local down = physics.raycast(c + Vec(0, 1.0, 0), Vec(0, -1, 0), 1.6)
      if not down then return nil end
      local at = Vec(c.x, (down.pos or c).y, c.z)
      for _, hh in ipairs({ 0.4, 1.0, 1.7 }) do
        for _, dir in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }) do
          if physics.raycast(at + Vec(0, hh, 0), dir, 0.45) then return nil end
        end
      end
      return at
    end
    local at = FM.front and clear(FM.front)
    local how = at and "in front of him"
    if not at then
      for _, r in ipairs({ 1.6, 2.0, 2.6 }) do
        for k = 0, 7 do
          local a = k * math.pi / 4
          at = clear(sp + Vec(math.sin(a) * r, 0, math.cos(a) * r))
          if at then how = ("%.1f m from him, %d deg round"):format(r, k * 45); break end
        end
        if at then break end
      end
    end
    if not at then at, how = sp + Vec(2.0, 0, 0), "no clear spot found, 2 m along x" end
    local look = Vec(sp.x - at.x, 0, sp.z - at.z)
    print(("TEST player put %s at %s"):format(how, tostring(at)))
    player.teleport(at, look:length() > 0.01 and look:normalized() or Vec(0, 0, -1))
  end
  local step = FM.bye()
  if step ~= was then was = step; say("now") end
end)
