# khy/voice/VoiceCodec.h

Opus (BSD, https://opus-codec.org), the codec for voice chat: 48 kHz mono, 20 ms frames (960 samples), with in-band forward error correction so one lost packet is rebuilt from the next. Built with KHY_ENABLE_VOICE.

- `class VoiceEncoder`: Codes voice into small Opus frames.
- `bool ok() const`: True when it works.
- `const std::string& error() const`: Why it does not, if it does not.
- `void setBitrate(int bps)`: bits per second: 12000 (small) .. 64000 (music-grade); 24000 is clear speech.
- `void setExpectedLoss(int percent)`: Expected packet loss, percent: more = more redundancy (FEC).
- `std::vector<uint8_t> encode(const float* frame)`: One frame of kFrameSamples; empty on failure.
- `class VoiceDecoder`: Turns Opus frames back into voice.
- `bool ok() const`: True when it works.
- `[[nodiscard]] bool decode(const std::vector<uint8_t>& frame, float* out)`: Each fills `out` with kFrameSamples; false (and silence) on a damaged frame.
- `bool conceal(const std::vector<uint8_t>* next, float* out)`: A lost frame: rebuilt from the next frame's redundancy when given, otherwise Opus's best guess from what came before.
