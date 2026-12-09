-- luacheck: read globals cb
-- _sfx.lua: Chaos Buddies' own punchy hit sounds, from data/sfx.json (Kees 2026-12-05: "the pinging noises of the
-- wood falling down is very annoying ... not pinging and annoying sounds, but like kind of punchy sounds").
-- shared.cb.sfx(kind, at, k, material) plays a kind's layers at `at`, louder with k (0..1). Each layer's sound is a
-- sound-library event ("event:cb.punch.heavy", tools/sounds/sound_rules.json), never a path into assets/sounds: the
-- installed game has the library cooked in its runtime, not the PC's folder (BUILD 2026-12-06: 0 of 7 found). Without
-- them it falls back to the engine's impact of `material`. A kind plays at most once
-- per 0.06 s so a burst of hits stays one thump. Loaded early (the _ sorts before the others).

shared.cb = shared.cb or {}
local data = shared.cb.file("sfx") or {}

local kinds, full, loaded, why = {}, {}, 0, nil
local off = khy.option and khy.option("sfx") == "0" -- KHY_OPTION_SFX=0: the old engine impacts (before/after films)
if not off and audio and audio.sound and audio.play then
  local cache = {}
  for name, layers in pairs(data.kinds or {}) do
    local list = {}
    for _, l in ipairs(layers) do
      if cache[l.sound] == nil then
        local ok, id, err = pcall(audio.sound, l.sound)
        cache[l.sound] = ok and id or false
        why = why or (ok and err) or (not ok and tostring(id)) or nil
      end
      if cache[l.sound] then list[#list + 1] = { sound = cache[l.sound], volume = l.volume or 1, pitch = l.pitch or { 1, 1 }, delay = l.delay or 0 } end
    end
    if #list > 0 then kinds[name] = list; loaded = loaded + 1 end
    if #list == #layers then full[name] = true end
  end
end

-- shared.cb.sfxFull(kind) -> true when every layer of the kind was found (the pistol plays its kind only then,
-- else its own file: a lone thump is no shot)
shared.cb.sfxFull = function(kind) return full[kind] == true end

local last = {}
shared.cb.sfx = function(kind, at, k, material)
  k = math.max(0, math.min(1, k or 1))
  local layers = kinds[kind]
  if not layers then
    if audio and audio.impact and material then audio.impact(at, material, k) end
    return false
  end
  local now = khy.time()
  if last[kind] and now - last[kind] < 0.06 then return true end
  last[kind] = now
  local gain = 0.55 + 0.45 * k
  for _, l in ipairs(layers) do
    local pitch = l.pitch[1] + (l.pitch[2] - l.pitch[1]) * math.random()
    local function play() audio.play(l.sound, { pos = at, volume = l.volume * gain, pitch = pitch, range = 40 }) end
    if l.delay > 0 then timer.Simple(l.delay, play) else play() end
  end
  return true
end

-- shared.cb.sfxFile(path, at, volume) -> true: one sound file (a pack's, assets/sounds/...) at `at`, loaded once
-- (the gun shots, the dry click: tune sound.*); false when it isn't there
local files = {}
shared.cb.sfxFile = function(path, at, volume, pitch)
  if not (audio and audio.sound and audio.play) or not path or path == "" then return false end
  if files[path] == nil then
    local ok, id = pcall(audio.sound, path)
    files[path] = ok and id or false
    if not files[path] then print("sfx: no sound file " .. tostring(path)) end
  end
  if not files[path] then return false end
  audio.play(files[path], { pos = at, volume = volume or 1, pitch = (pitch or 1) * (0.96 + math.random() * 0.08), range = 70 })
  return true
end
tune.text("sound.gun_empty", "", "Dry click (empty gun)", "A sound file for a gun with no rounds (assets/sounds/...); empty: data/sfx.json gun_dry", nil)

local n = 0
for _ in pairs(data.kinds or {}) do n = n + 1 end
print(string.format("sfx: %d of %d punchy hit sounds found in the library%s%s", loaded, n, off and " (KHY_OPTION_SFX=0: off)" or "",
  why and (" (first missing: " .. tostring(why) .. ")") or ""))
