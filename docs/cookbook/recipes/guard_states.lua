-- guard_states.lua: the patrol guard grown into a state machine. It
-- patrols, chases you when you come close, searches where it lost you,
-- then goes back to its round, and a "stun" interrupts whatever it was
-- doing and resumes it afterwards. (docs/cookbook/moving.md, docs/STATE_MACHINES.md)

local WAYPOINTS = { Vec(-3, 0, -1), Vec(3, 0, -1), Vec(3, 0, 3), Vec(-3, 0, 3) }
local SEE, LOSE = 4, 7          -- metres: starts chasing inside SEE, gives up beyond LOSE

local guard = physics.box { pos = WAYPOINTS[1] + Vec(0, 0.5, 0), size = Vec(0.6, 1, 0.6), density = 400,
                            friction = 0, color = Vec(0.8, 0.25, 0.25) }
local target, lastSeen = 2, nil

local function walkTo(goal, speed)
  local at, v = physics.position(guard), physics.velocity(guard)
  local to = Vec(goal.x - at.x, 0, goal.z - at.z)
  if to:length() < 0.15 then
    physics.setVelocity(guard, Vec(0, v.y, 0))
    return true                 -- arrived
  end
  local step = to:normalized() * speed
  physics.setVelocity(guard, Vec(step.x, v.y, step.z))
  return false
end

local function distanceToPlayer()
  local me, at = player.position(), physics.position(guard)
  return Vec(me.x - at.x, 0, me.z - at.z):length()
end

-- Named conditions: any transition's `when` can use them.
fsm.condition("playerNear", function() return distanceToPlayer() < SEE end)
fsm.condition("playerGone", function() return distanceToPlayer() > LOSE end)

fsm.define("guard", {
  states = {
    { name = "Patrol", history = "shallow",          -- after a stun: back to Walk or Wait, as it was
      always = { { to = "Chase", when = "playerNear" } },
      states = {
        { name = "Walk", update = function(m, dt)
            if walkTo(WAYPOINTS[target], 2.5) then fsm.send(m, "arrived") end
          end, on = { arrived = "Wait" } },
        { name = "Wait", after = 1, go = "Walk",
          exit = function() target = target % #WAYPOINTS + 1 end } } },
    { name = "Chase",
      update = function(m, dt) walkTo(player.position(), 4); lastSeen = player.position() end,
      always = { { to = "Search", when = "playerGone" } } },
    { name = "Search", after = 3, go = "Patrol",       -- 3 s looking around where it lost you
      update = function(m, dt) if lastSeen then walkTo(lastSeen, 1.5) end end,
      always = { { to = "Chase", when = "playerNear" } } },
    { name = "Stunned", enter = function() physics.setVelocity(guard, Vec(0, 4, 0)) end,
      always = { { pop = true, after = 1.5 } } } },  -- 1.5 s later: back to where it was
  -- From anywhere: "stun" pushes Stunned (remembering Patrol.Walk, Chase, ...).
  transitions = { { from = "*", event = "stun", push = "Stunned" } },
})

-- The machine checks its conditions as soon as it starts, and those read player.*,
-- which the game's own C++ adds after the scripts have loaded. So it starts in Init
-- (once the game runs), or at once when this script is reloaded during play.
local brain                         -- steps by itself every frame once made
local function start() brain = fsm.create("guard") end
if player then start() else hook.Add("Init", "guard.start", start) end

hook.Add("StateChanged", "guard.say", function(e)
  if e.machine == brain then print("guard: " .. e.from .. " -> " .. e.state) end
end)

-- Something hit it hard: stunned, then it carries on.
hook.Add("Contact", "guard.stun", function(c)
  if brain and (c.a == guard or c.b == guard) and (c.speed or 0) > 6 then fsm.send(brain, "stun") end
end)
