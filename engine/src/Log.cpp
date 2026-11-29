#include <atomic>
#include <thread>
#include <future>
#include <cctype>
#include <chrono>
#include <deque>
#include <algorithm>
#include <cstring>
#include <mutex>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#include <spdlog/async.h>
#include <spdlog/sinks/base_sink.h>
#include "khy/Log.h"

#include <spdlog/async.h>
#include <spdlog/details/console_globals.h>
#include <spdlog/details/registry.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <cstdio>
#include <cstdlib>

namespace khy::log {

namespace {
// Fallback pattern (no game name yet) in case something logs before
// init() runs — "?" is an honest placeholder, not a silent omission.
std::string g_pattern = "[%Y-%m-%d %H:%M:%S.%e][engine][%n][?]%^[%l]: %v%$";
bool g_initialized = false;
bool g_exited = false;

// The async loggers' worker thread must be joined before the process
// tears down. Application's destructor calls shutdown(), but anything
// that logs without an Application (unit tests, tools) left the thread
// running into exit: on Windows the worker lives in libspdlog.dll, and
// the thread pool's destructor then waits forever on a thread Windows has
// already stopped (khy_tests.exe hung after "[ PASSED ]" in the Release
// workflow, docs/RELEASES.md). An atexit handler runs while threads are
// still alive, on every platform.
//
// atexit handlers and static destructors run in one combined reverse
// order, so the handler must be registered after the statics it uses
// exist: spdlog's registry and the console sinks' mutex are function-local
// statics, and registering before they were built ran the handler after
// the registry was destroyed (heap corruption at exit, "malloc_consolidate():
// unaligned fastbin chunk detected" in the Benchmarks workflow).
// The last lines logged, in a fixed array a crash handler can read without a lock.
constexpr size_t kRingLines = 128, kRingWidth = 256;
struct Ring {
    char lines[kRingLines][kRingWidth] = {};
    std::atomic<unsigned> next{ 0 };
};
Ring g_ring;

class RingSink : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t formatted;
        formatter_->format(msg, formatted);
        size_t n = std::min(formatted.size(), kRingWidth - 1);
        while (n > 0 && (formatted.data()[n - 1] == '\n' || formatted.data()[n - 1] == '\r')) --n;
        char* line = g_ring.lines[g_ring.next.fetch_add(1) % kRingLines];
        line[0] = '\0'; // a reader that arrives now sees an empty line, not half of two
        std::memcpy(line, formatted.data(), n);
        // One message, one line: a message with line breaks inside (a Lua
        // traceback) keeps them as spaces.
        for (size_t i = 0; i < n; ++i)
            if (line[i] == '\n' || line[i] == '\r') line[i] = ' ';
        line[n] = '\0';
    }
    void flush_() override {}
};

std::shared_ptr<RingSink> ringSink() {
    static const std::shared_ptr<RingSink> sink = std::make_shared<RingSink>();
    return sink;
}

// The editor's store of messages and problems (Log.h "What the editor's
// Output and Problems panels show").
struct Store {
    std::mutex mutex;
    std::deque<Entry> entries;
    std::deque<Problem> problems;
    std::vector<std::string> modules;
    uint64_t seq = 0;
    ProblemCounts counts;
    bool started = false;
    spdlog::log_clock::time_point start{};
};
Store& store() {
    static Store s;
    return s;
}

