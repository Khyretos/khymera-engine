---
id: process/an-agent-reads-the-part-it-needs-and-the-end-of-a-build
title: "An agent reads the part of a big doc it needs, and a build's errors, not its whole output"
area: process
kind: method
status: queued
date: 2026-11-30
tasks: [rule]
tags: [agents, docs, build, tokens, logs]
what: "Kees's housekeeping review 2026-11-30: agents read docs/SCRIPTING.md (about 21k tokens), AGENT_TOOLS.md (9k) and AI_GUIDE.md (4k) whole, and pasted full build and test output into their context, filling it with lines nobody needed."
why: "Kees 2026-11-30 (housekeeping review, via the coordinator)."
how: "AGENTS.md rules 9 and 10. Rule 9: search the big docs (./khy docs WORDS, grep, or a read with an offset and limit). Rule 10: build and test output goes to a log; ./khy build and ./khy test now keep the whole output in <build>/agent/_/build.log and test.log and answer with errors, warnings or failures, the log's path and the last 30 lines only on failure (--json for one object)."
purpose: "Every agent session on the engine: context goes to the work, not to reference text and compiler chatter."
proof: [AGENTS.md, tools/agent/khy_agent.py]
source: "Kees 2026-11-30"
related: []
---

## How to check it

`./khy build khy_tests --json` prints one object with `errors`, `warnings` and `log`; the log file holds the whole compile. `./khy test 'Lessons*' --json` the same for the tests.
