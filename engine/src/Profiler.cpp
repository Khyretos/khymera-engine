#include "kke/Profiler.h"
#include "kke/UserData.h"

#include "kke/Log.h"


#include <algorithm>
#include <cstdlib>
#include <new>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <system_error>
#include <fstream>
#include <thread>
#include <string>
#include <string_view>

#if KKE_HAS_TRACY
#include <deque>
#include <mutex>
#include <tracy/TracyC.h>
#endif

namespace kke {

namespace {

std::atomic<uint64_t> g_serials{ 1 };

// One thread's cached buffer for one profiler (tests make several).
struct ThreadCache {
    uint64_t serial = 0;
    void* buffer = nullptr;
};
thread_local ThreadCache t_cache;

void appendEscaped(std::string& out, const std::string& s) {
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                out += buf;
            } else {
                out += c;
            }
        }
    }
}

std::string num(double v) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.3f", v);
    return buf;
}

} // namespace

Profiler& Profiler::get() {
    static Profiler instance;
    return instance;
}

Profiler::Profiler() : m_epoch(std::chrono::steady_clock::now()), m_serial(g_serials.fetch_add(1)) {}

Profiler::~Profiler() = default;

Stopwatch::Stopwatch() : m_start(std::chrono::steady_clock::now()) {}

double Stopwatch::ms() const { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count(); }

double Stopwatch::lapMs() {
    const auto now = std::chrono::steady_clock::now();
    const double lap = std::chrono::duration<double, std::milli>(now - m_start).count();
    m_start = now;
    return lap;
}

double Profiler::nowUs() const {
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - m_epoch).count();
}

uint32_t Profiler::intern(std::string_view name) {
    std::lock_guard lock(m_namesMutex);
    const std::string key(name);
    if (auto it = m_ids.find(key); it != m_ids.end()) return it->second;
    const uint32_t id = static_cast<uint32_t>(m_names.size());
    m_names.push_back(key);
    m_ids.emplace(key, id);
    return id;
}

uint32_t Profiler::moduleZone(const char* module, const char* stage) {
    {
        std::lock_guard lock(m_namesMutex);
        if (auto it = m_moduleIds.find({ module, stage }); it != m_moduleIds.end()) return it->second;
    }
    const uint32_t id = intern(std::string(module) + "." + stage);
    std::lock_guard lock(m_namesMutex);
    m_moduleIds[{ module, stage }] = id;
    return id;
}

std::string Profiler::name(uint32_t id) const {
    std::lock_guard lock(m_namesMutex);
    return id < m_names.size() ? m_names[id] : std::string("?");
}

Profiler::ThreadBuffer& Profiler::threadBuffer() {
    if (t_cache.serial == m_serial) return *static_cast<ThreadBuffer*>(t_cache.buffer);
    std::lock_guard lock(m_buffersMutex);
    auto& slot = m_byThread[std::this_thread::get_id()];
    if (!slot) {
        slot = std::make_shared<ThreadBuffer>();
        slot->thread = m_nextThread.fetch_add(1);
        slot->name = "thread " + std::to_string(slot->thread);
        m_buffers.push_back(slot);
    }
    t_cache.serial = m_serial;
    t_cache.buffer = slot.get();
    return *slot;
}

void Profiler::nameThisThread(std::string_view name) {
    ThreadBuffer& b = threadBuffer();
    std::lock_guard lock(b.mutex);
    b.name = std::string(name);
}

