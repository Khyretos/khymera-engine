#pragma once

// Hitches named while you play (G355): a frame slower than the limit (16.7 ms, 60 fps, by default) gets one log
// line that says what took the time: the module calls that frame, slowest first, and how much of the frame was
// outside the engine's own work (the GPU, the OS, the window). The developer console's "hitches" switches it on
// ("hitches 33" for a 30 fps limit, "hitches off") and lists the last ones; KHY_HITCH_MS=<ms> switches it on at the
// start. Benchmarks keep their finer rule in khy/BenchRecorder.h; this one is for a normal developer run.

#include "khy/Profiler.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// Frames over a time limit, with what took the time, for the hitches command and the stats panel.
class HitchLog {
public:
    struct Hitch {
        double frameMs = 0.0;
        std::vector<std::pair<std::string, double>> top; // the slowest module calls that frame, ms
        double outsideMs = 0.0;                          // the frame minus every module call
        std::string text;                                // the log line
    };

    double limitMs = 1000.0 / 60.0;
    bool on = false;
    int skipFrames = 30; // the first frames load things: not hitches worth a line
    static constexpr size_t kKept = 20;

    // One frame: its wall time and the module times of that frame (Profiler::moduleStats' lastMs). A Hitch when
    // it was over the limit (and kept for recent()), else nothing.
    const Hitch* frame(double frameMs, const std::vector<Profiler::ModuleStat>& modules) {
        ++m_frames;
        if (!on || m_frames <= skipFrames || frameMs <= limitMs) return nullptr;
        Hitch h;
        h.frameMs = frameMs;
        double sum = 0.0;
        std::vector<std::pair<std::string, double>> calls;
        for (const Profiler::ModuleStat& m : modules) {
            sum += m.lastMs;
            if (m.lastMs >= 0.05) calls.emplace_back(m.name, m.lastMs);
        }
        std::sort(calls.begin(), calls.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        if (calls.size() > 3) calls.resize(3);
        h.top = calls;
        h.outsideMs = std::max(0.0, frameMs - sum);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "hitch %.1f ms (limit %.1f):", frameMs, limitMs);
        h.text = buf;
        const bool outsideMost = h.outsideMs > (calls.empty() ? 0.0 : calls.front().second);
        if (outsideMost) {
            std::snprintf(buf, sizeof(buf), " %.1f ms outside the engine's modules (GPU wait, the OS or the window)", h.outsideMs);
            h.text += buf;
        }
        for (size_t i = 0; i < calls.size(); ++i) {
            std::snprintf(buf, sizeof(buf), "%s %s %.1f ms", (i == 0 && !outsideMost) ? "" : ",", calls[i].first.c_str(), calls[i].second);
            h.text += buf;
        }
        if (!outsideMost && h.outsideMs >= 1.0) {
            std::snprintf(buf, sizeof(buf), ", %.1f ms outside the modules", h.outsideMs);
            h.text += buf;
        }
        m_recent.push_back(std::move(h));
        while (m_recent.size() > kKept) m_recent.pop_front();
        ++m_count;
        return &m_recent.back();
    }

    // The latest hitches, oldest first.
    const std::deque<Hitch>& recent() const { return m_recent; }
    // How many hitches since the log started.
    int count() const { return m_count; }
    void clear() {
        m_recent.clear();
        m_count = 0;
    }

private:
    std::deque<Hitch> m_recent;
    int m_frames = 0;
    int m_count = 0;
};

} // namespace khy
