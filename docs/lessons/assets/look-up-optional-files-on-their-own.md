---
id: assets/look-up-optional-files-on-their-own
title: Look up optional files on their own, across every folder
area: assets
kind: method
status: merged
date: 2026-11-13
tasks: [138]
tags: [asset search, folders, ual2, mixamo]
what: A search returned the first folder that exists; later lookups of single files inherited it even when the file was elsewhere.
why: Assets went missing from the play folder.
how: Search each optional file across every candidate; keep the cheap early stop for callers that only need the folder.
source: job sheet TEST-138.md
---

## Lesson (tested)

When a search returns "the first folder that exists", every later lookup of a single file inherits that choice, and a folder can exist and still lack the file. Look up optional files on their own, across every candidate. Keep the cheap early stop for callers that only need the folder. The review caught that the first version had dropped that early stop for 45 other callers. Tested: the new test builds Kees's exact layout, and seven real programs in a copy of that layout found UAL2, UAL2_RM and the Mixamo clips from play/ and from the build.

From the job sheet TEST-138.md (task 138).
