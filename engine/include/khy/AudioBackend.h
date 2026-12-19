#pragma once

// The audio library behind the engine: three small jobs, one backend folder (docs/BACKENDS.md).
// A backend implements AudioOutput and AudioInput and a decoder, and is registered by name; the mixer, the voices,
// the effects and the spatial sound are the engine's own and never touch the library.
// Shipped: engine/src/backends/miniaudio/ (desktop) and engine/src/backends/webaudio/ (browser).

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// The speakers. start() opens the device and calls `render(out, frames)` from the library's audio thread
// whenever it needs more sound: fill `out` with `frames` interleaved stereo float frames (2 floats each).
class AudioOutput {
public:
    using Render = std::function<void(float* out, int frames)>;
    virtual ~AudioOutput() = default;
    // False, and a reason, when there is no device (a server, a container): the game then runs silent.
    [[nodiscard]] virtual bool start(int sampleRate, Render render, std::string* why) = 0;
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
    [[nodiscard]] virtual bool start(int sampleRate, Samples onSamples, std::string* why) = 0;
    // Stops the microphone.
    virtual void stop() = 0;
    // The microphone's name.
    virtual std::string name() const = 0;
    // The microphones this backend can open, by name (empty: only its default one). G146: right-click the assistant's mic.
    virtual std::vector<std::string> devices() const { return {}; }
    // Which one start() opens, by a name from devices(); empty, or a name no longer there: the system's default.
    virtual void useDevice(const std::string& /*name*/) {}
};

// One audio library: its speakers, microphone and decoder. Any part may be empty (the browser has no generic microphone, a decoder
// only backend has no device): the engine then runs silent or asks the next backend for the decoder.
struct AudioBackend {
    // Opens the speakers (empty: none).
    std::function<std::unique_ptr<AudioOutput>()> output;
    // Opens the microphone (empty: none).
    std::function<std::unique_ptr<AudioInput>()> input;
    // Decodes a sound file's bytes to mono samples at sampleRate; false, with *why, when it can't.
    std::function<bool(const uint8_t* bytes, size_t size, int sampleRate, std::vector<float>& mono, std::string* why)> decode;
};

// Backends by name: "miniaudio" (desktop), "webaudio" (browser, with miniaudio's decoder), or one you register from a module's init
// before the audio starts. The one used: the KHY_AUDIO_BACKEND environment variable, else the build's default
// (CMake KHY_AUDIO_BACKEND; the browser build says "webaudio"). Docs: docs/BACKENDS.md, docs/BACKEND-MODULE-GUIDE.md.
[[nodiscard]] bool registerAudioBackend(const std::string& name, AudioBackend backend); // false: the name is taken
std::vector<std::string> audioBackendNames(); // every registered backend
std::string defaultAudioBackend(); // the build's default ("webaudio" in the browser)

// Makes the audio output of the chosen backend (null: none, the game runs silent).
std::unique_ptr<AudioOutput> makeAudioOutput();
// Makes the audio input of the chosen backend (null: none).
std::unique_ptr<AudioInput> makeAudioInput();

// Starts `device` but waits at most `seconds` for it: a sound server that never answers (seen once at a game's start)
// then costs a few seconds and silence, not a hung game that ignores quit. Returns the running device, or null and *why
// (the device was null, it failed, or it did not answer in time; a late answer is stopped and dropped). `render` is never
// called once this has returned null. The browser build has no threads here and starts it directly.
std::unique_ptr<AudioOutput> startAudioOutput(std::unique_ptr<AudioOutput> device, int rate, AudioOutput::Render render, double seconds, std::string* why);

// WAV, FLAC, MP3 or Ogg Vorbis bytes to mono floats at `sampleRate`. False and a reason when it can't be read.
[[nodiscard]] bool decodeAudio(const uint8_t* bytes, size_t size, int sampleRate, std::vector<float>& mono, std::string* why);

} // namespace khy
