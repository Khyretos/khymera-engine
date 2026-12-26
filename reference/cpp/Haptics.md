# khy/Haptics.h

Haptics (ENG-F48, docs/INPUT.md "Haptics"): what each player's controller feels, mixed from many sources at once. Pure logic: InputModule sends the mix to the player's pads each frame (SDL rumble, and the trigger motors where the pad has them).

- `struct HapticPulse`: Two kinds of source: - one-shots: a pulse with a strength on the low (heavy) and high (light, buzzy) motors and on the triggers, fading out over its length; presets name the usual ones ("impact", "explosion", "footstep", "heartbeat"...); - levels: something steady the game updates every frame or when it changes ("engine" at 0.4, "rain" at 0.1), kept until set to 0. The mix adds them up and clips each motor to 1, then scales by the player's vibration setting (0 = off, accessibility).
- `bool hapticPreset(const std::string& name, float strength, HapticPulse& out)`: The named presets, scaled by `strength` (0..1+). Unknown names give nothing and false.
- `const std::vector<std::string>& hapticPresetNames()`: The preset names, for docs and the Lua API's error message.
- `struct HapticMix`: What the controller feels: the motors and triggers.
- `class HapticMixer`: Mixes what each source makes the controller feel.
- `void play(const HapticPulse& pulse)`: Plays a short pulse.
- `void setLevel(const std::string& name, float level, const HapticPulse& shape)`: A steady source: `level` 0..1 scales `shape` (its motors); 0 removes it.
- `void stop()`: every pulse and level
- `void setScale(float s)`: the player's vibration setting
- `float scale() const`: 
- `HapticMix update(float dt)`: Advances by dt seconds and returns what the motors should do now.
- `size_t active() const`: pulses playing + steady sources
- `float hapticEnvelope(const HapticPulse& p, float t)`: How strong a pulse is `t` seconds in (0..1): attack, hold, decay, and the on/off rate. 0 once it has ended.
