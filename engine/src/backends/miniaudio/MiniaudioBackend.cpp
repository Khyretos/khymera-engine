// The audio backend on miniaudio (public domain / MIT-0): kke/AudioBackend.h. The only file that includes it.
#include "kke/AudioBackend.h"

#include "kke/Log.h"

#include <miniaudio.h>

#include <climits>
#include <cstdlib>
#include <cstring>
#include <utility>

#if defined(__linux__)
#include <dlfcn.h>
#include <cstdarg>
#include <cstdio>
#endif

namespace kke {

#ifndef __EMSCRIPTEN__ // the browser plays and records through WebAudioBackend.cpp; decoding is the same everywhere
namespace {

#if defined(__linux__)
// On a machine with libasound but no sound card (CI, containers, servers) miniaudio's ALSA probe makes libasound
// print a dozen "ALSA lib ... cannot find card '0'" lines to stderr before it falls back. They go to the engine
// log at debug level instead; the outcome (the device we got, or "running silent") is logged by the caller.
__attribute__((format(printf, 5, 6)))
void alsaMessage(const char* file, int line, const char* function, int err, const char* fmt, ...) {
    char text[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    log::get("Audio")->debug("ALSA {}:{} {}: {} ({})", file, line, function, text, err);
}

void routeAlsaMessages() {
    using Handler = void (*)(const char*, int, const char*, int, const char*, ...);
    // Kept open: the handler is process-wide in libasound, which miniaudio opens (and may close) on its own.
    static void* lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_GLOBAL);
    if (!lib) return; // no ALSA here: nothing to quiet
    using SetHandler = int (*)(Handler);
    if (auto set = reinterpret_cast<SetHandler>(dlsym(lib, "snd_lib_error_set_handler"))) set(&alsaMessage);
}
#endif

class MiniaudioOutput final : public AudioOutput {
public:
    ~MiniaudioOutput() override { stop(); }

    bool start(int sampleRate, Render render, std::string* why) override {
#if defined(__linux__)
        routeAlsaMessages();
#endif
        m_render = std::move(render);
        ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
        cfg.playback.format = ma_format_f32;
        cfg.playback.channels = 2;
        cfg.sampleRate = ma_uint32(sampleRate);
        cfg.dataCallback = [](ma_device* d, void* out, const void*, ma_uint32 frames) {
            static_cast<MiniaudioOutput*>(d->pUserData)->m_render(static_cast<float*>(out), int(frames));
        };
        cfg.pUserData = this;
        // ~10 ms blocks: low latency for impacts without starving a 1-core machine.
        cfg.periodSizeInMilliseconds = 10;
        if (ma_device_init(nullptr, &cfg, &m_device) != MA_SUCCESS) {
            if (why) *why = "no output device";
            return false;
        }
        if (ma_device_start(&m_device) != MA_SUCCESS) {
            ma_device_uninit(&m_device);
            if (why) *why = "the output device would not start";
            return false;
        }
        m_running = true;
        m_name = std::string(m_device.playback.name) + " (" + ma_get_backend_name(m_device.pContext->backend) + ")";
        return true;
    }

    void stop() override {
        if (!m_running) return;
        m_running = false;
        // Stopped first: ma_device_uninit() alone doesn't wake PulseAudio's worker thread, which waits in the
        // backend's own loop for the stream's next event. When none comes (PipeWire with an echo-cancel sink as
        // the output), uninit waited forever and quitting hung until the watchdog ended the process 8 s later.
        ma_device_stop(&m_device);
        ma_device_uninit(&m_device);
    }

    std::string name() const override { return m_name; }

private:
    ma_device m_device{};
    Render m_render;
    bool m_running = false;
    std::string m_name = "none (silent)";
};

class MiniaudioInput final : public AudioInput {
public:
    ~MiniaudioInput() override { stop(); }

