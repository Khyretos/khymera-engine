// Audio backends by name, and the engine's makeAudioOutput / makeAudioInput / decodeAudio that use the chosen one
// (khy/AudioBackend.h, docs/BACKENDS.md). The libraries are in engine/src/backends/miniaudio/ and webaudio/.
#include "khy/AudioBackend.h"

#include "khy/DevTools.h"
#include "khy/Log.h"

#include <cmath>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#ifndef KHY_AUDIO_DEFAULT
#define KHY_AUDIO_DEFAULT "miniaudio" // CMake KHY_AUDIO_BACKEND
#endif

namespace khy {

AudioBackend miniaudioBackend(); // src/backends/miniaudio/MiniaudioBackend.cpp
#ifdef __EMSCRIPTEN__
AudioBackend webAudioBackend();  // src/backends/webaudio/WebAudioBackend.cpp
#endif

namespace {

struct Registry {
    std::mutex mutex;
    std::map<std::string, AudioBackend> backends;
    Registry() {
        backends["miniaudio"] = miniaudioBackend();
#ifdef __EMSCRIPTEN__
        backends["webaudio"] = webAudioBackend();
#endif
    }
};

Registry& registry() {
    static Registry r;
    return r;
}

std::string wanted() {
    if (const char* e = dev::env("KHY_AUDIO_BACKEND"); e && *e) return e;
    return defaultAudioBackend();
}

// The chosen backend (a copy: the functions inside are cheap and the registry stays unlocked while they run).
AudioBackend chosen() {
    const std::string want = wanted();
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    if (const auto it = r.backends.find(want); it != r.backends.end()) return it->second;
    static std::once_flag warned;
    std::call_once(warned, [&] { log::get("Audio")->error("audio backend '{}' is not built into this program", want); });
    return {};
}

} // namespace

bool registerAudioBackend(const std::string& name, AudioBackend backend) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return !name.empty() && r.backends.emplace(name, std::move(backend)).second;
}

std::vector<std::string> audioBackendNames() {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    std::vector<std::string> out;
    out.reserve(r.backends.size());
    for (const auto& [name, b] : r.backends) out.push_back(name);
    return out;
}

std::string defaultAudioBackend() {
#ifdef __EMSCRIPTEN__
    return "webaudio";
#else
    return KHY_AUDIO_DEFAULT;
#endif
}

std::unique_ptr<AudioOutput> makeAudioOutput() {
    const AudioBackend b = chosen();
    return b.output ? b.output() : nullptr;
}

std::unique_ptr<AudioInput> makeAudioInput() {
    const AudioBackend b = chosen();
    return b.input ? b.input() : nullptr;
}

std::unique_ptr<AudioOutput> startAudioOutput(std::unique_ptr<AudioOutput> device, int sampleRate, AudioOutput::Render render,
                                              double timeoutSeconds, std::string* why) {
    if (!device) {
        if (why) *why = "this audio backend has no output";
        return nullptr;
    }
#ifdef __EMSCRIPTEN__
    (void)timeoutSeconds;
    if (!device->start(sampleRate, std::move(render), why)) return nullptr;
    return device;
#else
    // Shared by this function and the thread that starts the device; whichever finishes last frees it.
    struct Start {
        std::mutex mutex;
        std::condition_variable done;
        bool finished = false;
        bool ok = false;
        bool abandoned = false;
        std::string why;
        std::unique_ptr<AudioOutput> device;
        AudioOutput::Render render;
        std::atomic<bool> live{ true }; // false: given up on, the render callback plays silence
    };
    auto s = std::make_shared<Start>();
    s->device = std::move(device);
    s->render = std::move(render);
    // The callback holds the state, not the caller's render: after a give-up it never reaches the mixer again.
    AudioOutput::Render guarded = [s](float* out, int frames) {
        if (s->live.load(std::memory_order_acquire)) {
            s->render(out, frames);
        } else {
            for (int i = 0; i < frames * 2; ++i) out[i] = 0.0f;
        }
    };
    std::thread([s, sampleRate, movedGuarded = std::move(guarded)]() mutable {
        std::string reason;
        const bool ok = s->device->start(sampleRate, std::move(movedGuarded), &reason);
        std::unique_ptr<AudioOutput> late;
        {
            std::lock_guard<std::mutex> lock(s->mutex);
            s->finished = true;
            s->ok = ok;
            s->why = reason;
            if (s->abandoned) late = std::move(s->device); // nobody waits for it any more
        }
        s->done.notify_all();
        if (late) {
            late->stop();
            late.reset(); // closed here, on this thread, so the game never waits for it
        }
    }).detach();

    std::unique_lock<std::mutex> lock(s->mutex);
    const auto wait = std::chrono::duration<double>(timeoutSeconds < 0.0 ? 0.0 : timeoutSeconds);
    if (!s->done.wait_for(lock, wait, [&] { return s->finished; })) {
        s->abandoned = true;
        s->live.store(false, std::memory_order_release);
        if (why) *why = "the sound device did not answer in " + std::to_string(std::lround(timeoutSeconds)) + " s";
        return nullptr;
    }
    if (!s->ok) {
        if (why) *why = s->why;
        return nullptr;
    }
    return std::move(s->device);
#endif
}

bool decodeAudio(const uint8_t* bytes, size_t size, int sampleRate, std::vector<float>& mono, std::string* why) {
    AudioBackend b = chosen();
    if (!b.decode) { // a backend with no decoder: the first one that has one
        Registry& r = registry();
        std::lock_guard<std::mutex> lock(r.mutex);
        for (const auto& [name, other] : r.backends)
            if (other.decode) {
                b.decode = other.decode;
                break;
            }
    }
    if (!b.decode) {
        if (why) *why = "no audio backend can decode";
        return false;
    }
    return b.decode(bytes, size, sampleRate, mono, why);
}

} // namespace khy
