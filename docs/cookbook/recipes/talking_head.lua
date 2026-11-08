-- talking_head.lua: a character who talks to you. Her mouth follows the
-- words (lip sync from the text, no audio needed), her face changes with
-- what she says, she blinks by herself, and a caption shows the line.
-- Press F to hear the next line. (docs/cookbook/world.md)

-- A VRoid sample avatar that ships with the engine (CC0): its face has
-- blend shapes for expressions, blinking and the vowels.
local model = models.load("assets/anime/HairSample_Female.vrm")
local mira = models.spawn(model, { pos = Vec(0, 0, -3), yaw = 180 })
print("Her face can do: " .. table.concat(face.expressions(mira), ", "))

local lines = {
  { "Hello! I'm Mira. Welcome to the village.", "happy" },
  { "The bridge washed away in the storm last night.", "sad" },
  { "Wait, you came over the mountain? Alone?", "surprised" },
  { "Then you're braver than the guards. Come in, come in!", "happy" },
}
local line = 1

local function say()
  local text, mood = lines[line][1], lines[line][2]
  -- About 14 characters a second, as people speak.
  local seconds = math.max(1.5, #text / 14)
  face.expression(mira, mood, 0.8)
  face.say(mira, text, seconds)
  subtitles.say(text, { speaker = "Mira", duration = seconds + 1 })
  timer.Create("mira.calm", seconds + 0.5, 1, function() face.expression(mira, "neutral") end)
  print("Mira (" .. mood .. "): " .. text)
  line = line % #lines + 1
end

input.define("mira.talk", "Talk to Mira", "F")
hook.Add("Think", "mira.talk", function()
  if input.pressed("mira.talk") then say() end
end)

timer.Simple(1, say)
