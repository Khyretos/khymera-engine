#pragma once

#include <spdlog/spdlog.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy::log {

// Call once, at Application startup (Application's constructor already
// does this using the title you pass it — see Application.cpp), before
// any module logs anything. gameName is baked directly into every
// logger's output pattern (see get() below) as a literal string, not a
// per-message lookup — it's invariant for the life of the process, so
// there's no need to make every single log call pay for that.
void init(const std::string& gameName, spdlog::level::level_enum level = spdlog::level::info);

// Returns a cached async, non-blocking logger for the given module name,
// creating it on first use. Format: [timestamp][engine][module][game
// name][level]: message, with the level and message colored by
// severity in a real terminal (color codes are still written to a piped
///redirected stream, e.g. under Xvfb — a viewer that doesn't interpret
// ANSI just shows the raw escape codes, which is expected, not a bug).
//
// Every logger created this way shares ONE background thread and ONE
// bounded queue (set up in init()) — this is what makes logging
// non-blocking: a log call pushes a formatted message onto that queue
// and returns immediately; the background thread does the actual
// stdout write. Under sustained overload the queue drops the OLDEST
// buffered message rather than ever blocking the calling thread
// (spdlog::async_overflow_policy::overrun_oldest) — you can lose a log
// line under extreme spam, but you will never lose a frame waiting on
// one.
std::shared_ptr<spdlog::logger> get(const std::string& moduleName);

// The last lines any logger wrote (formatted, oldest first, at most 128, each cut at 255 bytes), for
// crash and bug reports (khy/CrashReporter.h). Lines still in the logger's queue are not there yet.
std::vector<std::string> recentLines();
// The same lines to a file descriptor, one per line, with only async-signal-safe calls: for a crash
// handler. May show a line half-written by a thread that was in the middle of logging.
void writeRecentLines(int fd);

// What the editor's Output and Problems panels show (docs/EDITOR.md
// "Problems and Output"). Every logger also writes each message, as
// fields, into one store: the last kKeptEntries messages of any level,
// plus one row per distinct warning or error (module + text) with how
// often it came and when. The store fills on the logging thread, so a
// message shows up once that thread wrote it, a moment after the call.
// Times are seconds since the first message the store saw, taken from
// the message's own timestamp (no clock is read for this).
inline constexpr size_t kKeptEntries = 4000;
inline constexpr size_t kKeptProblems = 500;

// One log message: its number, level, source and text.
struct Entry {
    uint64_t seq = 0; // 1, 2, 3... in the order the messages were written
    spdlog::level::level_enum level = spdlog::level::info;
    std::string module; // the logger's name, e.g. "Renderer" or "ScriptModule"
    std::string text;   // the message alone, without the pattern's prefix
    double seconds = 0.0;
};
// The kept messages written after `afterSeq` (0: all of them), oldest first.
std::vector<Entry> entriesSince(uint64_t afterSeq);
// The newest message's seq (0 before any).
uint64_t lastSeq();
// Every module that has written a message, sorted by name.
std::vector<std::string> modulesSeen();

// One warning or error kept for the problems list.
struct Problem {
    spdlog::level::level_enum level = spdlog::level::warn; // warn, err or critical
    std::string module, text;
    std::string file; // "file.lua" when the text starts with or names "file:line:"
    int line = 0;
    uint32_t count = 0; // how many times it came
    double first = 0.0, last = 0.0;
    uint64_t lastSeq = 0;
};
// One row per distinct warning or error, in the order each first came. The
// oldest rows go once there are more than kKeptProblems.
std::vector<Problem> problems();
// How many problems were logged so far: distinct rows and every message.
struct ProblemCounts {
    uint32_t errors = 0, warnings = 0; // distinct rows (critical counts as an error)
    uint64_t total = 0;                // every warning and error message, repeats included
    uint64_t lastSeq = 0;              // the newest problem message's seq
};
// How many problems of each level there are.
ProblemCounts problemCounts();
// Forgets the problem rows (the Output's messages stay).
void clearProblems();
// Finds "path/file.ext:123" in a message (Lua's "game.lua:12: attempt to...",
// "[string \"x\"]:3:" chunks are skipped). False when there is none.
[[nodiscard]] bool parseLocation(const std::string& text, std::string* file, int* line);

// Flushes every logger's queued messages and joins the background
// thread. Call before process exit — Application's destructor already
// does this — since async logging means a message can still be sitting
// unwritten in the queue when main() returns otherwise.
void shutdown();
// The same, but gives up after `milliseconds` and returns false: the logger's thread writes to stdout, and when that is a pipe
// nobody reads (a test harness that started the program) the write never returns and shutdown() waited for it forever (the
// "stuck while flushing the log" of a quit under load). After a false the logger thread is still stuck: end the process.
bool shutdownWithin(int milliseconds);

} // namespace khy::log
