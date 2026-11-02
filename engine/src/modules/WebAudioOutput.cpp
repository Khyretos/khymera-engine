#include "WebAudioOutput.h"

#ifdef __EMSCRIPTEN__

#include <emscripten/em_js.h>

#include <algorithm>
#include <chrono>
#include <vector>

// Builds the AudioContext and the worklet that reads the ring. The
// processor gets the game's memory (a SharedArrayBuffer: the page is
// cross-origin isolated for threads anyway) and the ring's addresses in it.
// The page may only start sound after a click, tap or key press, so the
// context is resumed on the first one (miniaudio only listened for clicks
// and taps: a player on the keyboard never heard anything).
// clang-format off
EM_JS(int, kke_web_audio_open, (int sampleRate, uint32_t ring, uint32_t write, uint32_t read, uint32_t underruns, uint32_t frames), {
    const Ctx = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!Ctx || !globalThis.AudioWorkletNode) return 0;
    let ctx;
    try { ctx = new Ctx({ sampleRate: sampleRate, latencyHint: 'interactive' }); }
    catch (e) { ctx = new Ctx({ latencyHint: 'interactive' }); }
    const code = `class KkeOut extends AudioWorkletProcessor {
      constructor(o) {
        super();
        const p = o.processorOptions;
        this.ring = new Float32Array(p.memory, p.ring, p.frames * 2);
        this.write = new Uint32Array(p.memory, p.write, 1);
        this.read = new Uint32Array(p.memory, p.read, 1);
        this.under = new Uint32Array(p.memory, p.underruns, 1);
        this.mask = p.frames - 1;
      }
      process(inputs, outputs) {
        const l = outputs[0][0], r = outputs[0][1] || outputs[0][0], n = l.length;
        const at = Atomics.load(this.read, 0);
        const take = Math.min((Atomics.load(this.write, 0) - at) >>> 0, n);
        for (let i = 0; i < take; i++) { const k = ((at + i) & this.mask) * 2; l[i] = this.ring[k]; r[i] = this.ring[k + 1]; }
        for (let i = take; i < n; i++) { l[i] = 0; r[i] = 0; }
        if (take < n) Atomics.add(this.under, 0, 1);
        Atomics.store(this.read, 0, (at + take) >>> 0);
        return true;
      }
    }
    registerProcessor('kke-out', KkeOut);`;
    const url = URL.createObjectURL(new Blob([code], { type: 'text/javascript' }));
    const state = { ctx: ctx, node: null, ring: ring, frames: frames, write: write, read: read, underruns: underruns };
    Module.kkeAudio = state;
    ctx.audioWorklet.addModule(url).then(() => {
        state.node = new AudioWorkletNode(ctx, 'kke-out', {
            numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2],
            processorOptions: { memory: HEAPU8.buffer, ring: ring, write: write, read: read, underruns: underruns, frames: frames }
        });
        state.node.connect(ctx.destination);
    }).catch((e) => console.warn('[audio] the AudioWorklet could not start: ' + e));
    const events = ['pointerdown', 'keydown', 'touchend', 'click'];
    const resume = () => {
        if (ctx.state === 'running' || ctx.state === 'closed') { events.forEach((t) => window.removeEventListener(t, resume, true)); return; }
        ctx.resume();
    };
    events.forEach((t) => window.addEventListener(t, resume, true));
    return 1;
});

EM_JS(void, kke_web_audio_close, (), {
    const s = Module.kkeAudio;
    if (!s) return;
    try { if (s.node) s.node.disconnect(); s.ctx.close(); } catch (e) {}
    Module.kkeAudio = null;
});
// clang-format on

namespace kke {

bool WebAudioOutput::start(int sampleRate, Render render, std::string* error) {
    stop();
    m_shared = std::make_unique<Shared>();
    m_render = std::move(render);
    m_sampleRate = sampleRate;
    Shared& s = *m_shared;
    auto addr = [](const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); };
    if (!kke_web_audio_open(sampleRate, addr(s.ring), addr(&s.write), addr(&s.read), addr(&s.underruns), kRingFrames)) {
        if (error) *error = "this browser has no AudioWorklet";
        m_shared.reset();
        return false;
    }
    m_running = true;
    m_thread = std::thread([this] { run(); });
    return true;
}

void WebAudioOutput::stop() {
    if (!m_running.exchange(false)) return;
    if (m_thread.joinable()) m_thread.join();
    kke_web_audio_close();
    m_shared.reset();
}

uint32_t WebAudioOutput::underruns() const { return m_shared ? m_shared->underruns.load(std::memory_order_relaxed) : 0; }

void WebAudioOutput::run() {
    using Clock = std::chrono::steady_clock;
    Shared& s = *m_shared;
    constexpr uint32_t kChunk = 256;
    std::vector<float> block(kChunk * 2);
    uint32_t lastRead = s.read.load();
    Clock::time_point lastMove = Clock::now(), lastDrain = Clock::now();
    while (m_running.load(std::memory_order_relaxed)) {
        const uint32_t read = s.read.load(std::memory_order_acquire);
        const Clock::time_point now = Clock::now();
        if (read != lastRead) {
            lastRead = read;
            lastMove = now;
        }
        if (now - lastMove > std::chrono::milliseconds(100)) {
            // The browser isn't playing (no click yet, or the tab is in the
            // background): mix on at real time and drop it, so sounds end
            // when they should and nothing old plays once it starts.
            const double seconds = std::chrono::duration<double>(now - lastDrain).count();
            int frames = std::min(int(seconds * m_sampleRate), m_sampleRate / 4);
            lastDrain = now;
            for (; frames > 0; frames -= int(kChunk)) m_render(block.data(), std::min(frames, int(kChunk)));
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        lastDrain = now;
        uint32_t write = s.write.load(std::memory_order_relaxed);
        while (write - read < kAheadFrames) {
            const uint32_t at = write & (kRingFrames - 1);
            const uint32_t n = std::min(kChunk, kRingFrames - at); // up to the ring's end
            m_render(&s.ring[at * 2], int(n));
            write += n;
            s.write.store(write, std::memory_order_release);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

} // namespace kke

#endif
