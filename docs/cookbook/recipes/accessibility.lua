-- accessibility.lua: a game that respects what the player turned on in
-- Settings (LANGUAGE AND ACCESSIBILITY). An alarm lamp flashes, unless the
-- player asked for less motion: then it glows. Two keys lie on the floor
-- in colours that stay apart for every kind of colour blindness, brighter
-- and bigger with high contrast. Pick one up and a screen reader says so.
-- Change a setting while it runs and the level follows. (docs/cookbook/systems.md)

-- Pairs that stay apart: red and green look alike to most colour-blind
-- players, so those two are only used when the filter is off.
local PAIRS = {
  off = { Vec(0.85, 0.1, 0.1), Vec(0.1, 0.7, 0.15), "red", "green" },
  protanopia = { Vec(0.1, 0.35, 0.9), Vec(0.95, 0.6, 0.05), "blue", "orange" },
  deuteranopia = { Vec(0.1, 0.35, 0.9), Vec(0.95, 0.6, 0.05), "blue", "orange" },
  tritanopia = { Vec(0.85, 0.1, 0.1), Vec(0.1, 0.75, 0.75), "red", "teal" },
}

local lamp = light.point { pos = Vec(0, 3, -8), color = Vec(1, 0.15, 0.1), intensity = 6, range = 10 }
physics.box { pos = Vec(0, 3.2, -8.3), size = Vec(0.4, 0.4, 0.4), color = Vec(0.3, 0.3, 0.3), static = true }

local keys, setup, t = {}, "", 0
local function placeKeys()
  local mode, bold = accessibility.colorBlind(), accessibility.highContrast()
  local pair = PAIRS[mode] or PAIRS.off
  for _, k in ipairs(keys) do
    if k.body then physics.remove(k.body) end
  end
  local size = bold and Vec(0.7, 0.2, 0.35) or Vec(0.45, 0.12, 0.22)
  local color = function(c) return bold and Vec(math.min(1, c.x * 1.3), math.min(1, c.y * 1.3), math.min(1, c.z * 1.3)) or c end
  keys = {
    { name = pair[3], at = Vec(-3, 0, -4), taken = keys[1] and keys[1].taken },
    { name = pair[4], at = Vec(3, 0, -4), taken = keys[2] and keys[2].taken },
  }
  for i, k in ipairs(keys) do
    if not k.taken then
      k.body = physics.box { pos = k.at + Vec(0, size.y / 2, 0), size = size, color = color(pair[i]), static = true }
    end
  end
end

hook.Add("Think", "accessibility.follow", function(dt)
  -- What the player asked for, read every frame: Settings can change it any time.
  local now = string.format("reduce motion %s, high contrast %s, colour filter %s, screen reader %s",
    accessibility.reduceMotion() and "on" or "off", accessibility.highContrast() and "on" or "off",
    accessibility.colorBlind(), accessibility.screenReader() and "on" or "off")
  if now ~= setup then
    setup = now
    print("Settings: " .. now)
    placeKeys()
  end

  -- Flashing can hurt: with less motion the lamp glows instead.
  t = t + dt
  if accessibility.reduceMotion() then
    light.set(lamp, { intensity = 3 })
  else
    light.set(lamp, { intensity = math.floor(t * 4) % 2 == 0 and 6 or 0 })   -- four flashes a second
  end

  local p = player.position()
  for _, k in ipairs(keys) do
    if not k.taken and Vec(p.x - k.at.x, 0, p.z - k.at.z):length() < 1.2 then
      k.taken = true
      physics.remove(k.body)
      k.body = nil
      local said = accessibility.announce("You have the " .. k.name .. " key")
      print("You have the " .. k.name .. " key" .. (said and " (said aloud)" or ""))
    end
  end
end)
