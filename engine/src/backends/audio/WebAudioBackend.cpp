// The audio backend in a browser: Web Audio through an AudioWorklet (kke/AudioBackend.h). Emscripten builds only.
#ifdef __EMSCRIPTEN__
#include "kke/AudioBackend.h"

#include "../../modules/WebAudioOutput.h"

#include <utility>

namespace kke {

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

std::unique_ptr<AudioOutput> makeAudioOutput() { return std::make_unique<WebOutput>(); }
// The browser's microphone is WebMicInput (VoiceModule uses it directly): no generic input here yet.
std::unique_ptr<AudioInput> makeAudioInput() { return nullptr; }

} // namespace kke
#endif
