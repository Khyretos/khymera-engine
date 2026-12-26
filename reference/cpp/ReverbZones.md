# khy/ReverbZones.h

Authored reverb zones (ENG-F42, docs/AUDIO.md "Reverb zones"): places a level designer says sound a certain way (a cathedral, a sewer pipe, under water), whatever the ray-traced room probe (khy/RoomAcoustics.h) hears. Inside a zone its reverb replaces the probe's; across its `fade` margin the two blend, so walking in glides. Where zones overlap, the higher priority wins (then the later one). Pure logic: AudioModule applies it.

- `struct ReverbParams`: Authored reverb zones (ENG-F42, docs/AUDIO.md "Reverb zones"): places a level designer says sound a certain way (a cathedral, a sewer pipe, under water), whatever the ray-traced room probe (khy/RoomAcoustics.h) hears. Inside a zone its reverb replaces the probe's; across its `fade` margin the two blend, so walking in glides. Where zones overlap, the higher priority wins (then the later one). Pure logic: AudioModule applies it.
- `bool reverbPreset(const std::string& name, ReverbParams& out)`: The named presets; false for an unknown name.
- `const std::vector<std::string>& reverbPresetNames()`: every preset's name ("outdoors", "room"...)
- `struct ReverbZone`: A reverb zone: its place, size and sound.
- `class ReverbZones`: The reverb zones of a level.
- `uint32_t add(ReverbZone zone)`: returns its id
- `bool remove(uint32_t id)`: false when there is no such zone
- `void clear()`: removes them all
- `size_t size() const`: zones now
- `static float weight(const ReverbZone& zone, const glm::vec3& p)`: How much `zone` holds a listener at `p`: 1 inside, falling to 0 at `fade` metres outside.
- `ReverbParams apply(const glm::vec3& p, const ReverbParams& room, uint32_t* zoneId = nullptr) const`: The reverb at `p`: the strongest zone's (priority first) blended over `room` by its weight.