    bool start(int sampleRate, Samples onSamples, std::string* why) override {
        m_samples = std::move(onSamples);
        ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
        cfg.capture.format = ma_format_f32;
        cfg.capture.channels = 1;
        cfg.sampleRate = ma_uint32(sampleRate);
        cfg.dataCallback = [](ma_device* d, void*, const void* in, ma_uint32 frames) {
            if (in) static_cast<MiniaudioInput*>(d->pUserData)->m_samples(static_cast<const float*>(in), int(frames));
        };
        cfg.pUserData = this;
        cfg.periodSizeInMilliseconds = 10;
        if (ma_device_init(nullptr, &cfg, &m_device) != MA_SUCCESS) {
            if (why) *why = "no microphone";
            return false;
        }
        if (ma_device_start(&m_device) != MA_SUCCESS) {
            ma_device_uninit(&m_device);
            if (why) *why = "the microphone would not start";
            return false;
        }
        m_running = true;
        m_name = m_device.capture.name;
        return true;
    }

    void stop() override {
        if (!m_running) return;
        m_running = false;
        ma_device_stop(&m_device); // see MiniaudioOutput::stop
        ma_device_uninit(&m_device);
    }

    std::string name() const override { return m_name; }

private:
    ma_device m_device{};
    Samples m_samples;
    bool m_running = false;
    std::string m_name;
};

} // namespace

#endif

// stb_vorbis (StbVorbis.c): all of an Ogg Vorbis file as 16-bit samples, interleaved; malloc'd. Frames, or -1.
extern "C" int stb_vorbis_decode_memory(const unsigned char* mem, int len, int* channels, int* sampleRate, short** output);

namespace {
// miniaudio has no Vorbis decoder, so a file that starts with "OggS" goes to stb_vorbis: mixed down to
// one channel, then to the mixer's rate.
bool decodeVorbis(const uint8_t* bytes, size_t size, int sampleRate, std::vector<float>& mono, std::string* why) {
    int channels = 0, rate = 0;
    short* samples = nullptr;
    const int frames = size > static_cast<size_t>(INT_MAX) ? -1 : stb_vorbis_decode_memory(bytes, static_cast<int>(size), &channels, &rate, &samples);
    if (frames <= 0 || channels <= 0 || rate <= 0 || !samples) {
        if (why) *why = "it is an Ogg file, but not Vorbis (Opus is not supported)";
        std::free(samples);
        return false;
    }
    std::vector<float> own(static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i) {
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c) sum += static_cast<float>(samples[static_cast<size_t>(i) * static_cast<size_t>(channels) + static_cast<size_t>(c)]);
        own[static_cast<size_t>(i)] = sum / (static_cast<float>(channels) * 32768.0f);
    }
    std::free(samples);
    if (rate == sampleRate) {
        mono = std::move(own);
        return true;
    }
    const ma_uint64 outFrames = static_cast<ma_uint64>(own.size()) * static_cast<ma_uint64>(sampleRate) / static_cast<ma_uint64>(rate);
    mono.assign(static_cast<size_t>(outFrames), 0.0f);
    const ma_uint64 made = ma_convert_frames(mono.data(), outFrames, ma_format_f32, 1, static_cast<ma_uint32>(sampleRate), own.data(), own.size(),
                                             ma_format_f32, 1, static_cast<ma_uint32>(rate));
    if (made == 0) {
        if (why) *why = "could not change its sample rate";
        mono.clear();
        return false;
    }
    mono.resize(static_cast<size_t>(made));
    return true;
}

bool decodeMiniaudio(const uint8_t* bytes, size_t size, int sampleRate, std::vector<float>& mono, std::string* why) {
    if (size >= 4 && std::memcmp(bytes, "OggS", 4) == 0) return decodeVorbis(bytes, size, sampleRate, mono, why);
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, ma_uint32(sampleRate));
    ma_uint64 frames = 0;
    void* data = nullptr;
    if (ma_decode_memory(bytes, size, &cfg, &frames, &data) != MA_SUCCESS) {
        if (why) *why = "could not decode it";
        return false;
    }
    mono.assign(static_cast<float*>(data), static_cast<float*>(data) + frames);
    ma_free(data, nullptr);
    return true;
}
} // namespace

// The backend registered as "miniaudio" (src/backends/AudioBackends.cpp). In a browser only the decoder is used.
AudioBackend miniaudioBackend() {
    AudioBackend b;
#ifndef __EMSCRIPTEN__
    b.output = [] { return std::unique_ptr<AudioOutput>(std::make_unique<MiniaudioOutput>()); };
    b.input = [] { return std::unique_ptr<AudioInput>(std::make_unique<MiniaudioInput>()); };
#endif
    b.decode = &decodeMiniaudio;
    return b;
}

} // namespace kke
