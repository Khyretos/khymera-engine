---
id: testing/rule-out-the-cheap-cause-first
title: "Rule out the cheap cause first: reverse the walk and compare"
area: testing
kind: method
status: merged
date: 2026-11-13
tasks: [146]
tags: [clang-tidy, order, libclang, tools]
what: The suspect was walk order; the real failure was a libclang without its builtin headers.
why: The cheap test settles the guess in a minute.
how: Run the tool with os.walk reversed and compare; reproduce the real failure with the same wheel.
source: job sheet TEST-146.md
---

## Lesson

Sorting the walk is the cheap half: before blaming walk order, run the tool with os.walk reversed and compare. Here
the order was already safe and the real failure was a libclang without its builtin headers, reproduced in the cloud
with the pip wheel.

From the job sheet TEST-146.md (task 146).
