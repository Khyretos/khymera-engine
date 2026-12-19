#pragma once

// The microphone in a browser (web builds only; docs/WEB.md "Voice chat").
// miniaudio's Web Audio capture runs a ScriptProcessorNode on the page's
// main thread, the same trouble WebAudioOutput.h describes for sound out.
//
// Here the page asks for the microphone (getUserMedia: the browser asks
// the player first), and an AudioWorkletProcessor on the browser's audio
// thread writes it, mono and resampled to the voice rate, into a ring in
// the game's (shared) memory. The game takes what arrived each frame with
// drain(). Echo cancellation and noise suppression stay ours (VoiceCleaner),
// so the browser's own are asked off.
#ifdef __EMSCRIPTEN__

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace khy {

// The microphone in a browser (web builds only).
class WebMicInput {
public:
    static constexpr uint32_t kRingFrames = 32768; // power of two: 0.68 s at 48 kHz

    WebMicInput() = default;
    ~WebMicInput() { stop(); }
    WebMicInput(const WebMicInput&) = delete;
    WebMicInput& operator=(const WebMicInput&) = delete;

    // From the main thread. False when the page has no getUserMedia or
    // AudioWorklet (http:// pages other than localhost have no microphone).
    [[nodiscard]] bool start(int sampleRate, std::string* error = nullptr);
    void stop();
    // Hands every sample that arrived since the last call to `take`.
    void drain(const std::function<void(const float* samples, size_t count)>& take);
    // "asking", "on", "refused: <why>"
    std::string state() const;
    uint32_t overruns() const { return m_shared ? m_shared->overruns.load(std::memory_order_relaxed) : 0; } // times the ring filled before the game read it

private:
    // The sample ring shared with the browser's audio worklet, and its counters.
    struct Shared {
        std::atomic<uint32_t> write{ 0 }; // samples written by the worklet, wrapping
        std::atomic<uint32_t> read{ 0 };  // samples the game took
        std::atomic<uint32_t> overruns{ 0 };
        std::atomic<int32_t> state{ 0 };  // 0 asking, 1 on, -1 refused
        float ring[kRingFrames] = {};
    };
    std::unique_ptr<Shared> m_shared;
};

} // namespace khy

#endif
