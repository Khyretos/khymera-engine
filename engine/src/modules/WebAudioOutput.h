#pragma once

// Sound out of a browser through an AudioWorklet (web builds only;
// docs/WEB.md "Sound"). miniaudio 0.11 plays through ScriptProcessorNode
// there, which browsers deprecate and run on the page's main thread, so a
// slow frame starved the sound and Chromium warned on every start. Its own
// AudioWorklet path needs the whole call stack under Asyncify (it waits
// for the worklet in a loop).
//
// Here a thread of ours mixes into a ring in the game's (shared) memory,
// and a ten-line AudioWorkletProcessor on the browser's audio thread copies
// it out: no locks, no engine code on the audio thread, nothing the main
// thread has to do. Until the player's first click or key press the page
// may not play sound; the mixer runs on at real time meanwhile (what it
// mixes is dropped), so sounds end when they should, as with no device.
#ifdef __EMSCRIPTEN__

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace kke {

class WebAudioOutput {
public:
    using Render = std::function<void(float* interleavedStereo, int frames)>;

    // Frames in the ring (power of two) and how far ahead of the browser
    // the thread keeps it: 1536 at 48 kHz is 32 ms.
    static constexpr uint32_t kRingFrames = 8192;
    static constexpr uint32_t kAheadFrames = 1536;

    WebAudioOutput() = default;
    ~WebAudioOutput() { stop(); }
    WebAudioOutput(const WebAudioOutput&) = delete;
    WebAudioOutput& operator=(const WebAudioOutput&) = delete;

    // From the main thread. False only when the page has no Web Audio.
    bool start(int sampleRate, Render render, std::string* error = nullptr);
    void stop();
    // Blocks the browser asked for and the ring didn't have (glitches).
    uint32_t underruns() const;
    static const char* name() { return "Web Audio (AudioWorklet)"; }

private:
    struct Shared {
        std::atomic<uint32_t> write{ 0 }; // frames written, wrapping
        std::atomic<uint32_t> read{ 0 };  // frames the worklet took, wrapping
        std::atomic<uint32_t> underruns{ 0 };
        float ring[kRingFrames * 2] = {};
    };
    void run();

    std::unique_ptr<Shared> m_shared;
    Render m_render;
    int m_sampleRate = 48000;
    std::atomic<bool> m_running{ false };
    std::thread m_thread;
};

} // namespace kke

#endif
