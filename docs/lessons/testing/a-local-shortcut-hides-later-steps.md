---
id: testing/a-local-shortcut-hides-later-steps
title: A local copy in place of a download hides the steps after it
area: testing
kind: method
status: merged
date: 2026-11-13
tasks: [102h]
tags: [packaging, licences, cloud]
what: The cloud used a local model copy, so the packaging step's folder never existed there.
why: Steps after the build went untested.
how: When a build swaps a download for a local copy, create the folder the real download would make and test the later steps.
source: job sheet TEST-102h-licence.md
---

## Lesson (tested in the cloud)

A shortcut in my own set-up hid a step from me. The cloud points the build at a local copy of the model because the download site is blocked, so the folder the packaging script reads never existed in the cloud. When a cloud build replaces a download with a local copy, the steps after the build (packaging, licences) are not tested by it; check them by making the folder the real download would make.

From the job sheet TEST-102h-licence.md (task 102h).
