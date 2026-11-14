---
id: testing/a-table-stays-true-if-a-script-writes-it
title: A table stays true only if a machine can rebuild it
area: testing
kind: method
status: merged
date: 2026-11-12
tasks: [34b]
tags: [demo coverage, docs, ci, audit]
what: A hand-written demo audit is out of date at the next commit.
why: "'The doc and the code disagree' should be a CI failure, not an opinion."
how: The script that checks the table writes it; a cell is 'yes' only for evidence a script can find; check a sample by hand before trusting a detector.
source: job sheet TEST-34b.md
---

## Lesson (tested): a table stays true only if a machine can rebuild it

- A hand-written audit is out of date at the next commit. Here the table is written by the same script that checks it, so "the doc and the code disagree" is a CI failure, not an opinion.
- The trick is the evidence rule: a cell is "yes" only for something a script can find (a module in game.json, an engine type or Lua call in the game's own files). Things only a person can judge (stand-in, n/a) live in one small notes file, each with a reason.
- Comments are removed before searching. First try: block comments removed first, and a `// ... ui/*.rml` line opened a fake block comment that swallowed `app.setMood(...)` in rmlui_demo. Line comments must go first. A word search also read `crumble(` as `rumble(`; `\b` fixed it. Both showed up only by reading the cells against the source, so check a sample by hand before trusting a detector.
- Try it: add `"Audio"` to `games/water_demo/game.json` and run the check; it names the cell that changed.

From the job sheet TEST-34b.md (task 34b).
