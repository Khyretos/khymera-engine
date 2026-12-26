# khy/ImpactSynth.h

How a material sounds when hit, and how much sound gets through it.

- `struct AudioMaterial`: Impacts are made by *modal synthesis*: a struck object rings at a few resonant frequencies (its modes), each a decaying sine, plus a short burst of noise from the contact itself. The mode ratios are what makes metal sound like metal: a free metal bar rings at 1 : 2.76 : 5.40 : 8.93 (inharmonic, bell-like, slow decay), wood's modes die in ~0.1 s, stone is mostly the noise burst, rubber is a low thud. Different ratios, decays and noise colours are what let a blind player tell materials apart by ear (docs/AUDIO.md "Accessibility"), with no sample library at all.
- `class AudioMaterialTable`: Material ids -> AudioMaterial. The ids are the same ones RigidWorld bodies carry (BodyDesc::material) and contacts report. Unknown ids fall back to id 0. Games register their own on top of the defaults.
- `enum Id : uint8_t`: The built-in materials' ids (games register more of their own).
- `void set(uint32_t id, const AudioMaterial& m)`: Sets the sound of a material.
- `const AudioMaterial& get(uint32_t id) const`: The sound of a material.
- `bool has(uint32_t id) const`: True when the material is known.
- `const std::map<uint32_t, AudioMaterial>& all() const`: All the materials.
- `struct ImpactParams`: How a hit sounds: how hard, how big and what it hits.
- `SoundBuffer synthesizeImpact(const AudioMaterial& material, const ImpactParams& params, int sampleRate = 48000)`: One impact as mono PCM. Pure function: same inputs, same samples.
- `struct FootstepParams`: One footstep on `ground` (docs/AUDIO.md "Footsteps"): a heel strike and a toe roll on the ground's own modes, struck softly (a shoe, not a rock: darker, shorter), plus a scuff of the ground's noise (long for dirt and gravel, a tick for stone). Quieter than impacts. Pure function.
- `SoundBuffer synthesizeFootstep(const AudioMaterial& ground, const FootstepParams& params, int sampleRate = 48000)`: Makes the sound of one footstep on a ground.
- `enum class Earcon : uint8_t`: UI earcons (docs/AUDIO.md "Accessibility"): short tones that say what just happened in a menu without looking. Distinct in pitch and shape: focus is a soft blip, activate rises, back falls, error buzzes low.
- `const char* earconName(Earcon e)`: "Focus", "Activate"... for logs and settings
- `SoundBuffer synthesizeEarcon(Earcon e, int sampleRate = 48000)`: the earcon's tone, made now
- `SoundBuffer synthesizePing(float distance, float range, bool open, const AudioMaterial& material, int sampleRate = 48000)`: A navigation ping (docs/AUDIO.md "Accessibility"): what's around you, by ear. A wall `distance` metres away (of `range`) pings from its direction, higher the closer it is, with a touch of its material's ring; nothing within range is a soft, airy "open" sound instead.
- `uint32_t audioMaterialFor(const Material& m)`: The audio material for a physics Material (its audioMaterial, or a guess from density/stiffness/metallic/roughness when that's -1).
- `float impactIntensity(float speed, float threshold = 0.8f, float full = 9.0f)`: Maps contact speed (m/s) to impact intensity 0..1, 0 below `threshold`.
- `float impactEnergyIntensity(float joules, float quiet = 0.4f, float full = 400.0f)`: Maps a blow's energy (J) to intensity 0..1 on a log scale: 0 at or below `quiet`, 1 at `full` (loudness is heard roughly as the log of power, so ten times the energy is one step louder, not ten).
- `class ImpactBank`: A cache of synthesized impacts: per material, a few intensity levels x a few random variants, made the first time they're asked for (~0.1-1 ms each). Repeated hits then cost nothing but a lookup, and the variants keep a pile of crates from sounding like a machine gun.
- `SoundHandle get(uint32_t material, float intensity, uint32_t seed)`: A sound for a material, how hard and a seed (made once, then kept).
- `SoundHandle getFootstep(uint32_t material, float intensity, uint32_t seed)`: Footsteps on `material`, cached the same way (levels x variants).
- `size_t cachedCount() const`: sounds made and kept
- `size_t cachedBytes() const`: their samples' size in memory
- `void clear()`: forgets them (made again when asked)
