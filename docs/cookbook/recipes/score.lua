-- score.lua: music that follows the game. The score has two segments of
-- loops that play in sync: "calm" while you're far from the red light,
-- "tense" near it, where an extra layer fades in the closer you get. A
-- change waits for the next bar line, so it lands on the beat. N plays a
-- stinger, a one-shot on the next beat. The engine's ambience loops stand
-- in for music stems here; a game gives its own (docs/AUDIO.md).
-- (docs/cookbook/systems.md)

local danger = Vec(0, 1, -12)
light.point { pos = danger, color = Vec(1, 0.1, 0.05), intensity = 8, range = 8 }

local ok, why = music.define {
  segments = {
    { name = "calm", bpm = 90, bars = 4, layers = {
        { sound = "assets/ambience/meadow_day.flac" },
        { sound = "assets/ambience/wind_soft.flac", from = 0.1, full = 0.4 } } },   -- comes in as you walk closer
    { name = "tense", bpm = 120, bars = 4, layers = {
        { sound = "assets/ambience/night_crickets.flac" },
        { sound = "assets/ambience/wind_strong.flac", from = 0.6, full = 1.0 } } },
  },
  transitions = { { when = "next_bar", fadeOut = 0.5 } },
  stingers = { { name = "drip", sound = "assets/ambience/cave_drips.flac", when = "next_beat" } },
}
if not ok then print("The score is wrong: " .. why) return end
music.play("calm")

input.define("score.sting", "Stinger", "N")
hook.Add("Think", "score.follow", function()
  local d = (player.position() - danger):length()
  local intensity = math.max(0, math.min(1, 1 - d / 15))   -- 0 at 15 m away, 1 at the light
  music.intensity(intensity)
  local want = intensity > 0.5 and "tense" or "calm"
  if want ~= music.current() and want ~= music.pending() then
    music.play(want)                                     -- starts on the next bar line
    print(string.format("Off to \"%s\" at the next bar (now in bar %d, %.1f beats in)", want, music.bar(), music.beat()))
  end
  if input.pressed("score.sting") then music.stinger("drip") end
end)

hook.Add("MusicSegment", "score.log", function(e)
  local bpm, perBar = music.tempo()
  print(string.format("Now playing \"%s\": %d bpm, %d beats a bar", e.segment, bpm, perBar))
end)
hook.Add("MusicStinger", "score.log", function(e) print("Stinger: " .. e.name) end)
