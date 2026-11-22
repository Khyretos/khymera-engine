#include "kke/modules/StatsModule.h"
#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/Profiler.h"
#include "kke/ShadingRate.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <numeric>
#include <string>
#include <vector>
#include "../ui/ImGuiPlacement.h"
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"

namespace kke {

namespace fa = ui::icons::fa;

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
        ImGui::Text("%s: (no data yet)", label);
        return;
    }

    std::vector<float> flat(samples.begin(), samples.end());
    float avg = std::accumulate(flat.begin(), flat.end(), 0.0f) / static_cast<float>(flat.size());
    float maxV = *std::max_element(flat.begin(), flat.end());

    ImGui::Text("%s: %.2f %s (avg)  %.2f %s (max)", label, static_cast<double>(avg), unit, static_cast<double>(maxV), unit);
    ImGui::PlotLines(("##" + std::string(label)).c_str(), flat.data(), static_cast<int>(flat.size()),
                      0, nullptr, 0.0f, maxV * 1.2f, ImVec2(280, 50));
    kke::ui::tip(tip);
}
} // namespace

// Variable-rate shading (ENG-F06): what the 3D pass shades now, and the tiles drawn over the picture.
void StatsModule::shadingRateUi() {
    Renderer& r = m_app->renderer();
    if (m_app->glTier() || !r.shadingRateAvailable()) return;
    ImGui::Separator();
    const ShadingRateParams p = r.shadingRate();
    ImGui::Text("Variable-rate shading: %s, strength %.2f", shadingRateModeName(p.mode), static_cast<double>(p.strength));
    bool tiles = r.shadingRateTiles();
    if (ImGui::Checkbox("Show shading tiles", &tiles)) r.setShadingRateTiles(tiles);
    ui::tip("Over the picture: yellow tiles shade once per 2 pixels, orange per 2x2, red per 4x4 or more. Two frames late.");
    r.setShadingRateStatsForPanel(true); // the share below; off again when the panel closes (update())
    const Renderer::ShadingRateStats& st = r.shadingRateStats();
    if (p.mode == ShadingRateMode::Off || !st.valid) return;
    ImGui::Text("Shading work left: %.0f%%  (tiles: %.0f%% full, %.0f%% 2x, %.0f%% 4x)", static_cast<double>(st.shaded * 100.0f), static_cast<double>(st.full * 100.0f), static_cast<double>(st.half * 100.0f),
                static_cast<double>(st.quarter * 100.0f));
}

// Drawn with the panel hidden too, so a picture can show them alone (KKE_VRS_TILES=1, shading.rate{tiles=true}).
void StatsModule::renderUiOverlay() {
    if (!m_app || m_app->glTier()) return;
    Renderer& r = m_app->renderer();
    if (!r.shadingRateAvailable() || !r.shadingRateTiles() || r.shadingRate().mode == ShadingRateMode::Off) return;
    const Renderer::ShadingRateStats& st = r.shadingRateStats();
    if (!st.valid || st.tiles.width == 0) return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const VkExtent2D render = r.renderExtent();
    if (render.width == 0 || render.height == 0) return;
    const float sx = display.x / float(render.width), sy = display.y / float(render.height);
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    auto colour = [](uint8_t rate) -> ImU32 {
        const uint32_t bits = shadingrate::log2Width(rate) + shadingrate::log2Height(rate);
        return bits == 0 ? 0u : bits == 1 ? kke::ui::rgba(255, 230, 0, 70) : bits == 2 ? kke::ui::rgba(255, 140, 0, 80) : kke::ui::rgba(255, 30, 30, 90);
    };
    // Runs of the same rate along each row: one rectangle each.
    for (uint32_t y = 0; y < st.tiles.height; ++y) {
        uint32_t x = 0;
        while (x < st.tiles.width) {
            const uint8_t rate = st.rates[size_t(y) * st.tiles.width + x];
            uint32_t end = x + 1;
            while (end < st.tiles.width && st.rates[size_t(y) * st.tiles.width + end] == rate) ++end;
            if (const ImU32 c = colour(rate))
                dl->AddRectFilled(ImVec2(float(x * st.texel.width) * sx, float(y * st.texel.height) * sy),
                                  ImVec2(float(end * st.texel.width) * sx, float((y + 1) * st.texel.height) * sy), c);
            x = end;
        }
    }
}

