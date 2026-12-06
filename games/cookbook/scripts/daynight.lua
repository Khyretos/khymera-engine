-- daynight.lua: clouds and a day/night cycle for the Cookbook recipes (G247). The day starts at 10:00 and a whole day takes
-- 20 real minutes. Change START_HOUR or DAY_SECONDS here, or delete this file for the plain sky.
local START_HOUR = 10
local DAY_SECONDS = 1200
if clock and clock.start then
  clock.start { hour = START_HOUR, dayLength = DAY_SECONDS, moon = 0.5 }
  if clock.moonLight then clock.moonLight(0.7) end
  if clock.moonSky then clock.moonSky(0.8) end
end
if sky and sky.life then
  sky.life { cloudVolume = 1, cloudLight = 1, cloudShadows = 0.4, cloudGlow = 1.3, cloudMotion = 1 }
end