class StoreSink : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        Store& st = store();
        std::lock_guard lock(st.mutex);
        if (!st.started) {
            st.started = true;
            st.start = msg.time;
        }
        Entry e;
        e.seq = ++st.seq;
        e.level = msg.level;
        e.module.assign(msg.logger_name.data(), msg.logger_name.size());
        e.text.assign(msg.payload.data(), msg.payload.size());
        while (!e.text.empty() && (e.text.back() == '\n' || e.text.back() == '\r')) e.text.pop_back();
        e.seconds = std::chrono::duration<double>(msg.time - st.start).count();
        if (!std::binary_search(st.modules.begin(), st.modules.end(), e.module))
            st.modules.insert(std::lower_bound(st.modules.begin(), st.modules.end(), e.module), e.module);
        if (e.level >= spdlog::level::warn && e.level != spdlog::level::off) {
            ++st.counts.total;
            st.counts.lastSeq = e.seq;
            auto same = std::find_if(st.problems.begin(), st.problems.end(),
                                     [&](const Problem& p) { return p.level == e.level && p.module == e.module && p.text == e.text; });
            if (same != st.problems.end()) {
                ++same->count;
                same->last = e.seconds;
                same->lastSeq = e.seq;
            } else {
                Problem p;
                p.level = e.level;
                p.module = e.module;
                p.text = e.text;
                if (!parseLocation(p.text, &p.file, &p.line)) { p.file.clear(); p.line = 0; } // no "file:line" in the text
                p.count = 1;
                p.first = p.last = e.seconds;
                p.lastSeq = e.seq;
                st.problems.push_back(std::move(p));
                if (st.problems.size() > kKeptProblems) st.problems.pop_front();
            }
        }
        st.entries.push_back(std::move(e));
        if (st.entries.size() > kKeptEntries) st.entries.pop_front();
    }
    void flush_() override {}
};

std::shared_ptr<StoreSink> storeSink() {
    static const std::shared_ptr<StoreSink> sink = std::make_shared<StoreSink>();
    return sink;
}

void shutdownAtExit() {
    g_exited = true;
    spdlog::shutdown();
}

void registerExitShutdown() {
    spdlog::details::registry::instance();
    spdlog::details::console_mutex::mutex();
    static const bool registered = std::atexit(shutdownAtExit) == 0;
    if (!registered) std::fprintf(stderr, "khy::log: could not register the exit-time logger shutdown\n");
}
} // namespace

void init(const std::string& gameName, spdlog::level::level_enum level) {
    if (g_initialized) return;
    g_initialized = true;

    registerExitShutdown();
    spdlog::init_thread_pool(8192, 1);

    // Baked directly into the pattern string since the game name is
    // invariant for the life of the process — see Log.h.
    g_pattern = "[%Y-%m-%d %H:%M:%S.%e][engine][%n][" + gameName + "]%^[%l]: %v%$";
    spdlog::set_pattern(g_pattern);
    spdlog::set_level(level);
    // Warnings/errors flush immediately (you want to see those right
    // away); info/debug batch through the queue for throughput.
    spdlog::flush_on(spdlog::level::warn);
}

std::shared_ptr<spdlog::logger> get(const std::string& moduleName) {
    if (auto existing = spdlog::get(moduleName)) {
        return existing;
    }

    // Two loading threads can ask for a new name at once: one makes it, the other waits and takes it. Without this the
    // second register_logger threw "logger with name 'Assets' already exists" and the model being loaded was reported
    // missing. Never destroyed: static destructors may still log.
    static std::mutex& creating = *new std::mutex;
    const std::lock_guard<std::mutex> lock(creating);
    if (auto existing = spdlog::get(moduleName)) {
        return existing;
    }

    // After the exit-time shutdown (a static destructor logging), no new
    // worker thread and no sinks that may already be gone: plain stdout.
    if (g_exited) {
        auto logger = spdlog::stdout_color_mt(moduleName);
        if (!g_pattern.empty()) logger->set_pattern(g_pattern);
        return logger;
    }
    if (!spdlog::thread_pool()) {
        // A program that never called init() (khy_server, tools, tests) has no
        // thread pool to queue on: log synchronously, with the same three
        // sinks, so the crash ring and the editor's store fill there too.
        const std::vector<spdlog::sink_ptr> syncSinks{ std::make_shared<spdlog::sinks::stdout_color_sink_mt>(), ringSink(), storeSink() };
        auto logger = std::make_shared<spdlog::logger>(moduleName, syncSinks.begin(), syncSinks.end());
        spdlog::register_logger(logger);
        if (!g_pattern.empty()) logger->set_pattern(g_pattern);
        return logger;
    }
    registerExitShutdown();
    // What create_async_nb does, with two more sinks: the ring of recent lines and the editor's store.
    const std::vector<spdlog::sink_ptr> sinks{ std::make_shared<spdlog::sinks::stdout_color_sink_mt>(), ringSink(), storeSink() };
    auto logger = std::make_shared<spdlog::async_logger>(moduleName, sinks.begin(), sinks.end(), spdlog::thread_pool(),
                                                         spdlog::async_overflow_policy::overrun_oldest);
    spdlog::register_logger(logger);
    logger->set_pattern(g_pattern);
    // The registry gives new loggers the global level (spdlog::set_level);
    // spdlog::get_level() would dereference the default logger, which
    // spdlog::shutdown() drops, so logging after shutdown() crashed here.
    return logger;
}

