---
id: process/a-new-docs-page-needs-its-line-in-the-manual-summary
title: "A new page under docs/ needs its own line in docs/manual/SUMMARY.md"
area: process
kind: fix
status: queued
date: 2026-12-20
tasks: [G781]
tags: [docs, manual, gate]
what: "G781 added docs/PATHS.md but no chapter line, so the strict manual build failed on the gate (No chapter: docs/PATHS.md) and the docs_site test test_summary_places_every_page with it. It is now listed beside Blockout levels in the editor part."
why: "The gate checks that every page under docs/ has a place in the manual; a page left out is missing from Help > Manual and the website."
how: "Add `- [Title](../PAGE.md)` in the part it belongs to, then run python3 tools/docs_site/book.py --strict <out> (a generator, no test run) to see no 'No chapter' line."
purpose: "Every new docs page reaches the offline manual and the site, and the gate stays green."
proof: [docs/manual/SUMMARY.md]
source: "gate on a5bb6ba30, 20 Dec"
---

## Keep in mind

Check SUMMARY.md in the same commit that adds a page under docs/.
