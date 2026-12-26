---
id: editor/problems-panel-from-spdlog
title: Feed a Problems panel from spdlog without touching call sites
area: editor
kind: technique
status: merged
date: 2026-11-07
tasks: [earlier]
tags: [editor, logging, spdlog]
what: Every warning and error shown in an editor panel, counted and deduplicated.
why: Problems must be visible without reading logs.
how: Add one sink to every logger; see the body.
source: thread lesson file editor/phase1/lesson.md
---

## The lesson as written by its thread

**Goal.** Show every warning and error the engine logs in an editor panel, counted and
deduplicated, without changing any code that logs.

**Technique.** Add one more sink to every logger. The sink is a `spdlog::sinks::base_sink<std::mutex>`
that stores structured entries instead of formatted text.

```cpp
class StoreSink : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        // msg.logger_name = module, msg.payload = text without the pattern prefix, msg.level
        // keep a deque of the last N entries with a rising sequence number;
        // for warn and above, find (level, module, text) and bump its count, or add a new problem
    }
    void flush_() override {}
};
```

**What the panel reads.**

- `entriesSince(seq)` returns the new lines since the last frame. This is cheap: a binary search on
  the sequence number.
- `problemCounts().lastSeq` changes only when a new problem arrives. Compare it each frame for
  "pause on error".

**Traps found while testing.**

1. Async loggers only exist after `init()` makes the thread pool. Tests and tools never call
   `init()`, so loggers made there need the same sinks, made synchronously. Otherwise the store stays
   empty in tests and only in tests.
2. A second sink can surface old bugs. The crash ring sink trimmed only the trailing newline, so
   multi-line messages such as Lua tracebacks broke "one message = one line". The fix is to fold
   inner `\n` and `\r` into spaces.
3. Logging is async, so a test must wait (bounded) for `lastSeq()` to reach the expected value
   before it checks the store.

**Verify.** `khy_tests --gtest_filter='EditorLog.*'` covers dedupe counts, `file:line` parsing,
ordering, and clear-keeps-output.

From the thread lesson file editor/phase1/lesson.md.
