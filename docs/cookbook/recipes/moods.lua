-- moods.lua: the whole look of the level in one word. A mood sets the sky,
-- the sun, fog, colour grading and ambient sound together; press N to go
-- through every mood the game has. (docs/cookbook/world.md)

local names = mood.list()
local index = 1
for i, name in ipairs(names) do
  if name == mood.current() then index = i end
end
print(#names .. " moods: " .. table.concat(names, ", "))

input.define("moods.next", "Next mood", "N")

hook.Add("Think", "moods.next", function()
  if not input.pressed("moods.next") then return end
  index = index % #names + 1
  local ok, why = mood.set(names[index])
  print(ok and ("Mood: " .. names[index]) or ("Can't use " .. names[index] .. ": " .. tostring(why)))
end)
