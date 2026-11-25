-- Made from the node graph "Clock": change the graph, not this text.
local me = nil
local function start1() -- When the game starts
  play.say("The clock is ticking") -- Say
end
timer.Create("graph:clock#3", math.max(0.1, 2), 0, function() -- Every few seconds
  local n4 = play.addScore(1) -- Add points
  play.say(("Ticks: " .. tostring(play.score()))) -- Say
  if (play.score() > 4) then -- If
    play.say("More than four ticks!") -- Say
  else
  end
end)
start1()
