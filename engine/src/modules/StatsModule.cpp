#include "khy/modules/StatsModule.h"
#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/Profiler.h"
#include "khy/ShadingRate.h"
#include "khy/StallSampler.h"

#include "khy/Gui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <string>
#include <vector>
#include "../ui/ToolPlacement.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"

namespace khy {

namespace tb = ui::icons::tb;

void StatsModule::init(Application& app) {
    m_app = &app;
}

void StatsModule::update(const UpdateContext& ctx) {
    m_lastDt = ctx.dt;
    Profiler::get().setAllocationTracking(m_drawn);
    if (!m_drawn && !m_app->glTier()) m_app->renderer().setShadingRateStatsForPanel(false); // ENG-F06: kept only while shown
    m_drawn = false;

    m_cpuFrameTimesMs.push_back(ctx.dt * 1000.0f);
    if (m_cpuFrameTimesMs.size() > kHistorySize) m_cpuFrameTimesMs.pop_front();

    float gpuMs = m_app->glTier() ? -1.0f : m_app->renderer().lastGpuFrameTimeMs(); // no GPU timer on the GL tier yet
    if (gpuMs >= 0.0f) {
        m_gpuFrameTimesMs.push_back(gpuMs);
        if (m_gpuFrameTimesMs.size() > kHistorySize) m_gpuFrameTimesMs.pop_front();
    }
}

namespace {
void plotWithStats(const char* label, const std::deque<float>& samples, const char* unit, const char* tip) {
    if (samples.empty()) {
        gui::text("%s: (no data yet)", label);
        return;
    }

    std::vector<float> flat(samples.begin(), samples.end());
    float avg = std::accumulate(flat.begin(), flat.end(), 0.0f) / static_cast<float>(flat.size());
    float maxV = *std::max_element(flat.begin(), flat.end());

    gui::text("%s: %.2f %s (avg)  %.2f %s (max)", label, static_cast<double>(avg), unit, static_cast<double>(maxV), unit);
    gui::plotLines(("##" + std::string(label)).c_str(), flat.data(), static_cast<int>(flat.size()),
                      0, nullptr, 0.0f, maxV * 1.2f, glm::vec2(280, 50));
    khy::ui::tip(tip);
}
} // namespace

// Variable-rate shading (ENG-F06): what the 3D pass shades now, and the tiles drawn over the picture.
void StatsModule::shadingRateUi() {
    Renderer& r = m_app->renderer();
    if (m_app->glTier() || !r.shadingRateAvailable()) return;
    gui::separator();
    const ShadingRateParams p = r.shadingRate();
    gui::text("Variable-rate shading: %s, strength %.2f", shadingRateModeName(p.mode), static_cast<double>(p.strength));
    gui::sameLine();
    ui::info("Variable-rate shading: parts of the picture where little changes (flat walls, fast motion) are shaded once for several pixels to save GPU time. Strength 0 to 1: how much it is allowed to save.", "Change it in the game's graphics settings; Off shades every pixel.");
    bool tiles = r.shadingRateTiles();
    if (gui::checkbox("Show shading tiles", &tiles)) r.setShadingRateTiles(tiles);
    ui::tip("Over the picture: yellow tiles shade once per 2 pixels, orange per 2x2, red per 4x4 or more. Two frames late.");
    r.setShadingRateStatsForPanel(true); // the share below; off again when the panel closes (update())
    const Renderer::ShadingRateStats& st = r.shadingRateStats();
    if (p.mode == ShadingRateMode::Off || !st.valid) return;
    gui::text("Shading work left: %.0f%%  (tiles: %.0f%% full, %.0f%% 2x, %.0f%% 4x)", static_cast<double>(st.shaded * 100.0f), static_cast<double>(st.full * 100.0f), static_cast<double>(st.half * 100.0f),
                static_cast<double>(st.quarter * 100.0f));
    gui::sameLine();
    ui::info("Shading work left: how much of the full shading the GPU still does (100% is every pixel). The tiles show how the screen is split: shaded per pixel, per 2 pixels or per 4.");
}

// Drawn with the panel hidden too, so a picture can show them alone (KHY_VRS_TILES=1, shading.rate{tiles=true}).
void StatsModule::renderUiOverlay() {
    if (!m_app || m_app->glTier()) return;
    Renderer& r = m_app->renderer();
    if (!r.shadingRateAvailable() || !r.shadingRateTiles() || r.shadingRate().mode == ShadingRateMode::Off) return;
    const Renderer::ShadingRateStats& st = r.shadingRateStats();
    if (!st.valid || st.tiles.x == 0) return;
    const glm::vec2 display = gui::displaySize();
    const glm::uvec2 render = r.renderSize();
    if (render.x == 0 || render.y == 0) return;
    const float sx = display.x / float(render.x), sy = display.y / float(render.y);
    gui::DrawList dl = gui::backgroundDrawList();
    auto colour = [](uint8_t rate) -> uint32_t {
        const uint32_t bits = shadingrate::log2Width(rate) + shadingrate::log2Height(rate);
        return bits == 0 ? 0u : bits == 1 ? khy::ui::rgba(255, 230, 0, 70) : bits == 2 ? khy::ui::rgba(255, 140, 0, 80) : khy::ui::rgba(255, 30, 30, 90);
    };
    // Runs of the same rate along each row: one rectangle each.
    for (uint32_t y = 0; y < st.tiles.y; ++y) {
        uint32_t x = 0;
        while (x < st.tiles.x) {
            const uint8_t rate = st.rates[size_t(y) * st.tiles.x + x];
            uint32_t end = x + 1;
            while (end < st.tiles.x && st.rates[size_t(y) * st.tiles.x + end] == rate) ++end;
            if (const uint32_t c = colour(rate))
                dl.addRectFilled(glm::vec2(float(x * st.texel.x) * sx, float(y * st.texel.y) * sy),
                                  glm::vec2(float(end * st.texel.x) * sx, float((y + 1) * st.texel.y) * sy), c);
            x = end;
        }
    }
}

// What stalls the event pump (PF6d): khy::StallSampler takes stack samples of a slow SDL_PumpEvents and
// counts them per stack, so the window system, D-Bus or udev part that takes the time has a name.
void StatsModule::stallSamplerUi() {
    StallSampler& sampler = StallSampler::get();
    if (!StallSampler::supported()) return;
    const bool open = gui::collapsingHeader("What stalls the event pump", sampler.enabled() ? gui::TreeNodeFlags::DefaultOpen : 0);
    ui::tip("Which part of the system holds a frame up while the engine reads the window's events.");
    if (!open) return;
    ui::hint("Takes stack samples when SDL's event pump (window system, D-Bus, udev) runs past the limit, and counts them per stack. Off when the limit is 0.");
    float limit = static_cast<float>(sampler.limitMs());
    if (gui::sliderFloat("Limit##stall", &limit, 0.0f, 10.0f, limit > 0.0f ? "%.1f ms" : "off")) sampler.setLimitMs(double(limit));
    if (gui::isItemHovered()) gui::setTooltip("A pump slower than this gets sampled. 1 to 2 ms finds the spikes; 0 turns it off (KHY_STALL_SAMPLE=<ms> does the same at start).");
    gui::text("%d of %d pumps over the limit", sampler.slowScopes(), sampler.watchedScopes());
    gui::sameLine();
    if (ui::button(tb::Trash, "Clear", "Forget the stacks counted so far.")) sampler.clear();
    for (const StallSampler::Stack& st : sampler.stacks(8)) {
        gui::separator();
        if (!st.thread.empty()) gui::text("Meanwhile, thread '%s' in the same library (%d slow pumps):", st.thread.c_str(), st.stalls);
        else gui::text("%d samples, %d slow pumps, worst %.2f ms", st.samples, st.stalls, st.worstMs);
        for (const std::string& f : st.frames) gui::textWrapped("  %s", f.c_str());
    }
}

void StatsModule::renderUi() {
    // Hidden panels (F1) still run ImGui's frame, so this panel was built every frame of a game nobody saw it in:
    // 0.32 ms and 359 allocations a frame in a CB match, and the allocation counting and the shading-rate readback
    // it keeps on stayed on too. Only a shown, open panel is built (m_drawn stays false otherwise).
    if (!m_app || !m_app->panelsVisible()) return;
    placeNextDebugWindow(glm::vec2(10, 10), glm::vec2(320, 0));
    if (!gui::begin(ui::title(tb::Gauge, "Performance").c_str())) {
        gui::end(); // collapsed
        return;
    }

    float fps = m_lastDt > 0.0f ? 1.0f / m_lastDt : 0.0f;
    gui::text("FPS: %.1f", static_cast<double>(fps));
    gui::sameLine();
    ui::info("Frames drawn per second (fps), measured over the last second: 60 or more is smooth.", "The tables below show which module (CPU) and which drawing pass (GPU) takes the most time.");
    gui::separator();

    plotWithStats("CPU frame time", m_cpuFrameTimesMs, "ms",
                  "How long each of the last frames took on the CPU, newest on the right. Flat under 16.7 ms holds 60 fps; a spike is one slow frame (a hitch).");
    gui::spacing();
    plotWithStats("GPU frame time", m_gpuFrameTimesMs, "ms",
                  "How long the graphics card took to draw each of the last frames, newest on the right. Above the CPU line: the picture is what holds the frame rate back.");

    // Where the CPU time goes: every module's calls, timed by Application
    // every frame (khy/Profiler.h), and a capture of them for Perfetto.
    Profiler& profiler = Profiler::get();
    gui::separator();
    gui::text("Modules, CPU (avg / worst of %d frames)", Profiler::kWindow);
    const double frameMs = std::max(0.001, profiler.averageFrameMs());
    // G829 (Windows 1b71ea8cb: ".20 / 426.00 ms", the biggest value ran past its 120 px bar and lost its first digit): the
    // bars are as wide as the widest label of the list, 120 px at least.
    const auto barWidth = [](const std::vector<Profiler::ModuleStat>& list) {
        float w = 120.0f;
        for (const Profiler::ModuleStat& s : list) {
            char label[64];
            std::snprintf(label, sizeof(label), "%.2f / %.2f ms", s.avgMs, s.maxMs);
            w = std::max(w, gui::calcTextSize(label).x + gui::style().framePadding.x * 4.0f);
        }
        return std::ceil(w);
    };
    const std::vector<Profiler::ModuleStat> cpu = profiler.moduleStats(8);
    const float cpuBarW = barWidth(cpu);
    for (const Profiler::ModuleStat& s : cpu) {
        if (s.avgMs < 0.005) break;
        char label[64];
        std::snprintf(label, sizeof(label), "%.2f / %.2f ms", s.avgMs, s.maxMs);
        gui::progressBar(static_cast<float>(std::min(1.0, s.avgMs / frameMs)), glm::vec2(cpuBarW, 0), label);
        gui::sameLine();
        gui::textUnformatted(s.name.c_str());
    }
    // Where the GPU time goes: each engine pass and each module's draw calls, timed on the GPU.
    const std::vector<Profiler::ModuleStat> gpu = profiler.gpuStats(8);
    if (!gpu.empty()) {
        gui::separator();
        gui::text("Passes, GPU (avg / worst of %d frames)", Profiler::kWindow);
        const double gpuFrame = std::max(0.001, static_cast<double>(m_app->glTier() ? 0.0f : m_app->renderer().lastGpuFrameTimeMs()));
        const float gpuBarW = barWidth(gpu);
        for (const Profiler::ModuleStat& s : gpu) {
            if (s.avgMs < 0.005) break;
            char label[64];
            std::snprintf(label, sizeof(label), "%.2f / %.2f ms", s.avgMs, s.maxMs);
            gui::progressBar(static_cast<float>(std::min(1.0, s.avgMs / gpuFrame)), glm::vec2(gpuBarW, 0), label);
            gui::sameLine();
            gui::textUnformatted(s.name.size() > 5 ? s.name.c_str() + 5 : s.name.c_str()); // without "gpu: "
        }
    }
    shadingRateUi();
    // Allocations (counted while this panel is open): a frame's, and the modules that make the most.
    m_drawn = true;
    if (alloc::tracking()) {
        const Profiler::AllocationStat frame = profiler.frameAllocations();
        gui::separator();
        gui::text("Allocations: %.0f a frame (%.1f KB), worst %llu", frame.avgCount, frame.avgBytes / 1024.0,
                    static_cast<unsigned long long>(frame.maxCount));
        gui::sameLine();
        ui::info("Allocations: how often a frame asks the system for new memory, and how much (KB, kilobytes). Each ask costs a little time; a steady game asks for almost none.", "The list below names who asks most: keep their memory between frames instead.");
        for (const Profiler::AllocationStat& a : profiler.moduleAllocations(5)) {
            if (a.avgCount < 0.5) break;
            gui::text("  %6.0f  %8.1f KB  %s", a.avgCount, a.avgBytes / 1024.0, a.name.c_str());
        }
    }
    stallSamplerUi();
    const Profiler::CaptureState capture = profiler.captureState();
    if (capture.active) {
        gui::text("Capturing: %.1f s, %d frames, %zu events", capture.elapsedSeconds, capture.frames, capture.events);
        gui::sameLine();
        ui::info("A timing capture is running: seconds so far, frames recorded and events (timed pieces of work) caught. Stop and save writes it to a file for a timeline viewer.");
        if (ui::button(tb::PlayerStop, "Stop and save", "End the capture now and save it (open it in Perfetto or chrome://tracing).")) {
            std::string error;
            if (profiler.stopCapture(&error)) log::get("Profiler")->info("capture saved to {}\n{}", profiler.lastCapturePath(), profiler.lastCaptureSummary());
            else log::get("Profiler")->warn("capture not saved: {}", error);
        }
    } else {
        if (ui::button(tb::Stopwatch, "Capture 5 s", "Record 5 seconds of timings of every part of a frame to a file.")) {
            Profiler::CaptureOptions options;
            options.seconds = 5.0;
            options.path = Profiler::newCapturePath();
            std::string error;
            if (!profiler.startCapture(options, &error)) log::get("Profiler")->warn("{}", error);
        }
        if (const std::string last = profiler.lastCapturePath(); !last.empty())
            gui::textWrapped("Saved: %s (open it at ui.perfetto.dev)", last.c_str());
    }

    // Real per-draw-call GPU profiling, when VulkanProfiler is actually
    // active — see khy::VulkanDevice::queryGpuProfilerFrameSummary() and
    // docs/HISTORY.md "GPU profiler (VulkanProfiler) integration".
    //
    // DISABLED BY DEFAULT, on purpose: calling this reproducibly
    // segfaults *inside the layer's own compiled code*
    // (vkGetProfilerFrameDataEXT itself, confirmed via gdb backtrace —
    // not in this engine's code, and not a timing issue: it crashes on
    // the very first call regardless of how many frames have already
    // been presented, and regardless of sampling_mode or threading
    // config). The layer's own overlay reads equivalent data and works
    // correctly, proving the layer itself is fine and active — this is
    // specifically about calling this one function from application
    // code in this environment. Root-causing further needs the layer's
    // own debug symbols/source stepping, which is out of scope for a
    // guess-and-check fix. Flip KHY_QUERY_GPU_PROFILER_DATA on locally
    // to re-attempt this once that's understood, or if a newer layer
    // version fixes it — see docs/HISTORY.md for the full incident writeup.
#ifdef KHY_QUERY_GPU_PROFILER_DATA
    ++m_frameCount;
    if (m_frameCount > 3) {
        VulkanDevice::GpuProfilerFrameSummary profilerSummary = m_app->device().queryGpuProfilerFrameSummary();
        if (profilerSummary.valid) {
            gui::spacing();
            gui::separator();
            gui::textColored(glm::vec4(0.6f, 0.9f, 1.0f, 1.0f), "VulkanProfiler (VK_LAYER_PROFILER_unified)");
            gui::text("Frame GPU time: %.2f ms", profilerSummary.frameDurationMs);
            gui::sameLine();
            ui::info("How long the graphics card (GPU) worked on the last frame, in milliseconds. At 60 fps a frame has 16.7 ms in all.");
            gui::text("Draw/dispatch/copy commands this frame: %u", profilerSummary.commandCount);
            gui::sameLine();
            ui::info("Commands the frame sent the GPU: draw something, run a compute job, copy memory. Fewer, bigger commands are faster than many small ones.");

            ++m_framesSinceProfilerLog;
            if (m_framesSinceProfilerLog >= kProfilerLogIntervalFrames) {
                m_framesSinceProfilerLog = 0;
                log::get("GpuProfiler")->info("frame GPU time: {:.2f} ms, {} draw/dispatch/copy commands",
                                               profilerSummary.frameDurationMs, profilerSummary.commandCount);
            }
        }
    }
#endif

    gui::end();
}

} // namespace khy
