# Crash reports: what a game leaves behind when it dies

When a game dies (a bad pointer, an `abort()`, a divide by zero, an
exception nobody caught) `kke::crash` ([kke/CrashReporter.h](../engine/include/kke/CrashReporter.h))
writes one text file to the game's crash folder before the process goes.
It is on in every game, costs nothing while the game runs, and **never sends
anything by itself.**

```
kke crash report
app: My Game
engine: kke 0.1
reason: SIGSEGV (invalid memory access) at 0x0
time: 1793139208 (unix seconds)
language: nl
gpu: AMD Radeon RX 9070 XT (RADV GFX1201)
hardware tier: desktop
modules: Input, UI, OrbitCamera, RigidBodies, Models, Audio, ...

-- backtrace (most recent call first; use addr2line -e <binary> to read the addresses) --
./games/my_game(+0x27ab19) [0x557c64e6bb19]
...
-- last log lines --
[2026-10-27 23:13:27.652][engine][Application][My Game][info]: ...
```

Where: `crashes/` in the user data folder (`~/.local/share/KreativeKompas/crashes/`
on Linux), named `crash-<unix time>-<pid>.txt`. One crash, one file.

## What it holds, and what it doesn't

- **Reason and place:** the signal, the faulting address, a backtrace (addresses
  and, where the binary exports them, names: `addr2line -e game 0x...` reads the
  rest), or the message of an uncaught exception.
- **What the engine was doing:** the GPU, the hardware tier, the modules, the
  language, anything a game adds with `crash::setContext("scene", "level 3")`
  (16 entries), and the last 128 log lines (lines still in the logger's queue
  are not in it).
