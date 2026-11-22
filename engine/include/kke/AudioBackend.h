#pragma once

// The audio library behind the engine: three small jobs, one backend file (docs/BACKENDS.md).
// A backend implements these and `makeAudioOutput`, `makeAudioInput` and `decodeAudio`; the mixer, the voices,
// the effects and the spatial sound are the engine's own and never touch the library.
// Shipped backend: engine/src/backends/audio/MiniaudioBackend.cpp (and the browser's Web Audio on the web).

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kke {

// The speakers. start() opens the device and calls `render(out, frames)` from the library's audio thread
// whenever it needs more sound: fill `out` with `frames` interleaved stereo float frames (2 floats each).
class AudioOutput {
public:
    using Render = std::function<void(float* out, int frames)>;
    virtual ~AudioOutput() = default;
    // False, and a reason, when there is no device (a server, a container): the game then runs silent.
    virtual bool start(int sampleRate, Render render, std::string* why) = 0;
    // Stops the sound and closes the device. Safe to call twice.
    virtual void stop() = 0;
    // What the player hears it on ("Speakers (PulseAudio)").
    virtual std::string name() const = 0;
    // Times the device wanted sound and there was none (the browser counts them; others may say 0).
    virtual uint32_t underruns() const { return 0; }
};

// The microphone: mono floats at `sampleRate`, delivered from the library's thread.
class AudioInput {
public:
    using Samples = std::function<void(const float* mono, int frames)>;
    virtual ~AudioInput() = default;
    // Starts the microphone; false (with a reason) on failure.
    virtual bool start(int sampleRate, Samples onSamples, std::string* why) = 0;
    // Stops the microphone.
    virtual void stop() = 0;
    // The microphone's name.
    virtual std::string name() const = 0;
};

// Makes the audio output.
std::unique_ptr<AudioOutput> makeAudioOutput();
// Makes the audio input.
std::unique_ptr<AudioInput> makeAudioInput();

// WAV, FLAC or MP3 bytes to mono floats at `sampleRate`. False and a reason when it can't be read.
bool decodeAudio(const uint8_t* bytes, size_t size, int sampleRate, std::vector<float>& mono, std::string* why);

} // namespace kke
