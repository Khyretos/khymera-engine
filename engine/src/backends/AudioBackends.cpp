// Audio backends by name, and the engine's makeAudioOutput / makeAudioInput / decodeAudio that use the chosen one
// (kke/AudioBackend.h, docs/BACKENDS.md). The libraries are in engine/src/backends/miniaudio/ and webaudio/.
#include "kke/AudioBackend.h"

#include "kke/DevTools.h"
#include "kke/Log.h"

#include <utility>
#include <map>
#include <mutex>

#ifndef KKE_AUDIO_DEFAULT
#define KKE_AUDIO_DEFAULT "miniaudio" // CMake KKE_AUDIO_BACKEND
#endif

namespace kke {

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
    if (const char* e = dev::env("KKE_AUDIO_BACKEND"); e && *e) return e;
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
    return KKE_AUDIO_DEFAULT;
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

} // namespace kke
