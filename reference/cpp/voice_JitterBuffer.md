# khy/voice/JitterBuffer.h

One speaker's incoming voice frames, put back in order and let out at a steady 20 ms pace (docs/NETWORKING.md "Voice"). Packets arrive late, early, twice or never; the playout side asks for the next frame and gets it, or "lost" (conceal it: Opus guesses, or rebuilds it from the next frame's redundancy), or "nothing" (they stopped talking).

- `class JitterBuffer`: It waits for `startFrames` frames before playing (the first cushion against jitter); after `maxConcealed` lost frames in a row it counts the talk spurt as over and waits again. Packets older than what already played are dropped; a jump far ahead (a new talk spurt after silence, or the speaker restarted) starts over from there.
- `struct Settings`: The cushion before playing, the most that may queue, and how many lost frames are hidden.
- `enum class Kind : uint8_t`: What comes out: nothing yet, a frame or a lost frame.
- `struct Out`: One result: its kind, sequence and the coded frame.
- `void push(uint16_t seq, std::vector<uint8_t> data)`: Puts in a frame with its sequence number.
- `Out pop()`: The frame to play now (call once per 20 ms of audio needed).
- `bool playing() const`: True when it is playing.
- `size_t queued() const`: How many frames wait.
- `uint64_t late() const`: arrived after their turn
- `uint64_t lost() const`: concealed
- `uint64_t skipped() const`: dropped to catch up
- `void reset()`: 
- `class VoiceActivity`: A simple voice gate: open while the level is well above the background noise it tracks, and for `hangover` after (so word ends aren't cut).
- `bool process(const float* samples, size_t count, float seconds)`: One frame of mono samples (-1..1) lasting `seconds`; true = voice.
- `float levelDb() const`: the last frame's level (dBFS)
- `float noiseDb() const`: the background noise floor it tracks (dBFS)
