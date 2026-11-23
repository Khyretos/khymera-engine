---
id: testing/a-fact-written-in-many-places-gets-a-check
title: A fact written in many places, or a rule about repo files, gets a small CI check
area: testing
kind: method
status: queued
date: 2026-11-23
tasks: [102e, 102f]
tags: [ci, docs, rule]
what: "check_cpp_standard.py makes the docs and website name the standard CMake builds with (C++20; they said C++17). check_no_addresses.py fails on a private network address in workflow and config files."
why: Both were fixed by hand before and came back. The one place for the standard is CMAKE_CXX_STANDARD; addresses belong in Forgejo secrets (OLLAMA_URL in lint-fix.yml).
how: Both scripts run in the dependencies CI job with a test; the address test plants addresses and leaves example addresses in prose alone.
purpose: Fix it once, and let CI notice when it drifts.
proof: []
---

The old address stays in git history; rewriting history is Kees's call. Kees must add the secret OLLAMA_URL on Forgejo (repository settings, Actions, Secrets) before the lint-fix job runs again.
