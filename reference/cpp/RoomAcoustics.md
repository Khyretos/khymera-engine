# khy/RoomAcoustics.h

Ray-traced room acoustics (docs/AUDIO.md "Reverb and openings"): what the listener's surroundings sound like, measured with a few dozen rays the way WhoStoleMyCoffee/raytraced-audio (MIT) does it in Godot: rays that hit something close all around mean a small, live room; level rays that escape, or pass a wall their neighbours hit, are openings (doors, windows), and sounds from outside come in through them; nothing overhead means outdoors, where there is next to no reverb whatever the ground is made of. The walls' distances give the echoes. Pure logic with a ray callback (Jolt in the engine, a fake in tests/test_room_acoustics.cpp).

- `struct AcousticRay`: What one acoustic ray found: whether it hit, how far and what material.
- `struct RoomOpening`: A way out of the listener's room found by the level ring of rays: a ray that escaped, or one that went through a gap in the wall its neighbours hit (a door into the next room).
- `struct RoomSample`: One ray of the level ring, kept for echoes.
- `struct RoomAcoustics`: What the listener's surroundings are like: enclosure, size and how much they absorb.
- `struct RoomProbeSettings`: How to probe a room: how many rays and how far.
- `std::vector<glm::vec3> fibonacciSphere(int count)`: Evenly spread unit directions (a Fibonacci sphere): same set every time.
- `RoomAcoustics probeRoom(const glm::vec3& at, const AcousticRayFn& ray, const AudioMaterialTable& materials, const RoomProbeSettings& settings = {})`: Works out the room around a point by casting rays.
- `struct EchoTap`: An echo off one wall: from `dir` (unit, world), `delay` s after the sound, `gain` relative to it.
- `class RoomTracker`: Probes over time -> the room the listener is in, steady. Each probe is only a few rays, turned a little from the last (RoomProbeSettings:: rotation); the tracker blends the numbers so the reverb doesn't wobble, remembers openings from the last few probes (a narrow door seen once stays found), and keeps the distance to the walls in each of `bins` directions for echoes. Moving further than snapDistance between probes (a teleport, a respawn) starts over instead of blending.
- `struct Settings`: 
- `void update(const glm::vec3& listener, const RoomAcoustics& probe, const AudioMaterialTable& materials)`: Moves the room tracking forward with a new probe.
- `void reset()`: Forgets the room.
- `const RoomAcoustics& room() const`: The room now.
- `std::vector<EchoTap> echoes(int maxTaps, const AudioMaterialTable& materials) const`: The strongest distinct echoes: one per wall (bins with delays within 4 ms merge), plus the ceiling. Gains fall with the extra path (there and back) and the surface's absorption. At most `maxTaps`.
- `class Reverb`: A Freeverb-style reverb (Jezar's public-domain algorithm): per channel 8 damped feedback combs in parallel, then 4 all-passes in series, the right channel's delays spread a little for width. Each comb's feedback is set from the room's RT60 (g = 10^(-3 d / RT60)), so the tail lasts as long as the room says. Mono send in, stereo wet added to the output.
- `void setRoom(float rt60, float damping, float wet, float preDelay)`: Targets; the reverb glides to them over a block (no zipper noise).
- `void process(const float* in, float* out, int frames)`: `in`: the mono send, `frames` samples. Adds the wet stereo signal to `out` (interleaved L R).
- `void clear()`: silences the tail (every delay line to 0)
- `float wet() const`: the wet level now (gliding to the target)