void Profiler::push(const Event& e) {
    if (m_eventCount.fetch_add(1, std::memory_order_relaxed) >= m_maxEvents.load(std::memory_order_relaxed)) {
        m_dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ThreadBuffer& b = threadBuffer();
    std::lock_guard lock(b.mutex);
    Event copy = e;
    copy.thread = b.thread;
    b.events.push_back(copy);
}

void Profiler::zone(uint32_t id, double startUs, double durUs) {
    if (!capturing() || startUs < m_captureStartUs.load(std::memory_order_relaxed)) return;
    push({ Event::Zone, id, 0, startUs, durUs });
}

void Profiler::counter(uint32_t id, double value) {
    if (!capturing()) return;
    push({ Event::Counter, id, 0, nowUs(), value });
}

Profiler::ThreadBuffer& Profiler::gpuTrack() {
    std::lock_guard lock(m_buffersMutex);
    if (!m_gpuTrack) {
        m_gpuTrack = std::make_shared<ThreadBuffer>();
        m_gpuTrack->thread = m_nextThread.fetch_add(1);
        m_gpuTrack->name = "GPU";
        m_buffers.push_back(m_gpuTrack);
    }
    return *m_gpuTrack;
}

void Profiler::gpuZone(uint32_t id, double startUs, double durUs) {
    if (!capturing() || startUs < m_captureStartUs.load(std::memory_order_relaxed)) return;
    if (m_eventCount.fetch_add(1, std::memory_order_relaxed) >= m_maxEvents.load(std::memory_order_relaxed)) {
        m_dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    ThreadBuffer& b = gpuTrack();
    std::lock_guard lock(b.mutex);
    b.events.push_back({ Event::GpuZone, id, b.thread, startUs, durUs });
}

#if KKE_HAS_TRACY
namespace {
// Tracy keeps pointers to a zone's source location and a plot's name, so they
// live here for the whole run, one per interned name.
std::mutex g_tracyMutex;
std::deque<std::string> g_tracyNames;
std::deque<___tracy_source_location_data> g_tracyLocations;
std::vector<const ___tracy_source_location_data*> g_tracyById;

const ___tracy_source_location_data* tracyLocation(const Profiler& p, uint32_t id) {
    std::lock_guard lock(g_tracyMutex);
    if (id < g_tracyById.size() && g_tracyById[id]) return g_tracyById[id];
    if (id >= g_tracyById.size()) g_tracyById.resize(id + 1, nullptr);
    const std::string& name = g_tracyNames.emplace_back(p.name(id));
    g_tracyLocations.push_back({ name.c_str(), name.c_str(), "kke", 0, 0 });
    g_tracyById[id] = &g_tracyLocations.back();
    return g_tracyById[id];
}
} // namespace

Profiler::TracyZone Profiler::tracyBegin(uint32_t id) {
    if (this != &get()) return {};
    const TracyCZoneCtx ctx = ___tracy_emit_zone_begin(tracyLocation(*this, id), 1);
    return { ctx.id, ctx.active, ctx.connectionId };
}

void Profiler::tracyEnd(TracyZone zone) {
    if (zone.active) ___tracy_emit_zone_end(TracyCZoneCtx{ zone.id, zone.active, zone.connection });
}
#else
Profiler::TracyZone Profiler::tracyBegin(uint32_t) { return {}; }
void Profiler::tracyEnd(TracyZone) {}
#endif

void Profiler::addGpuTime(uint32_t id, double ms) { m_gpuRolling[id].frameTotal += ms; }

std::vector<Profiler::ModuleStat> Profiler::gpuStats(size_t limit) const { return rollingStats(m_gpuRolling, limit); }

void Profiler::setAllocationTracking(bool wanted) {
    m_allocWanted = wanted;
    updateAllocationTracking();
}

void Profiler::updateAllocationTracking() {
    static const bool fromEnv = [] {
        const char* v = std::getenv("KKE_ALLOC_STATS");
        return v && *v && *v != '0';
    }();
    // Only the process-wide profiler drives the switch (tests make their own).
    if (this == &get()) alloc::setTracking(m_allocWanted || capturing() || fromEnv);
}

void Profiler::addModuleAllocations(uint32_t id, uint64_t count, uint64_t bytes) {
    m_allocCount[id].frameTotal += static_cast<double>(count);
    m_allocBytes[id].frameTotal += static_cast<double>(bytes);
}

namespace {
void roll(auto& r) {
    r.ring[r.next] = r.frameTotal;
    r.next = (r.next + 1) % Profiler::kWindow;
    r.filled = std::min(r.filled + 1, Profiler::kWindow);
    r.last = r.frameTotal;
    r.frameTotal = 0.0;
}
double average(const auto& r) {
    double sum = 0.0;
    for (int i = 0; i < r.filled; ++i) sum += r.ring[i];
    return r.filled ? sum / r.filled : 0.0;
}
double worst(const auto& r) {
    double w = 0.0;
    for (int i = 0; i < r.filled; ++i) w = std::max(w, r.ring[i]);
    return w;
}
} // namespace

Profiler::AllocationStat Profiler::frameAllocations() const {
    AllocationStat a;
    a.name = "frame";
    a.avgCount = average(m_frameAllocCount);
    a.avgBytes = average(m_frameAllocBytes);
    a.maxCount = static_cast<uint64_t>(worst(m_frameAllocCount));
    return a;
}

std::vector<Profiler::AllocationStat> Profiler::moduleAllocations(size_t limit) const {
    std::vector<AllocationStat> out;
    for (const auto& [id, r] : m_allocCount) {
        if (r.filled == 0) continue;
        AllocationStat a;
        a.name = name(id);
        a.avgCount = average(r);
        a.maxCount = static_cast<uint64_t>(worst(r));
        if (auto it = m_allocBytes.find(id); it != m_allocBytes.end()) a.avgBytes = average(it->second);
        if (a.maxCount == 0) continue;
        out.push_back(std::move(a));
    }
    std::sort(out.begin(), out.end(), [](const AllocationStat& a, const AllocationStat& b) { return a.avgCount > b.avgCount; });
    if (out.size() > limit) out.resize(limit);
    return out;
}

void Profiler::addModuleTime(uint32_t id, double ms) {
    m_rolling[id].frameTotal += ms;
    if (capturing()) {
        const double end = nowUs();
        zone(id, end - ms * 1000.0, ms * 1000.0);
    }
}

void Profiler::endFrame(double frameMs) {
    for (auto& [id, r] : m_rolling) roll(r);
    for (auto& [id, r] : m_gpuRolling) roll(r);
    for (auto& [id, r] : m_allocCount) roll(r);
    for (auto& [id, r] : m_allocBytes) roll(r);
    {
        const alloc::Counts now = alloc::total();
        const bool on = alloc::tracking();
        m_frameAllocCount.frameTotal = on ? static_cast<double>(now.count - m_lastAllocCount) : 0.0;
        m_frameAllocBytes.frameTotal = on ? static_cast<double>(now.bytes - m_lastAllocBytes) : 0.0;
        m_lastAllocCount = now.count;
        m_lastAllocBytes = now.bytes;
        if (on && capturing()) {
            const uint32_t count = intern("allocations / frame"), kb = intern("allocated KB / frame"); // per profiler, not static
            counter(count, m_frameAllocCount.frameTotal);
            counter(kb, m_frameAllocBytes.frameTotal / 1024.0);
        }
        roll(m_frameAllocCount);
        roll(m_frameAllocBytes);
    }
#if KKE_HAS_TRACY
    if (this == &get()) {
        ___tracy_emit_frame_mark(nullptr);
        ___tracy_emit_plot("frame ms", frameMs);
        if (alloc::tracking()) ___tracy_emit_plot("allocations / frame", m_frameAllocCount.last);
        // GPU time per pass as plots: Tracy's own GPU timeline needs its own
        // query pool, so this reuses the renderer's timestamps instead.
        for (const auto& [id, r] : m_gpuRolling) ___tracy_emit_plot(tracyLocation(*this, id)->name, r.last);
    }
#endif
    m_frameRing[m_frameNext] = frameMs;
    m_frameNext = (m_frameNext + 1) % kWindow;
    m_frameFilled = std::min(m_frameFilled + 1, kWindow);

    if (!capturing()) return;
    std::function<void(Profiler&)> source;
    {
        std::lock_guard lock(m_captureMutex);
        source = m_counterSource;
    }
    if (source) source(*this);
    push({ Event::Frame, 0, 0, nowUs(), frameMs });
    bool done = false;
    {
        std::lock_guard lock(m_captureMutex);
        ++m_capturedFrames;
        done = (m_options.frames > 0 && m_capturedFrames >= m_options.frames) ||
               (m_options.seconds > 0.0 && (nowUs() - m_captureStartUs.load()) / 1e6 >= m_options.seconds);
    }
    if (done) {
        std::string error;
        if (!stopCapture(&error)) log::get("Profiler")->warn("capture not saved: {}", error);
        else log::get("Profiler")->info("capture saved to {}\n{}", lastCapturePath(), lastCaptureSummary());
    }
}

std::vector<Profiler::ModuleStat> Profiler::moduleStats(size_t limit) const { return rollingStats(m_rolling, limit); }

std::vector<Profiler::ModuleStat> Profiler::rollingStats(const std::unordered_map<uint32_t, Rolling>& rolling, size_t limit) const {
    std::vector<ModuleStat> out;
    for (const auto& [id, r] : rolling) {
        if (r.filled == 0) continue;
        ModuleStat s;
        s.name = name(id);
        s.avgMs = average(r);
        s.maxMs = worst(r);
        s.lastMs = r.last;
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](const ModuleStat& a, const ModuleStat& b) { return a.avgMs > b.avgMs; });
    if (out.size() > limit) out.resize(limit);
    return out;
}

double Profiler::averageFrameMs() const {
    if (m_frameFilled == 0) return 0.0;
    double sum = 0.0;
    for (int i = 0; i < m_frameFilled; ++i) sum += m_frameRing[i];
    return sum / m_frameFilled;
}

double Profiler::lastFrameMs() const { return m_frameFilled == 0 ? 0.0 : m_frameRing[(m_frameNext + kWindow - 1) % kWindow]; }

double Profiler::worstFrameMs() const {
    double worst = 0.0;
    for (int i = 0; i < m_frameFilled; ++i) worst = std::max(worst, m_frameRing[i]);
    return worst;
}

bool Profiler::parseEnvCapture(std::string_view text, CaptureOptions& out, int& startFrame) {
    auto allDigits = [](std::string_view v) { return !v.empty() && v.find_first_not_of("0123456789") == std::string_view::npos; };
    auto number = [](std::string_view v) {
        int n = 0;
        for (const char c : v) n = std::min(n * 10 + (c - '0'), 10000000);
        return n;
    };
    std::string_view path = text;
    startFrame = 0;
    out.frames = 600;
    if (const size_t at = path.rfind('@'); at != std::string_view::npos && allDigits(path.substr(at + 1))) {
        startFrame = number(path.substr(at + 1));
        path = path.substr(0, at);
    }
    // A colon followed only by digits is the frame count ("C:\\x.json" keeps its drive letter).
    if (const size_t colon = path.rfind(':'); colon != std::string_view::npos && allDigits(path.substr(colon + 1))) {
        out.frames = std::max(1, number(path.substr(colon + 1)));
        path = path.substr(0, colon);
    }
    out.path = std::string(path);
    return !out.path.empty();
}

bool Profiler::startCapture(const CaptureOptions& options, std::string* error) {
    std::lock_guard lock(m_captureMutex);
    if (capturing()) {
        if (error) *error = "a capture is already running";
        return false;
    }
    {
        std::lock_guard buffers(m_buffersMutex);
        for (auto& b : m_buffers) {
            std::lock_guard each(b->mutex);
            b->events.clear();
        }
    }
    m_options = options;
    m_maxEvents = options.maxEvents;
    m_eventCount = 0;
    m_dropped = 0;
    m_capturedFrames = 0;
    m_captureStartUs = nowUs();
    m_capturing.store(true, std::memory_order_release);
    updateAllocationTracking();
    return true;
}

std::vector<Profiler::Event> Profiler::collect() const {
    std::vector<Event> all;
    std::lock_guard buffers(m_buffersMutex);
    for (const auto& b : m_buffers) {
        std::lock_guard each(b->mutex);
        all.insert(all.end(), b->events.begin(), b->events.end());
    }
    return all;
}

bool Profiler::stopCapture(std::string* error) {
    std::lock_guard lock(m_captureMutex);
    if (!capturing()) {
        if (error) *error = "no capture is running";
        return false;
    }
    m_capturing.store(false, std::memory_order_release);
    updateAllocationTracking();
    const double endUs = nowUs();
    std::vector<Event> events = collect();
    {
        std::lock_guard buffers(m_buffersMutex);
        for (auto& b : m_buffers) {
            std::lock_guard each(b->mutex);
            b->events.clear();
        }
    }

    // The per-zone table.
    std::map<uint32_t, std::vector<double>> durations;
    for (const Event& e : events)
        if (e.kind == Event::Zone || e.kind == Event::GpuZone) durations[e.id].push_back(e.durUs / 1000.0);
    m_lastZones.clear();
    for (auto& [id, d] : durations) {
        ZoneSummary z;
        z.name = name(id);
        z.calls = d.size();
        std::sort(d.begin(), d.end());
        for (double v : d) z.totalMs += v;
        z.avgMs = z.totalMs / static_cast<double>(d.size());
        z.p95Ms = d[std::min(d.size() - 1, static_cast<size_t>(static_cast<double>(d.size()) * 0.95))];
        z.maxMs = d.back();
        m_lastZones.push_back(std::move(z));
    }
    std::sort(m_lastZones.begin(), m_lastZones.end(), [](const ZoneSummary& a, const ZoneSummary& b) { return a.totalMs > b.totalMs; });
    std::string text;
    char line[160];
    std::snprintf(line, sizeof(line), "%-34s %8s %9s %8s %8s %8s\n", "zone", "calls", "total ms", "avg", "p95", "max");
    text += line;
    for (size_t i = 0; i < m_lastZones.size() && i < 10; ++i) {
        const ZoneSummary& z = m_lastZones[i];
        std::snprintf(line, sizeof(line), "%-34.34s %8llu %9.2f %8.3f %8.3f %8.3f\n", z.name.c_str(),
                      static_cast<unsigned long long>(z.calls), z.totalMs, z.avgMs, z.p95Ms, z.maxMs);
        text += line;
    }
    // Heap allocations a frame, and who makes them (counted while a capture runs): the last 120 frames' average.
    if (const AllocationStat frame = frameAllocations(); frame.avgCount > 0.0) {
        std::snprintf(line, sizeof(line), "allocations a frame: %.0f average (%.1f KB), worst %llu\n", frame.avgCount, frame.avgBytes / 1024.0,
                      static_cast<unsigned long long>(frame.maxCount));
        text += line;
        for (const AllocationStat& a : moduleAllocations(8)) {
            std::snprintf(line, sizeof(line), "  %-32.32s %8.0f a frame %9.1f KB\n", a.name.c_str(), a.avgCount, a.avgBytes / 1024.0);
            text += line;
        }
    }
    m_lastSummary = text;

    m_lastJson = buildJson(events, endUs);
    m_lastPath = m_options.path;
    if (!m_options.path.empty()) {
        std::ofstream file(m_options.path, std::ios::binary | std::ios::trunc);
        if (!file) {
            if (error) *error = "can't write " + m_options.path;
            return false;
        }
        file << m_lastJson;
        if (!file.good()) {
            if (error) *error = "writing " + m_options.path + " failed";
            return false;
        }
    }
    return true;
}

void Profiler::setCounterSource(std::function<void(Profiler&)> source) {
    std::lock_guard lock(m_captureMutex);
    m_counterSource = std::move(source);
}

Profiler::CaptureState Profiler::captureState() const {
    std::lock_guard lock(m_captureMutex);
    CaptureState s;
    s.active = capturing();
    s.path = m_options.path;
    s.elapsedSeconds = s.active ? (nowUs() - m_captureStartUs.load()) / 1e6 : 0.0;
    s.frames = m_capturedFrames;
    s.events = std::min(m_eventCount.load(), m_options.maxEvents);
    s.dropped = m_dropped.load();
    return s;
}

std::string Profiler::lastCapturePath() const {
    std::lock_guard lock(m_captureMutex);
    return m_lastPath;
}

std::string Profiler::lastCaptureSummary() const {
    std::lock_guard lock(m_captureMutex);
    return m_lastSummary;
}

std::string Profiler::traceJson() const {
    std::lock_guard lock(m_captureMutex);
    return m_lastJson;
}

std::vector<Profiler::ZoneSummary> Profiler::summary() const {
    std::lock_guard lock(m_captureMutex);
    return m_lastZones;
}

std::string Profiler::newCapturePath() {
    namespace fs = std::filesystem;
    fs::path folder = userDataFolder("profiles");
    if (folder.empty()) folder = "profiles";
    std::error_code ec;
    fs::create_directories(folder, ec);
    char stamp[32];
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
    return (folder / (std::string("profile-") + stamp + ".json")).string();
}

std::string Profiler::buildJson(const std::vector<Event>& events, double endUs) const {
    const double origin = m_captureStartUs.load();
    std::vector<const Event*> sorted;
    sorted.reserve(events.size());
    for (const Event& e : events) sorted.push_back(&e);
    // By thread, then start, the longer (outer) zone first: how a viewer nests them.
    std::stable_sort(sorted.begin(), sorted.end(), [](const Event* a, const Event* b) {
        if (a->thread != b->thread) return a->thread < b->thread;
        if (a->startUs != b->startUs) return a->startUs < b->startUs;
        return a->durUs > b->durUs;
    });

    std::string out = "{\"traceEvents\":[\n";
    out += "{\"ph\":\"M\",\"name\":\"process_name\",\"pid\":1,\"args\":{\"name\":\"Khymera Engine\"}}";
    {
        std::lock_guard buffers(m_buffersMutex);
        for (const auto& b : m_buffers) {
            std::lock_guard each(b->mutex);
            out += ",\n{\"ph\":\"M\",\"name\":\"thread_name\",\"pid\":1,\"tid\":" + std::to_string(b->thread) + ",\"args\":{\"name\":\"";
            appendEscaped(out, b->name);
            out += "\"}}";
        }
    }
    for (const Event* e : sorted) {
        const double ts = e->startUs - origin;
        out += ",\n";
        switch (e->kind) {
        case Event::Zone:
        case Event::GpuZone:
            out += "{\"name\":\"";
            appendEscaped(out, name(e->id));
            out += e->kind == Event::GpuZone ? "\",\"cat\":\"gpu\"," : "\",\"cat\":\"cpu\",";
            out += "\"ph\":\"X\",\"ts\":" + num(ts) + ",\"dur\":" + num(e->durUs) + ",\"pid\":1,\"tid\":" + std::to_string(e->thread) + "}";
            break;
        case Event::Counter: {
            std::string n = name(e->id);
            out += "{\"name\":\"";
            appendEscaped(out, n);
            out += "\",\"ph\":\"C\",\"ts\":" + num(ts) + ",\"pid\":1,\"args\":{\"";
            appendEscaped(out, n);
            out += "\":" + num(e->durUs) + "}}";
            break;
        }
        case Event::Frame:
            out += "{\"name\":\"frame\",\"cat\":\"frame\",\"ph\":\"i\",\"s\":\"g\",\"ts\":" + num(ts) + ",\"pid\":1,\"tid\":" +
                   std::to_string(e->thread) + ",\"args\":{\"ms\":" + num(e->durUs) + "}}";
            break;
        }
    }
    out += "\n],\"displayTimeUnit\":\"ms\",\"kkeCapture\":{\"frames\":" + std::to_string(m_capturedFrames) + ",\"seconds\":" +
           num((endUs - origin) / 1e6) + ",\"events\":" + std::to_string(events.size()) + ",\"dropped\":" + std::to_string(m_dropped.load()) +
           "},\"kkeSummary\":[";
    bool first = true;
    for (const ZoneSummary& z : m_lastZones) {
        if (!first) out += ',';
        first = false;
        out += "\n{\"zone\":\"";
        appendEscaped(out, z.name);
        out += "\",\"calls\":" + std::to_string(z.calls) + ",\"totalMs\":" + num(z.totalMs) + ",\"avgMs\":" + num(z.avgMs) +
               ",\"p95Ms\":" + num(z.p95Ms) + ",\"maxMs\":" + num(z.maxMs) + "}";
    }
    out += "\n]";
    // Allocations a frame, whole and by module (the last 120 frames), when they were counted.
    if (const AllocationStat frame = frameAllocations(); frame.avgCount > 0.0) {
        out += ",\"kkeAllocations\":{\"frameAvg\":" + num(frame.avgCount) + ",\"frameKB\":" + num(frame.avgBytes / 1024.0) + ",\"frameMax\":" +
               std::to_string(frame.maxCount) + ",\"modules\":[";
        bool firstModule = true;
        for (const AllocationStat& a : moduleAllocations(64)) {
            if (!firstModule) out += ',';
            firstModule = false;
            out += "\n{\"module\":\"";
            appendEscaped(out, a.name);
            out += "\",\"avg\":" + num(a.avgCount) + ",\"avgKB\":" + num(a.avgBytes / 1024.0) + ",\"max\":" + std::to_string(a.maxCount) + "}";
        }
        out += "]}";
    }
    out += "}\n";
    return out;
}

} // namespace kke