void StatsModule::renderUi() {
    placeNextDebugWindow(ImVec2(10, 10), ImVec2(320, 0));
    ImGui::Begin(ui::title(fa::Gauge, "Performance").c_str());

    float fps = m_lastDt > 0.0f ? 1.0f / m_lastDt : 0.0f;
    ImGui::Text("FPS: %.1f", static_cast<double>(fps));
    ImGui::Separator();

    plotWithStats("CPU frame time", m_cpuFrameTimesMs, "ms",
                  "How long each of the last frames took on the CPU, newest on the right. Flat under 16.7 ms holds 60 fps; a spike is one slow frame (a hitch).");
    ImGui::Spacing();
    plotWithStats("GPU frame time", m_gpuFrameTimesMs, "ms",
                  "How long the graphics card took to draw each of the last frames, newest on the right. Above the CPU line: the picture is what holds the frame rate back.");

    // Where the CPU time goes: every module's calls, timed by Application
    // every frame (kke/Profiler.h), and a capture of them for Perfetto.
    Profiler& profiler = Profiler::get();
    ImGui::Separator();
    ImGui::Text("Modules, CPU (avg / worst of %d frames)", Profiler::kWindow);
    const double frameMs = std::max(0.001, profiler.averageFrameMs());
    for (const Profiler::ModuleStat& s : profiler.moduleStats(8)) {
        if (s.avgMs < 0.005) break;
        char label[64];
        std::snprintf(label, sizeof(label), "%.2f / %.2f ms", s.avgMs, s.maxMs);
        ImGui::ProgressBar(static_cast<float>(std::min(1.0, s.avgMs / frameMs)), ImVec2(120, 0), label);
        ImGui::SameLine();
        ImGui::TextUnformatted(s.name.c_str());
    }
    // Where the GPU time goes: each engine pass and each module's draw calls, timed on the GPU.
    const std::vector<Profiler::ModuleStat> gpu = profiler.gpuStats(8);
    if (!gpu.empty()) {
        ImGui::Separator();
        ImGui::Text("Passes, GPU (avg / worst of %d frames)", Profiler::kWindow);
        const double gpuFrame = std::max(0.001, static_cast<double>(m_app->glTier() ? 0.0f : m_app->renderer().lastGpuFrameTimeMs()));
        for (const Profiler::ModuleStat& s : gpu) {
            if (s.avgMs < 0.005) break;
            char label[64];
            std::snprintf(label, sizeof(label), "%.2f / %.2f ms", s.avgMs, s.maxMs);
            ImGui::ProgressBar(static_cast<float>(std::min(1.0, s.avgMs / gpuFrame)), ImVec2(120, 0), label);
            ImGui::SameLine();
            ImGui::TextUnformatted(s.name.size() > 5 ? s.name.c_str() + 5 : s.name.c_str()); // without "gpu: "
        }
    }
    shadingRateUi();
    // Allocations (counted while this panel is open): a frame's, and the modules that make the most.
    m_drawn = true;
    if (alloc::tracking()) {
        const Profiler::AllocationStat frame = profiler.frameAllocations();
        ImGui::Separator();
        ImGui::Text("Allocations: %.0f a frame (%.1f KB), worst %llu", frame.avgCount, frame.avgBytes / 1024.0,
                    static_cast<unsigned long long>(frame.maxCount));
        for (const Profiler::AllocationStat& a : profiler.moduleAllocations(5)) {
            if (a.avgCount < 0.5) break;
            ImGui::Text("  %6.0f  %8.1f KB  %s", a.avgCount, a.avgBytes / 1024.0, a.name.c_str());
        }
    }
    const Profiler::CaptureState capture = profiler.captureState();
    if (capture.active) {
        ImGui::Text("Capturing: %.1f s, %d frames, %zu events", capture.elapsedSeconds, capture.frames, capture.events);
        if (ui::button(fa::Stop, "Stop and save", "End the capture now and save it (open it in Perfetto or chrome://tracing).")) {
            std::string error;
            if (profiler.stopCapture(&error)) log::get("Profiler")->info("capture saved to {}\n{}", profiler.lastCapturePath(), profiler.lastCaptureSummary());
            else log::get("Profiler")->warn("capture not saved: {}", error);
        }
    } else {
        if (ui::button(fa::Stopwatch, "Capture 5 s", "Record 5 seconds of timings of every part of a frame to a file.")) {
            Profiler::CaptureOptions options;
            options.seconds = 5.0;
            options.path = Profiler::newCapturePath();
            std::string error;
            if (!profiler.startCapture(options, &error)) log::get("Profiler")->warn("{}", error);
        }
        if (const std::string last = profiler.lastCapturePath(); !last.empty())
            ImGui::TextWrapped("Saved: %s (open it at ui.perfetto.dev)", last.c_str());
    }

    // Real per-draw-call GPU profiling, when VulkanProfiler is actually
    // active — see kke::VulkanDevice::queryGpuProfilerFrameSummary() and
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
    // guess-and-check fix. Flip KKE_QUERY_GPU_PROFILER_DATA on locally
    // to re-attempt this once that's understood, or if a newer layer
    // version fixes it — see docs/HISTORY.md for the full incident writeup.
#ifdef KKE_QUERY_GPU_PROFILER_DATA
    ++m_frameCount;
    if (m_frameCount > 3) {
        VulkanDevice::GpuProfilerFrameSummary profilerSummary = m_app->device().queryGpuProfilerFrameSummary();
        if (profilerSummary.valid) {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.6f, 0.9f, 1.0f, 1.0f), "VulkanProfiler (VK_LAYER_PROFILER_unified)");
            ImGui::Text("Frame GPU time: %.2f ms", profilerSummary.frameDurationMs);
            ImGui::Text("Draw/dispatch/copy commands this frame: %u", profilerSummary.commandCount);

            ++m_framesSinceProfilerLog;
            if (m_framesSinceProfilerLog >= kProfilerLogIntervalFrames) {
                m_framesSinceProfilerLog = 0;
                log::get("GpuProfiler")->info("frame GPU time: {:.2f} ms, {} draw/dispatch/copy commands",
                                               profilerSummary.frameDurationMs, profilerSummary.commandCount);
            }
        }
    }
#endif

    ImGui::End();
}

} // namespace kke
