---
id: process/an-apk-must-be-built-from-the-commit-it-names
title: "An APK carried an hours-old engine under the new commit's name"
area: process
kind: fix
status: queued
date: 2026-12-13
tasks: [G439]
tags: [android, apk, build stamp, phone, proof]
what: "A phone APK labelled with the newest commit held the morning's native library: a quoting bug skipped the build step and only the packaging ran."
why: "Nothing compared the version name with what the library was built from."
how: "build_apk.py refuses to package a game library whose embedded build commit is not the source's HEAD (or the commit in --version-name). The phone install step runs build-setup/android/check_apk_commit.py on the installed APK."
purpose: "Phone proof always comes from the build it names."
---
Proof: tools/ci/test_check_apk_commit.py; on the built APK, check_apk_commit.py passes for its own commit and fails for the older one.
