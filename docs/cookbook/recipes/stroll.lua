-- stroll.lua: a little scene on a timeline. A man walks to a lamp post,
-- the lamp warms up as he arrives, he reaches up to it, and he walks back;
-- it loops.
-- Keyframe tracks give the values (a key's ease shapes the stretch that
-- starts at it), the timeline's clips start his animations, and its events
-- say what happens when. T pauses and plays.
-- (docs/cookbook/world.md)

local model = models.load("assets/animations/UAL1_Standard.fbx")
local man = models.spawn(model, { pos = Vec(-6, 0, 2) })
-- The file names its clips "Armature|Walk_Loop": find each by its last part.
local clips = {}
for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
physics.box { pos = Vec(0, 1.5, 2), size = Vec(0.15, 3, 0.15), color = Vec(0.2, 0.2, 0.22), static = true }
local lamp = light.point { pos = Vec(0, 3.1, 2), color = Vec(1, 0.5, 0.2), intensity = 0, range = 8 }

local stroll = timeline.create {
  duration = 12, wrap = "loop",
  tracks = {
    { target = "man", property = "position", kind = "vec3", keys = {
        { t = 0, v = Vec(-6, 0, 2), ease = "inout" }, { t = 4, v = Vec(-1, 0, 2) },
        { t = 7, v = Vec(-1, 0, 2), ease = "inout" }, { t = 11, v = Vec(-6, 0, 2) } } },
    { target = "man", property = "yaw", keys = {   -- degrees; the model faces -Z at 0, so -90 faces +X (the lamp)
        { t = 0, v = -90 }, { t = 7, v = -90, ease = "smooth" }, { t = 7.6, v = 90 },
        { t = 11.4, v = 90, ease = "smooth" }, { t = 12, v = 270 } } },
    { target = "lamp", property = "intensity", keys = {
        { t = 0, v = 0 }, { t = 3.5, v = 0, ease = "smooth" }, { t = 5, v = 3 }, { t = 9, v = 3, ease = "smooth" }, { t = 11, v = 0 } } },
  },
  clips = {
    { target = "man", clip = "Walk_Loop", start = 0, ["end"] = 4, loop = true },
    { target = "man", clip = "Idle_Loop", start = 4, ["end"] = 7, loop = true },
    { target = "man", clip = "Walk_Loop", start = 7, ["end"] = 11, loop = true },
    { target = "man", clip = "Idle_Loop", start = 11, ["end"] = 12, loop = true },
  },
  events = { { t = 4, name = "arrived" }, { t = 5, name = "lamp_on" }, { t = 11, name = "home" } },
}

-- The tracks' values, as the timeline plays: where the man is and which way he faces.
local pos, yaw = Vec(-6, 0, 2), -90
timeline.bind(stroll, "man", function(property, value)
  if property == "position" then pos = value else yaw = value end
  models.move(man, pos, yaw)
end)
timeline.bind(stroll, "lamp", "intensity", function(_, value) light.set(lamp, { intensity = value }) end)

hook.Add("TimelineClip", "stroll.clips", function(e)
  if e.target == "man" and e.kind ~= "stop" then models.play(man, clips[e.clip] or e.clip, e.loop) end
end)
hook.Add("TimelineEvent", "stroll.events", function(e)
  if e.name == "arrived" then
    print("He reached the lamp")
  elseif e.name == "lamp_on" then
    if clips.Interact then models.play(man, clips.Interact, false) end -- a reach for the lamp, once
    print("The lamp is on")
  elseif e.name == "home" then
    print("Home again, " .. timeline.loops(e.timeline) + 1 .. " time(s)")
  end
end)

timeline.play(stroll)

input.define("stroll.pause", "Pause the stroll", "T")
hook.Add("Think", "stroll.pause", function()
  if not input.pressed("stroll.pause") then return end
  if timeline.playing(stroll) then timeline.pause(stroll) else timeline.resume(stroll) end
  print(string.format("Stroll %s at %.1f s", timeline.playing(stroll) and "playing" or "paused", timeline.time(stroll)))
end)
