# khy/CrashReporter.h

Crash reports (docs/CRASH_REPORTS.md). When the game dies by a signal (a bad pointer, an abort, a divide by zero) or an exception nobody caught, a text file is written to the user's crash folder: what happened, where (a backtrace), what the engine was doing (the context a module set, the last log lines). It never leaves the machine by itself: sending is the player's choice (EngineSettings::privacy.sendCrashReports, off), and the engine ships no server: a game with one gives setUploader() the way to reach it.

- `struct Options`: Linux, macOS and Android: the handler uses only async-signal-safe calls (open, write, backtrace_symbols_fd) and runs on its own stack, so a stack overflow is reported too. Windows: an unhandled-exception filter hands the crash to a watcher thread made at install(), which writes the text report and a minidump (crash-<time>-<pid>.dmp) beside it. install() returns false on other platforms.
- `std::string defaultFolder()`: The game's crash folder: crashes/ in the user data folder (the working folder when there is none).
- `[[nodiscard]] bool install(const Options& options)`: Installs the handlers (SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS, std::terminate). False when the platform has no support, the folder can't be made, or it is already installed.
- `[[nodiscard]] bool installed()`: install() succeeded and uninstall() hasn't run
- `void uninstall()`: Puts the old handlers back (tests).
- `void setContext(const std::string& key, const std::string& value)`: Something the report should say ("gpu" = "AMD Radeon", "language" = "nl", "scene" = "level 3"): a small table, replaced by key, readable by the handler without a lock. Keys cut at 31 bytes, values at 95; 16 at most.
- `std::vector<std::string> reports(const std::string& folder)`: ---- what to do with them afterwards Report files in the folder, oldest first.
- `std::vector<std::string> pending(const std::string& folder)`: Those not yet sent (no ".sent" beside them).
- `std::string dumpFor(const std::string& report)`: The minidump written with a report (Windows: "crash-1-2.txt" -> "crash-1-2.dmp"); "" when there is none.
- `void setOptIn(bool sendReports)`: The player's choice (settings). Nothing is ever sent while it is false.
- `bool optedIn()`: what setOptIn last said (false at start)
- `void setUploader(Uploader uploader)`: Sets what sends a crash report.
- `int sendPending(const std::string& folder)`: Sends the pending reports of `folder` if the player opted in and an uploader is set; a sent report is renamed "<name>.sent" (kept, so the player can still read it). Returns how many were sent.
- `bool sendPendingInBackground(const std::string& folder)`: The same on a worker thread, so a slow or missing server never holds up the game. One run at a time: a call while one is going does nothing. False when it didn't start one.
- `[[nodiscard]] bool sending()`: True while a background send is going (tests wait on it).
