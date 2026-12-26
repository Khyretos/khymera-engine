---
id: platforms/the-android-test-key-password-is-never-in-the-source
title: "The Android test key's password lives beside the key, never in the source"
area: platforms
kind: fix
status: queued
date: 2026-12-05
tasks: [G235]
tags: [android, signing, keystore, password, release, secrets]
what: "build_apk.py held the local test key's password in plain text: a release blocker before the first public push (G235)."
why: "A password in the source is public with the first push and stays in every old commit; the upload and project keys already read theirs from env or a private file."
how: "A new test key gets a random password in <keystore>.password (chmod 600) and keytool reads it from the environment. An existing key needs that file once ($KHY_ANDROID_TEST_KEYSTORE_PASSWORD also works); $KHY_ANDROID_TEST_KEYSTORE moves the key. RELEASE_CHECKLIST: the old string goes in the history rewrite."
purpose: "Every Android build: no signing secret in git, on a command line or in a log."
---
docs/ANDROID.md "Signing" says where the key and its password are.
