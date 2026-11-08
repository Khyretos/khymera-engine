-- villagers.lua: people with minds of their own. Six villagers wander,
-- rest when they're tired and notice you; shout (H) and they turn to see
-- what the noise was; press J and the nearest one follows you until you
-- press J again. Nothing here says where to walk: each mind decides
-- itself, from what it sees, hears and needs. (docs/cookbook/ai.md)

local ok, info = nav.build { radius = 0.35 }
if not ok then print("No navmesh: " .. tostring(info)) return end

local model = models.load("assets/animations/UAL1_Standard.fbx")
local clips = {}
for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end

local villagers = {}
for i = 1, 6 do
  local a = i / 6 * math.pi * 2
  local at = Vec(math.cos(a) * 8, 0, math.sin(a) * 8)
  local v = models.spawn(model, { pos = at, yaw = math.random(0, 359) })
  ai.add(v, "farmer")
  ai.anims(v, { idle = clips.Idle_Loop, walk = clips.Walk_Loop, run = clips.Jog_Fwd_Loop })
  ai.setMood(v, "curiosity", 0.3 + i * 0.1)   -- some are nosier than others
  villagers[#villagers + 1] = v
end
print(#villagers .. " villagers")

-- The player is someone the minds see but don't steer.
local YOU = 1000001
hook.Add("Think", "villagers.you", function()
  ai.actor(YOU, player.position(), "farmer")
end)

-- What they decide, as they decide it.
hook.Add("StartsDoing", "villagers.say", function(e)
  print(string.format("Villager %d: %s", e.who, e.action))
end)
hook.Add("Heard", "villagers.heard", function(e)
  print(string.format("Villager %d heard something", e.who))
end)

input.define("villagers.shout", "Shout", "H")
input.define("villagers.follow", "Ask someone to follow", "J")
local follower
hook.Add("Think", "villagers.keys", function()
  if input.pressed("villagers.shout") then
    ai.noise(player.position(), 25, YOU)   -- as loud as a bark: heard about 25 m away
  end
  if input.pressed("villagers.follow") then
    if follower then
      ai.free(follower)
      print("Villager " .. follower .. " goes back to their day")
      follower = nil
    else
      local best, bestD = nil, math.huge
      for _, v in ipairs(villagers) do
        local d = (models.position(v) - player.position()):length()
        if d < bestD then best, bestD = v, d end
      end
      follower = best
      ai.follow(follower, YOU, 2)
      print("Villager " .. follower .. " follows you")
    end
  end
end)
