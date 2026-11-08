-- settings_menu.lua: your game's own rows in the shared Settings menu. Three
-- settings (on/off, a slider, a choice) on the Game tab, saved with the
-- player's other settings; the lamp follows them while you change them.
-- O opens the menu on that tab. (docs/cookbook/input.md, docs/GAME_SHELL.md)

settings.add {
  key = "lamp.on", kind = "toggle", default = true,
  label = "Lamp", hint = "The lamp above the pillar.",
}
settings.add {
  key = "lamp.brightness", kind = "slider", min = 0.25, max = 3, step = 0.25, default = 1.5, format = "%.2fx",
  label = "Lamp brightness", hint = "How bright the lamp is.",
}
settings.add {
  key = "lamp.colour", kind = "choice", default = "warm",
  options = { "Warm", "Cold", "Green" }, values = { "warm", "cold", "green" },
  label = "Lamp colour", hint = "The lamp's colour.",
}

input.define("lamp_settings", "Lamp settings", "O")

local colours = { warm = Vec(1, 0.8, 0.55), cold = Vec(0.6, 0.8, 1), green = Vec(0.4, 1, 0.5) }

physics.box { pos = Vec(0, 1.5, 6), size = Vec(0.6, 3, 0.6), color = Vec(0.9, 0.9, 0.9), static = true }
local lamp = light.point { pos = Vec(0, 4.5, 6), color = colours.warm, intensity = 1.5, range = 9 }

-- The lamp as the settings say. settings.get gives true/false, a number or the choice's value.
local function follow()
  if not lamp then return end
  light.set(lamp, {
    on = settings.get("lamp.on"),
    intensity = settings.get("lamp.brightness"),
    color = colours[settings.get("lamp.colour")],
  })
end
follow()

-- Every change in the menu, the game's or the engine's, as the player makes it.
hook.Add("Settings", "lamp.follow", function(key)
  if key == "" or key:sub(1, 5) == "lamp." then follow() end
end)

hook.Add("Think", "lamp.menu", function()
  if input.pressed("lamp_settings") then settings.open("Game") end
end)

-- The engine's settings read the same way, by the key settings.json uses.
kke.log("quality " .. settings.get("graphics.quality") .. ", upscaler " .. settings.get("graphics.upscaler"))
