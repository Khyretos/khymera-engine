---
id: platforms/windows-drive-letters-are-not-protocols
title: A Windows drive letter is a path to RmlUi, not a URL protocol
area: platforms
kind: fix
status: queued
date: 2026-11-23
tasks: [rule]
tags: [windows, rmlui, urls]
what: "RmlUi logged Malformed protocol identifier for every path starting with C:/ on Windows, 25 times per run."
why: A URL parser that splits at the first colon takes the drive letter for a protocol, and the path is then refused.
how: "patch_rmlui.cmake makes URL::SetURL treat one letter, a colon and a slash as a drive letter; tests/test_rml_url.cpp pins it, and two letters before the colon still count as a malformed protocol."
purpose: "Check Windows logs for URL errors after a third-party update; the patch fails loudly when the RmlUi source changes."
proof: []
---

## What happened

windows-runner's log showed the same RmlUi error 25 times in one run.

## The fix

A patch of the fetched RmlUi source (idempotent, like the other patches in build-setup/cmake).

## How to check it

`khy_tests --gtest_filter='RmlUrl.*'`; on Windows, the log has no "Malformed protocol" lines.

## Lesson

Test third-party path handling with a drive letter, not only with the Linux paths the cloud uses.
