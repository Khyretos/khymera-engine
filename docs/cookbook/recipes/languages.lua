-- languages.lua: every word in the player's language. Press L to go
-- through the languages the game has: the captions, the menus and the
-- numbers all change, and Arabic and Hebrew are written right to left.
-- Captions are on in the settings by default (LANGUAGE AND ACCESSIBILITY).
-- (docs/cookbook/world.md)

local codes = {}
for _, l in ipairs(loc.languages()) do codes[#codes + 1] = l.code end
table.sort(codes)
local index = 1
for i, code in ipairs(codes) do
  if code == loc.language() then index = i end
end

-- English text is its own key: "Paused" is the engine's word for the pause
-- menu, so every language that has a menu has it.
local function show()
  local name = loc.language()
  for _, l in ipairs(loc.languages()) do
    if l.code == loc.language() then name = l.name end
  end
  subtitles.clear()
  subtitles.say("Settings", { speaker = name, duration = 4 })
  subtitles.say("Volume", { kind = "sound", duration = 4 })         -- a sound caption, in brackets
  print(string.format("%s (%s%s): %s, %s, %s", name, loc.language(), loc.rtl() and ", right to left" or "",
    loc.tr("Play"), loc.tr("Paused"), loc.number(1234567.891, 2)))
end

input.define("languages.next", "Next language", "L")
hook.Add("Think", "languages.next", function()
  if not input.pressed("languages.next") then return end
  index = index % #codes + 1
  loc.set(codes[index])
  show()
end)

print(#codes .. " languages: " .. table.concat(codes, ", ") .. (subtitles.enabled() and "" or " (captions are off in Settings)"))
show()