- **Not in it:** screenshots, save files, the command line, the environment.
- **Read it before sending.** The log lines can hold file paths and device
  names (a controller's serial number, say): the file is plain text for exactly
  this reason.

## Sending is the player's choice

`EngineSettings::privacy.sendCrashReports` is off by default and is a switch on
the Settings page (**Privacy**). A game tells the engine where reports go;
the easiest is the engine's own server ("A server for them" below):

```cpp
#include "kke/server/CrashUploader.h"
kke::crash::setUploader(kke::server::crashServerUploader("crashes.example.org:27960", "my-game"));
```

or anything else that takes a file:

```cpp
kke::crash::setUploader([](const std::string& path, const std::string& bytes) {
    return myServer.post("/crash", bytes); // true when it took it
});
```

At the next start (and when the switch is turned on) the pending reports go,
one at a time, on a worker thread (`sendPendingInBackground`: a slow or
missing server never holds up the game), only with the switch on and an
uploader set. On Windows the uploader is called twice per crash: the report,
then its minidump. A sent report gets a `<name>.sent` file beside it and is
kept; one the server refused (or whose minidump it refused) stays pending.

## A server for them

`kke_server` with the **`crashes`** role keeps what games send
(docs/SERVER_HOSTING.md):

```sh
./tools/kke_server --roles crashes --game my-game --save-dir /srv/crashes
```

```json
{ "roles": ["crashes"], "game": "my-game", "crashes": { "maxFileKB": 4096, "maxTotalMB": 1024 } }
```

- Reports land in `<saveDir>/crashes/<YYYY-MM-DD>/<player>/crash-<time>-<pid>.txt`
  (and `.dmp`), written beside and renamed, so a half-sent file never shows up.
- Only files named like a report are taken (`crash-<digits>-<digits>.txt|.dmp`);
  the player's name becomes a folder of `a-z 0-9 _ -` only, so nothing can
  write outside the folder. A file over `maxFileKB`, or any file once the
  folder holds `maxTotalMB`, is refused and stays pending on the player's
  machine.
- A report travels like a verified run: in 400-byte parts, 40 a second, over
  the encrypted game connection (`kEventCrashUpload` / `kEventCrashResult`,
  kke/server/CrashInbox.h). A 300 KB minidump takes about 20 seconds. Crash
  events are never passed on to other players, so the role can share a
  server with `players`.
- The game's id must match (`--game`), and a `password` is asked as for
  players. Developers can point a non-shipping build at a server with
  `KKE_CRASH_SERVER=host:port` (and `KKE_CRASH_GAME=id`, default `kke`).
- Grouping: `python3 tools/crashes/group_crashes.py INBOX_DIR [--out DIR]` reads every `crash-*.txt`
  under a crash folder (the server's inbox, or one machine's `crashes/`) and writes `groups.json` and a
  static `index.html`: one row per crash, most reports first, with players, builds, graphics cards, first
  and last time and a link to one report. Two reports are one crash when the reason (numbers taken out)
  and the first four game frames (module+offset; the crash handler and the C library skipped) match.
  Nothing is sent anywhere. Read a report before you share it: log lines can hold file paths.
- Not done: symbol names in the groups (run addr2line on the sample report).

## Fitting it in

- **Developers:** `KKE_NO_CRASH_REPORTS=1` leaves your debugger's own handler in
  place. `KKE_TEST_CRASH=segv|abort|throw` makes a game die on its 20th frame,
  to see a report.
- **Signal safety:** the handler uses `open`, `write` and
  `backtrace_symbols_fd` only, on its own 64 KB stack (a stack overflow is
  reported too), then restores the default action and re-raises the signal, so
  the process ends as it would have: a core dump, the same exit status.
- **Platforms:** Linux, macOS and Android (no backtrace on Android's libc
  without `execinfo.h`: the report says so), and Windows (below).

## Windows

The same text report, plus a **minidump** beside it
(`crash-<time>-<pid>.dmp`): every thread's stack and registers and the
loaded modules, which WinDbg or Visual Studio open next to the game's
`.exe`. No heap memory goes in it (`MiniDumpNormal | WithThreadInfo |
WithUnloadedModules`), so the player's saves and chat stay on their machine.

- Caught: access violations, divide by zero, illegal instructions, stack
  overflows and any other exception nobody handled
  (`SetUnhandledExceptionFilter`), `abort()` (SIGABRT), uncaught C++
  exceptions (`std::set_terminate`), pure virtual calls and the C runtime's
  invalid-parameter reports.
- The crashing thread only hands over and waits: a **watcher thread** made at
  `install()` writes both files, with `dbghelp.dll` loaded from System32 at
  install time (never a copy beside the game). So a stack overflow, which
  leaves the crashing thread almost no stack, is reported too.
- The backtrace is walked from the crash's registers with the unwind tables
  every x64 `.exe` and `.dll` carries (`RtlVirtualUnwind`; MinGW-w64 and MSVC
  both write them), and printed as
  `my_game.exe+0x1726 (addr2line -e my_game.exe 0x140001726)`: the bracket is
  ready to paste.
- The process then ends with the exception's own code (0xC0000005 for an
  access violation; 3 for `abort()`), without Windows' "stopped working" box.
- Checked under Wine 9 with a MinGW-w64 build: a bad pointer, `abort()`, an
  uncaught exception on a thread, divide by zero, a stack overflow and a call
  through a null function pointer each left a report and a minidump whose
  exception stream names the crashing thread; `addr2line` turned the first
  frame into the right line. `tests/test_crash_reporter.cpp` has the same
  checks for a real Windows (the test runs itself as a child that crashes).
- **Not done:** symbolised backtraces in the report itself (needs the binary's
  debug info shipped), a viewer for the folder, grouping similar crashes (a
  server's job).

Tested in `tests/test_crash_reporter.cpp`: the log ring, the sending rules
(a minidump goes with its report; sending in the background), and children
that segfault, abort and throw, whose reports and exit statuses the test
reads (on Windows, minidumps too). `tests/test_server.cpp`: the crash inbox
(names, folders, limits), the crashes role over the loopback transport, and
a real `kke_server` socket on 127.0.0.1 taking a report and a minidump from
`crashServerUploader` and turning away a wrong name and another game.