// ---- allocation counting (kke/Profiler.h, kke::alloc)

namespace kke::alloc {
namespace {
std::atomic<bool> g_tracking{ false };
std::atomic<uint64_t> g_count{ 0 }, g_bytes{ 0 };
thread_local Counts t_counts; // plain data: no allocation of its own
} // namespace

void setTracking(bool on) { g_tracking.store(on, std::memory_order_relaxed); }
bool tracking() { return g_tracking.load(std::memory_order_relaxed); }
Counts total() { return { g_count.load(std::memory_order_relaxed), g_bytes.load(std::memory_order_relaxed) }; }
Counts thisThread() { return t_counts; }

namespace {
inline void counted(std::size_t n) {
    if (!g_tracking.load(std::memory_order_relaxed)) return;
    ++t_counts.count;
    t_counts.bytes += n;
    g_count.fetch_add(1, std::memory_order_relaxed);
    g_bytes.fetch_add(n, std::memory_order_relaxed);
}

void* allocate(std::size_t n) {
    void* p = std::malloc(n ? n : 1);
    if (p) counted(n);
    return p;
}

void* allocateAligned(std::size_t n, std::size_t align) {
    if (align < sizeof(void*)) align = sizeof(void*);
#if defined(_WIN32)
    void* p = _aligned_malloc(n ? n : 1, align);
#else
    void* p = nullptr;
    if (posix_memalign(&p, align, n ? n : 1) != 0) p = nullptr;
#endif
    if (p) counted(n);
    return p;
}

// Not inlined: GCC would otherwise see free() on a pointer it knows came from operator new
// (-Wmismatched-new-delete), which is right for this file, since new is malloc here.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
void release(void* p) {
    std::free(p);
}

#if defined(__GNUC__)
__attribute__((noinline))
#endif
void releaseAligned(void* p) {
#if defined(_WIN32)
    _aligned_free(p);
#else
    std::free(p);
#endif
}
} // namespace
} // namespace kke::alloc

