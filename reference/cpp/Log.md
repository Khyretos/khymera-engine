# khy/Log.h

Call once, at Application startup (Application's constructor already does this using the title you pass it — see Application.cpp), before any module logs anything. gameName is baked directly into every logger's output pattern (see get() below) as a literal string, not a per-message lookup — it's invariant for the life of the process, so there's no need to make every single log call pay for that.

- `void init(const std::string& gameName, spdlog::level::level_enum level = spdlog::level::info)`: Call once, at Application startup (Application's constructor already does this using the title you pass it — see Application.cpp), before any module logs anything. gameName is baked directly into every logger's output pattern (see get() below) as a literal string, not a per-message lookup — it's invariant for the life of the process, so there's no need to make every single log call pay for that.
- `std::shared_ptr<spdlog::logger> get(const std::string& moduleName)`: Every logger created this way shares ONE background thread and ONE bounded queue (set up in init()) — this is what makes logging non-blocking: a log call pushes a formatted message onto that queue and returns immediately; the background thread does the actual stdout write. Under sustained overload the queue drops the OLDEST buffered message rather than ever blocking the calling thread (spdlog::async_overflow_policy::overrun_oldest) — you can lose a log line under extreme spam, but you will never lose a frame waiting on one.
- `std::vector<std::string> recentLines()`: The last lines any logger wrote (formatted, oldest first, at most 128, each cut at 255 bytes), for crash and bug reports (khy/CrashReporter.h). Lines still in the logger's queue are not there yet.
- `void writeRecentLines(int fd)`: The same lines to a file descriptor, one per line, with only async-signal-safe calls: for a crash handler. May show a line half-written by a thread that was in the middle of logging.
- `struct Entry`: One log message: its number, level, source and text.
- `std::vector<Entry> entriesSince(uint64_t afterSeq)`: The kept messages written after `afterSeq` (0: all of them), oldest first.
- `uint64_t lastSeq()`: The newest message's seq (0 before any).
- `std::vector<std::string> modulesSeen()`: Every module that has written a message, sorted by name.
- `struct Problem`: One warning or error kept for the problems list.
- `std::vector<Problem> problems()`: One row per distinct warning or error, in the order each first came. The oldest rows go once there are more than kKeptProblems.
- `struct ProblemCounts`: How many problems were logged so far: distinct rows and every message.
- `ProblemCounts problemCounts()`: How many problems of each level there are.
- `void clearProblems()`: Forgets the problem rows (the Output's messages stay).
- `[[nodiscard]] bool parseLocation(const std::string& text, std::string* file, int* line)`: Finds "path/file.ext:123" in a message (Lua's "game.lua:12: attempt to...", "[string \"x\"]:3:" chunks are skipped). False when there is none.
- `void shutdown()`: Flushes every logger's queued messages and joins the background thread. Call before process exit — Application's destructor already does this — since async logging means a message can still be sitting unwritten in the queue when main() returns otherwise.
- `bool shutdownWithin(int milliseconds)`: The same, but gives up after `milliseconds` and returns false: the logger's thread writes to stdout, and when that is a pipe nobody reads (a test harness that started the program) the write never returns and shutdown() waited for it forever (the "stuck while flushing the log" of a quit under load). After a false the logger thread is still stuck: end the process.
