---
id: platforms/crash-dumps-world-text-screen-readers
title: Crash dumps, world text and screen readers
area: platforms
kind: technique
status: merged
date: 2026-11-01
tasks: [F85]
tags: [windows, crash, accessibility, screen reader]
what: Testing Windows crash handlers without Windows, and screen readers for world text.
why: Crash reports and accessibility on every platform.
how: Cross-compile with MinGW and run under Wine; see the body.
source: thread lesson file f85-screen-readers/lesson-world-text-and-screen-readers.md
---

## The lesson as written by its thread

### 1. Test Windows code without Windows
- Cross-compile with MinGW-w64 (`x86_64-w64-mingw32-g++-posix`) and run it under Wine.
- A crash handler needs a real crash to test. Spawn the test binary again as a child (`CreateProcess` with an env switch), crash the child, and check the files it leaves.
- `-fsyntax-only -Wall -Wextra -Werror` with the MinGW compiler catches most Windows-only build breaks in seconds.

Tested: under Wine 9, six crash kinds (segv, abort, uncaught throw, divide by zero, stack overflow, pure call) each left a report and a minidump. `addr2line` turned the top frame into main.cpp:18.

### 2. Text shaping: shape per script run, and never shape twice
- HarfBuzz must shape each run of one script with that script's rules. One script for the whole string breaks mixed text ("Score नमस्ते 日本").
- When the main font lacks a script, shape the whole stretch of missing letters with the fallback font. Shaping cluster by cluster breaks Devanagari conjuncts (क + ् + ष spans clusters).
- Text that is already shaped (our bidi step joins Arabic and reverses it into display order) must not be shaped again. The font would make ligatures of letters that only touch in display order.
- Emoji and punctuation keep their own clusters.

Tested: before/after screenshots of the same RML page. Hindi and Thai went from broken to right, and Arabic and emoji stayed the same. Run the test that should catch a regression against the old code, and make sure it fails there. The first Arabic test passed with the bug present and had to be rewritten.

### 3. A screen reader needs a tree, not speech
- Speaking focus changes helps, but a real screen reader (Orca, Narrator, NVDA) wants the platform's accessibility tree: roles, names, values, focus and bounds.
- Build that tree from the UI as plain data, which is unit-testable headless, and keep the platform bridge (AccessKit) thin.
- Ids can be element pointers, if you never dereference an id: look it up by walking the live tree.
- Send only the nodes that changed. A removed node shows up as a change in its parent's children.
- Never put a password field's text in the tree.

Tested: 5 headless RmlUi tests (roles, names, label lookup, password hidden, aria-hidden, focus, changed nodes).

### 4. Licences for a Rust dependency come with its crates
- A Rust library links in its crates. Each crate's notice must ship too.
- Read the Cargo.lock, take each crate's own licence files from cargo's registry folder, use the standard MIT text with the crate's authors when it ships no file, and fail on any licence outside the allowed list.

Tested: 137 AccessKit crates, every licence allowed.

From the thread lesson file f85-screen-readers/lesson-world-text-and-screen-readers.md.
