// The audio backend in a browser: Web Audio through an AudioWorklet (khy/AudioBackend.h). Emscripten builds only.
#ifdef __EMSCRIPTEN__
#include "khy/AudioBackend.h"

#include "../../modules/WebAudioOutput.h"

#include <utility>

namespace khy {

namespace {
class WebOutput final : public AudioOutput {
public:
    bool start(int sampleRate, Render render, std::string* why) override { return m_out.start(sampleRate, std::move(render), why); }
    void stop() override { m_out.stop(); }
    std::string name() const override { return WebAudioOutput::name(); }
    uint32_t underruns() const override { return m_out.underruns(); }

private:
    WebAudioOutput m_out;
};
} // namespace

// The backend registered as "webaudio" (src/backends/AudioBackends.cpp).
// The browser's microphone is WebMicInput (VoiceModule uses it directly): no generic input here yet; decoding is miniaudio's.
AudioBackend webAudioBackend() {
    AudioBackend b;
    b.output = [] { return std::unique_ptr<AudioOutput>(std::make_unique<WebOutput>()); };
    return b;
}

} // namespace khy
#endif
