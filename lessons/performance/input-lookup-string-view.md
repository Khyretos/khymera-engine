---
id: performance/input-lookup-string-view
title: Looking up an action by name builds no string
area: performance
kind: technique
status: queued
date: 2026-11-23
tasks: [120]
tags: [performance, input, string_view]
what: Every held("jump") built a std::string from the literal just to look it up.
why: Games ask for several actions a frame per player; a name over 15 characters made a heap allocation each time.
how: The input map's functions take std::string_view and its name table hashes views directly (transparent hashing), so no string is made.
purpose: When a map is keyed by strings and read by literals, take string_view and make the table transparent.
settings: []
proof: []
---

## What happened

`InputMap::held(const std::string&)` and its siblings turned every literal into a `std::string` before the lookup.

## The fix

The functions take `std::string_view`; `m_actionIndex` uses a hash and `std::equal_to<>` that accept views. Callers are unchanged: a `const char*`, a `std::string` or a view all work.

## How to check it

`InputMapLookup.FindsAnActionByAStringViewOfLongerText` (a view cut from longer text finds the action, the whole text does not). Timing: `InputMapSpeed.DISABLED_PrintsTheTimeOfALookup`, 7.5 ns before and 6.9 ns after in the cloud for a short name.

## Lesson

Take `std::string_view` for read-only lookups by name and key the table transparently; it costs nothing and removes an allocation for long names.
