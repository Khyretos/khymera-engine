-- daynight.lua: clouds and a day-night cycle for the starter game (G247).
-- The clock starts at nine in the morning; a whole day takes 10 real minutes. The sun and moon
-- move and the light goes from dawn through dusk to a moonlit night (docs/MOODS.md "Time of day").
-- Change START_HOUR or DAY_SECONDS, or delete this file to keep the plain "playful" mood.

local START_HOUR = 9
local DAY_SECONDS = 600

if clock and clock.start then
  clock.start { hour = START_HOUR, dayLength = DAY_SECONDS }
  -- a moon that lights the night without turning it into day
  if clock.moonLight then clock.moonLight(0.6) end
  if clock.moonSky then clock.moonSky(0.7) end
end

-- clouds: real volumetric ones with light, shadows and an orange glow at sunset
if sky and sky.life then
  sky.life { cloudVolume = 1, cloudLight = 1, cloudShadows = 1, cloudGlow = 1, cloudMotion = 1 }
end
