-- window.lua: the game's window. Lists the monitors there are; P switches
-- fullscreen on and off, and O moves the game to the next monitor. A
-- Settings menu does the same with the same three calls.
-- (docs/cookbook/systems.md)

local monitors = window.displays()
for i, d in ipairs(monitors) do
  local hz = d.refresh > 0 and string.format(" at %d Hz", d.refresh) or ""   -- 0: the system doesn't say
  print(string.format("Monitor %d: %s, %dx%d%s%s", i, d.name, d.width, d.height, hz, d.primary and " (primary)" or ""))
end
print(string.format("On monitor %d, %s", window.display(), window.fullscreen() and "fullscreen" or "in a window"))

input.define("window.full", "Fullscreen", "P")
input.define("window.next", "Next monitor", "O")
hook.Add("Think", "window.keys", function()
  if input.pressed("window.full") then
    -- The answer is what the system did: a desktop with no window manager
    -- may keep the game in a window.
    local on = window.fullscreen(not window.fullscreen())
    print(on and "Fullscreen" or "In a window")
  end
  if input.pressed("window.next") then
    local n = window.display(window.display() % #window.displays() + 1)
    print("On monitor " .. n)
  end
end)
