# khy/voice/VoiceCleaner.h

Cleans up the microphone before voice chat codes it (docs/NETWORKING.md "Voice"), 20 ms at a time:

- `class VoiceCleaner`: Cleans up the microphone before it is coded: noise, echo and gain.
- `struct Settings`: What to clean: noise, echo and loudness.
- `float process(float* frame, const float* played)`: One microphone frame (kFrameSamples, 48 kHz mono, -1..1), cleaned in place. `played`: what the speakers played meanwhile (kFrameSamples), or null for silence. Returns how likely the frame is speech, 0..1 (-1 with noise suppression off: no opinion).
- `void reset()`: Forget what the filters learned (a new microphone, a new device).
- `float voiceProbability() const`: How likely it is that there is a voice, 0 to 1.
- `float echoReductionDb() const`: How much quieter the echo filter made the last frame, dB (0 when off or nothing was playing): a check that it's working.
- `int tailMs() const`: the echo tail it cancels (settings.echoTailMs, 20..1000)