// The replaceable global allocation functions ([new.delete]): every new and
// delete in the program (and in shared libraries on Linux) comes here.
void* operator new(std::size_t n) {
    if (void* p = kke::alloc::allocate(n)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) {
    if (void* p = kke::alloc::allocate(n)) return p;
    throw std::bad_alloc();
}
void* operator new(std::size_t n, const std::nothrow_t&) noexcept { return kke::alloc::allocate(n); }
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept { return kke::alloc::allocate(n); }
void* operator new(std::size_t n, std::align_val_t a) {
    if (void* p = kke::alloc::allocateAligned(n, static_cast<std::size_t>(a))) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n, std::align_val_t a) {
    if (void* p = kke::alloc::allocateAligned(n, static_cast<std::size_t>(a))) return p;
    throw std::bad_alloc();
}
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    return kke::alloc::allocateAligned(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    return kke::alloc::allocateAligned(n, static_cast<std::size_t>(a));
}
void operator delete(void* p) noexcept { kke::alloc::release(p); }
void operator delete[](void* p) noexcept { kke::alloc::release(p); }
void operator delete(void* p, std::size_t) noexcept { kke::alloc::release(p); }
void operator delete[](void* p, std::size_t) noexcept { kke::alloc::release(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { kke::alloc::release(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { kke::alloc::release(p); }
void operator delete(void* p, std::align_val_t) noexcept { kke::alloc::releaseAligned(p); }
void operator delete[](void* p, std::align_val_t) noexcept { kke::alloc::releaseAligned(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { kke::alloc::releaseAligned(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { kke::alloc::releaseAligned(p); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { kke::alloc::releaseAligned(p); }
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept { kke::alloc::releaseAligned(p); }
