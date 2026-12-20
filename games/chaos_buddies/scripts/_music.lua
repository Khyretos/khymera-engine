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

-- (G376: decoding both tracks here was ~180 ms of every start, PC n109) the tracks decode on the audio worker
-- (audio.preload) while the match starts; each is fetched (audio.sound, decoded by then) the first time its mood
-- plays. No worker (a capture run): decoded here as before. KHY_OPTION_MUSIC_PRELOAD=0: decoded here (the before).
local tracks, missing, later = {}, nil, {}
local background = audio.preload and khy.option("music_preload") ~= "0"
for mood, t in pairs(data.tracks or {}) do
  local started = false
  if background and t.sound then
    local ok, yes = pcall(audio.preload, t.sound)
    started = ok and yes == true
  end
  if started then
    later[mood] = t
    tracks[mood] = { volume = t.volume or 0.35 } -- (its id comes on first use: trackId)
  else
    local id, why = load(t)
    if id then tracks[mood] = { id = id, volume = t.volume or 0.35 }
    else missing = missing or (mood .. ": " .. tostring(t.sound) .. " (" .. why .. ")") end
  end
end
-- the track's sound id, fetched once (decoded on the worker by now; if not, audio.sound decodes it now)
local function trackId(mood)
  local t = tracks[mood]
  if t and not t.id and later[mood] then
    local id, why = load(later[mood])
    later[mood] = nil
    if id then t.id = id
    else tracks[mood] = nil; print("music: " .. mood .. " missing: " .. tostring(why)) end
  end
  return tracks[mood] and tracks[mood].id
end
local off = khy.option("music") == "0"
local found, wanted = 0, 0
for mood in pairs(data.tracks or {}) do
  wanted = wanted + 1
  if tracks[mood] then found = found + 1 end
end
print(string.format("music: %d of %d tracks found%s%s", found, wanted,
  off and " (KHY_OPTION_MUSIC=0: off)" or "", missing and ("; first missing " .. missing) or ""))

-- G983 (BUILD 20392d736: "scenery: ambience not found (nil)" on every start): a library event the PC's sound library
-- has no recording for gave nil and the loop stayed silent. Now the engine's own CC0 loop of the same name plays
-- instead (assets/ambience/<name>.flac, .wav or .mp3, as a mood's ambience does), or the entry's "file" when music.json names one.
-- Returns the voice (or nil) and how: "library", "engine file <path>", or "not found (<why>)".
local function playAmbience(event, opts, file)
  local why
  if audio.event then
    local ok, voice, err = pcall(audio.event, event, opts)
    if ok and voice then return voice, "library" end
    why = ok and err or voice
  end
  local tries = {}
  if file then
    tries[1] = file
  else
    local base = "assets/ambience/" .. (tostring(event):gsub("^ambience%.", ""))
    for _, ext in ipairs({ "flac", "wav", "mp3" }) do tries[#tries + 1] = base .. "." .. ext end
  end
  if audio.play then
    for _, path in ipairs(tries) do
      local ok, voice = pcall(audio.play, path, opts)
      if ok and voice then return voice, "engine file " .. path end
    end
  end
  return nil, "not found (" .. tostring(why) .. "; no " .. table.concat(tries, ", ") .. ")"
end
shared.cb.ambience = playAmbience -- scenery.lua's meadow loop too

-- ambience loops, started once per match load
hook.Add("Init", "cb.music.ambience", function()
  for _, a in ipairs(data.ambience or {}) do
    if a.event then
      local _, how = playAmbience(a.event, { loop = true, volume = a.volume or 0.3, category = "ambience" }, a.file)
      print("music: ambience " .. a.event .. " " .. how)
    end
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

local now, playing, said, saidMissing = nil, nil, nil, false
timer.Create("cb.music", 0.5, 0, function()
  local m = mood()
  if m == now then return end
  -- (Kees 15 Dec 21:35: "the music is not playing ... in the game": every change of mood says what it found; a mood
  -- whose track is missing is tried again next tick instead of being taken as playing)
  if m ~= said then said = m; print(string.format("music: mood %s (was %s); tracks %s", m, tostring(now), (function()
    local t = {}
    for k, v in pairs(tracks) do t[#t + 1] = k .. (v.id and "=ready" or "=decoding") end
    return #t > 0 and table.concat(t, " ") or "none found"
  end)())) end
  now = m
  if m == "lobby" then
    audio.music(nil, { fade = FADE }); playing = nil
  elseif m == "over" then
    if playing and audio.bus then audio.bus("music", (data.over_volume or 0.12) / playing.volume, FADE) end
  else
    local key = (tracks[m] and trackId(m)) and m or "match"
    trackId(key)
    local t = tracks[key]
    -- the end of a match turned the music bus down ("over"): a new match without a reload brings it back up
    if audio.bus and m ~= "over" then audio.bus("music", 1, FADE) end
    if t and t.id and t ~= playing then
      local ok, why = pcall(audio.music, t.id, { fade = FADE, volume = t.volume })
      playing = ok and t or nil
      print("music: " .. m .. (ok and "" or (" failed: " .. tostring(why))))
    elseif not (t and t.id) then
      if not saidMissing then print("music: no " .. key .. " track to play (" .. tostring(missing or "not decoded yet") .. ")") end
      saidMissing = true
      now = nil -- (tried again next tick)
    end
  end
end)