std::vector<std::string> recentLines() {
    std::vector<std::string> out;
    const unsigned next = g_ring.next.load();
    for (size_t k = 0; k < kRingLines; ++k) {
        const char* line = g_ring.lines[(next + k) % kRingLines];
        if (line[0]) out.emplace_back(line);
    }
    return out;
}

void writeRecentLines(int fd) {
    const unsigned next = g_ring.next.load();
    for (size_t k = 0; k < kRingLines; ++k) {
        const char* line = g_ring.lines[(next + k) % kRingLines];
        const size_t n = strnlen(line, kRingWidth);
        if (n == 0) continue;
#ifdef _WIN32
        _write(fd, line, static_cast<unsigned>(n));
        _write(fd, "\n", 1);
#else
        if (write(fd, line, n) < 0) return;
        if (write(fd, "\n", 1) < 0) return;
#endif
    }
}

std::vector<Entry> entriesSince(uint64_t afterSeq) {
    Store& st = store();
    std::lock_guard lock(st.mutex);
    std::vector<Entry> out;
    auto from = std::upper_bound(st.entries.begin(), st.entries.end(), afterSeq, [](uint64_t s, const Entry& e) { return s < e.seq; });
    out.assign(from, st.entries.end());
    return out;
}

uint64_t lastSeq() {
    Store& st = store();
    std::lock_guard lock(st.mutex);
    return st.seq;
}

std::vector<std::string> modulesSeen() {
    Store& st = store();
    std::lock_guard lock(st.mutex);
    return st.modules;
}

std::vector<Problem> problems() {
    Store& st = store();
    std::lock_guard lock(st.mutex);
    return { st.problems.begin(), st.problems.end() };
}

ProblemCounts problemCounts() {
    Store& st = store();
    std::lock_guard lock(st.mutex);
    ProblemCounts c = st.counts;
    c.errors = c.warnings = 0;
    for (const Problem& p : st.problems) (p.level == spdlog::level::warn ? c.warnings : c.errors) += 1;
    return c;
}

void clearProblems() {
    Store& st = store();
    std::lock_guard lock(st.mutex);
    st.problems.clear();
    st.counts = {};
}

bool parseLocation(const std::string& text, std::string* file, int* line) {
    // A file name: letters, digits and . _ - / \\ with a dot in it, then ':' and digits.
    auto nameChar = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-' || c == '/' || c == '\\'; };
    for (size_t colon = text.find(':'); colon != std::string::npos; colon = text.find(':', colon + 1)) {
        size_t digits = colon + 1;
        while (digits < text.size() && std::isdigit(static_cast<unsigned char>(text[digits]))) ++digits;
        if (digits == colon + 1 || digits - colon > 8) continue;
        size_t begin = colon;
        while (begin > 0 && nameChar(text[begin - 1])) --begin;
        const std::string name = text.substr(begin, colon - begin);
        const size_t dot = name.find_last_of('.');
        if (name.empty() || dot == std::string::npos || dot == 0 || dot + 1 == name.size()) continue;
        if (begin > 0 && text[begin - 1] == '"') continue; // [string "chunk"]:3:
        if (file) *file = name;
        if (line) *line = std::stoi(text.substr(colon + 1, digits - colon - 1));
        return true;
    }
    return false;
}

void shutdown() {
    spdlog::shutdown(); // flushes every registered logger and joins the thread pool
    g_initialized = false;
}

bool shutdownWithin(int milliseconds) {
    auto done = std::make_shared<std::promise<void>>();
    std::future<void> finished = done->get_future();
    std::thread([done] {
        spdlog::shutdown();
        done->set_value();
    }).detach(); // detached: if the logger is stuck, this thread is too, and the caller ends the process
    if (finished.wait_for(std::chrono::milliseconds(milliseconds)) != std::future_status::ready) return false;
    g_initialized = false;
    return true;
}

} // namespace khy::log
