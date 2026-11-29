#include "khy/modules/WebMicInput.h"

#ifdef __EMSCRIPTEN__

#include <emscripten/em_js.h>

#include <algorithm>

// clang-format off
EM_JS(int, khy_web_mic_open, (int rate, uint32_t ring, uint32_t write, uint32_t overruns, uint32_t state, uint32_t frames), {
    const Ctx = globalThis.AudioContext || globalThis.webkitAudioContext;
    const media = globalThis.navigator && navigator.mediaDevices;
    if (!Ctx || !globalThis.AudioWorkletNode || !media || !media.getUserMedia) return 0;
    let ctx;
    try { ctx = new Ctx({ sampleRate: rate, latencyHint: 'interactive' }); }
    catch (e) { ctx = new Ctx({ latencyHint: 'interactive' }); }
    // Mono, resampled to `rate` (linear: speech, and most contexts already run at 48 kHz).
    const code = `class KhyIn extends AudioWorkletProcessor {
      constructor(o) {
        super();
        const p = o.processorOptions;
        this.ring = new Float32Array(p.memory, p.ring, p.frames);
        this.write = new Uint32Array(p.memory, p.write, 1);
        this.over = new Uint32Array(p.memory, p.overruns, 1);
        this.mask = p.frames - 1;
        this.step = sampleRate / p.rate;
        this.pos = 0; this.last = 0;
      }
      process(inputs) {
        const ch = inputs[0];
        if (!ch || !ch.length) return true;
        const n = ch[0].length, k = ch.length;
        let w = Atomics.load(this.write, 0);
        for (; this.pos < n; this.pos += this.step) {
          const i = Math.floor(this.pos), f = this.pos - i;
          let a = 0, b = 0;
          for (let c = 0; c < k; c++) { a += i > 0 ? ch[c][i - 1] : this.last; b += ch[c][i]; }
          this.ring[w & this.mask] = (a + (b - a) * f) / k;
          w = (w + 1) >>> 0;
        }
        this.pos -= n;
        let l = 0; for (let c = 0; c < k; c++) l += ch[c][n - 1];
        this.last = l / k;
        Atomics.store(this.write, 0, w);
        return true;
      }
    }
    registerProcessor('khy-in', KhyIn);`;
    const s = { ctx: ctx, node: null, src: null, stream: null };
    Module.khyMic = s;
    const flag = new Int32Array(HEAPU8.buffer, state, 1);
    const url = URL.createObjectURL(new Blob([code], { type: 'text/javascript' }));
    const constraints = { audio: { channelCount: 1, echoCancellation: false, noiseSuppression: false, autoGainControl: true } };
    Promise.all([ctx.audioWorklet.addModule(url), media.getUserMedia(constraints)]).then((r) => {
        if (Module.khyMic !== s) { r[1].getTracks().forEach((t) => t.stop()); return; } // stopped meanwhile
        s.stream = r[1];
        s.src = ctx.createMediaStreamSource(s.stream);
        s.node = new AudioWorkletNode(ctx, 'khy-in', {
            numberOfInputs: 1, numberOfOutputs: 0,
            processorOptions: { memory: HEAPU8.buffer, ring: ring, write: write, overruns: overruns, frames: frames, rate: rate }
        });
        s.src.connect(s.node);
        Atomics.store(flag, 0, 1);
    }).catch((e) => {
        console.warn('[voice] no microphone: ' + e);
        Atomics.store(flag, 0, -1);
    });
    // Like the sound out: the context runs after the player's first click or key.
    const events = ['pointerdown', 'keydown', 'touchend', 'click'];
    const resume = () => {
        if (ctx.state === 'running' || ctx.state === 'closed') { events.forEach((t) => window.removeEventListener(t, resume, true)); return; }
        ctx.resume();
    };
    events.forEach((t) => window.addEventListener(t, resume, true));
    resume();
    return 1;
});

EM_JS(void, khy_web_mic_close, (), {
    const s = Module.khyMic;
    if (!s) return;
    Module.khyMic = null;
    try {
        if (s.node) s.node.disconnect();
        if (s.src) s.src.disconnect();
        if (s.stream) s.stream.getTracks().forEach((t) => t.stop());
        s.ctx.close();
    } catch (e) {}
});
// clang-format on

namespace khy {

bool WebMicInput::start(int sampleRate, std::string* error) {
    stop();
    m_shared = std::make_unique<Shared>();
    Shared& s = *m_shared;
    auto addr = [](const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); };
    if (!khy_web_mic_open(sampleRate, addr(s.ring), addr(&s.write), addr(&s.overruns), addr(&s.state), kRingFrames)) {
        if (error) *error = "this browser has no microphone access here (getUserMedia needs https or localhost)";
        m_shared.reset();
        return false;
    }
    return true;
}

void WebMicInput::stop() {
    if (!m_shared) return;
    khy_web_mic_close();
    m_shared.reset();
}

void WebMicInput::drain(const std::function<void(const float*, size_t)>& take) {
    if (!m_shared) return;
    Shared& s = *m_shared;
    const uint32_t write = s.write.load(std::memory_order_acquire);
    uint32_t read = s.read.load(std::memory_order_relaxed);
    if (write - read > kRingFrames) { // the game didn't look for a while: keep the newest
        s.overruns.fetch_add(1, std::memory_order_relaxed);
        read = write - kRingFrames;
    }
    while (read != write) {
        const uint32_t at = read & (kRingFrames - 1);
        const uint32_t n = std::min(write - read, kRingFrames - at);
        take(&s.ring[at], n);
        read += n;
    }
    s.read.store(read, std::memory_order_relaxed);
}

std::string WebMicInput::state() const {
    if (!m_shared) return "off";
    const int32_t v = m_shared->state.load(std::memory_order_relaxed);
    return v > 0 ? "on" : v < 0 ? "refused" : "asking";
}

} // namespace khy

#endif
