-- daynight.lua: day and night for Goblin Horde (G251). The defence starts at five in the evening; a whole
-- day takes 8 real minutes, so the horde comes in at dusk and the later waves fight by moonlight.
-- Change START_HOUR or DAY_SECONDS here, or delete this file to keep the plain sunset.
local START_HOUR = 17
local DAY_SECONDS = 480
if clock and clock.start then
  clock.start { hour = START_HOUR, dayLength = DAY_SECONDS, moon = 0.5 }
  if clock.moonLight then clock.moonLight(0.7) end
  if clock.moonSky then clock.moonSky(0.8) end
end
if sky and sky.life then
  sky.life { cloudVolume = 1, cloudLight = 1, cloudShadows = 0.4, cloudGlow = 1.3, cloudMotion = 1 }
end
