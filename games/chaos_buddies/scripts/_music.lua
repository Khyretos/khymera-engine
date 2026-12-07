-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- _music.lua: music and ambience (Kees, voice note 3 Dec, C4). One track per mood, crossfaded (audio.music):
--   lobby   no music, the room's own sounds
--   match   from the walk-out (data/music.json "match")
--   tense   a base within tense_pct of losing, or the last tense_s of a timed match ("tense")
--   over    the win screen: the track fades down to over_volume
-- Ambience: data/music.json "ambience" library events loop under the meadow birds (scenery.lua plays ambience.meadow_day).
-- KHY_OPTION_MUSIC=0 turns the music off (tests, films).
local data = shared.cb.file("music") or {}
shared.cb = shared.cb or {}
if not (audio and audio.music and audio.sound) then return end

-- each track is a sound-library event ("event:music.cb_match"): the PC's library and an installed game's cooked copy
local function load(entry)
  if not (entry and entry.sound) then return nil, "not set" end
  local ok, id, why = pcall(audio.sound, entry.sound)
  if ok and id then return id end
  return nil, tostring(ok and why or id)
end

local tracks, missing = {}, nil
for mood, t in pairs(data.tracks or {}) do
  local id, why = load(t)
  if id then tracks[mood] = { id = id, volume = t.volume or 0.35 }
  else missing = missing or (mood .. ": " .. tostring(t.sound) .. " (" .. why .. ")") end
end
local off = khy.option("music") == "0"
local found, wanted = 0, 0
for mood in pairs(data.tracks or {}) do
  wanted = wanted + 1
  if tracks[mood] then found = found + 1 end
end
print(string.format("music: %d of %d tracks found%s%s", found, wanted,
  off and " (KHY_OPTION_MUSIC=0: off)" or "", missing and ("; first missing " .. missing) or ""))

-- ambience loops, started once per match load
hook.Add("Init", "cb.music.ambience", function()
  for _, a in ipairs(data.ambience or {}) do
    if a.event and audio.event then pcall(audio.event, a.event, { loop = true, volume = a.volume or 0.3, category = "ambience" }) end
  end
end)

if off then return end
-- the win screen turns the music bus down; a new match (every script loads again) brings it back
if audio.bus then audio.bus("music", 1, 0) end
local FADE = data.fade_s or 2.5
local TENSE_PCT = (data.tense_pct or 15) / 100
local TENSE_S = data.tense_s or 60
local setup = shared.cb.setup or {}
local WIN = (tonumber(khy.option("win_pct")) or setup.win_pct or 90) / 100

local function mood()
  if cblobby and cblobby.isOpen and cblobby.isOpen() then return "lobby" end
  if shared.cb.over then return "over" end
  for _, d in pairs(shared.cb.demolished or {}) do
    if d >= WIN - TENSE_PCT then return "tense" end
  end
  local left = shared.cb.timeLeft and shared.cb.timeLeft()
  if left and left <= TENSE_S then return "tense" end
  return "match"
end

local now, playing = nil, nil
timer.Create("cb.music", 0.5, 0, function()
  local m = mood()
  if m == now then return end
  now = m
  if m == "lobby" then
    audio.music(nil, { fade = FADE }); playing = nil
  elseif m == "over" then
    if playing and audio.bus then audio.bus("music", (data.over_volume or 0.12) / playing.volume, FADE) end
  else
    local t = tracks[m] or tracks.match
    if t and t ~= playing then
      audio.music(t.id, { fade = FADE, volume = t.volume }); playing = t
      print("music: " .. m)
    end
  end
end)
