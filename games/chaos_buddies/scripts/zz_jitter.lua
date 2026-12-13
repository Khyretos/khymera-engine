-- zz_jitter.lua: measures the CPU rival's drawn movement frame by frame (Kees 2026-12-09: "the rival jitters in position
-- while moving, you can see it frame by frame"). Every 5 s it prints, for the frames the rival was walking: how fast it
-- moved a frame (mean, spread), the biggest step, how many steps went backward against its walk, and the frame time.
-- Read the line "rival jitter:" in the log. Runs only with KHY_OPTION_JITTER=1 (G745: it ran in every match, also in the
-- play-games copy); off then with tune "jitter.on" = 0.
if not (khy.option and khy.option("jitter") == "1") then return end
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
local on = tune.number("jitter.on", 1, 0, 1, "Measure the rival's jitter", "Prints a line every 5 s while the rival walks (rival jitter: ...).")
if on < 0.5 then return end
shared.cb = shared.cb or {}
local last, lastWalk, lastDt = nil, nil, nil
local dump
local n, sum, sumsq, maxStep, back, dtSum, dtMax, since = 0, 0, 0, 0, 0, 0, 0, 0
hook.Add("Think", "cb.zzjitter", function(dt)
  local r = shared.cb.rival and shared.cb.rival()
  if not (r and r.drawn and r.pos) then last = nil; return end
  local d = r.drawn
  if last and dt and dt > 0 then
    local step = Vec(d.x - last.x, 0, d.z - last.z)
    local len = step:length()
    local walk = Vec(r.pos.x - (lastWalk and lastWalk.x or r.pos.x), 0, r.pos.z - (lastWalk and lastWalk.z or r.pos.z))
    if walk:length() > 1e-4 and len < 2 then -- the walk plan moved this frame: a real walking frame, not a teleport
      n = n + 1
      if khy.option and khy.option('jitterdump') == '1' and n < 400 and n % 3 == 0 then dump = (dump or '') .. string.format('%.3f/%.3f ', len, walk:length()) ; if n % 30 == 0 then print('rival steps drawn/plan: ' .. dump); dump = '' end end
      sum = sum + len / dt
      sumsq = sumsq + (len / dt) * (len / dt)
      maxStep = math.max(maxStep, len)
      if step:dot(walk) < 0 then back = back + 1 end
      dtSum = dtSum + dt
      dtMax = math.max(dtMax, dt)
    end
  end
  last, lastWalk = Vec(d.x, d.y, d.z), Vec(r.pos.x, r.pos.y, r.pos.z)
  since = since + (dt or 0)
  if since >= 5 then
    if n > 20 then
      local mean = sum / n
      local sd = math.sqrt(math.max(0, sumsq / n - mean * mean))
      print(string.format("rival jitter: %d walking frames, speed %.2f m/s +-%.2f, biggest step %.3f m, %d steps backward, frame %.1f ms (worst %.1f)",
        n, mean, sd, maxStep, back, dtSum / n * 1000, dtMax * 1000))
    end
    n, sum, sumsq, maxStep, back, dtSum, dtMax, since = 0, 0, 0, 0, 0, 0, 0, 0
  end
end)
