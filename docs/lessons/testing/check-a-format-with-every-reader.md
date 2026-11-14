---
id: testing/check-a-format-with-every-reader
title: Check a data format against every tool that will read it
area: testing
kind: method
status: merged
date: 2026-11-14
tasks: [155]
tags: [yaml, front matter, lessons, parsers, data files]
what: The lessons' front matter passed our own parser, but PyYAML (which the docs site uses) read an unquoted 'on' as true.
why: A data file is read by more than one tool; each must see the same values, or the docs site and the MCP server disagree with the check.
how: A test parses every lesson with both parsers and compares; the writer and the checker now quote values YAML would change (on, off, yes, no, odd numbers).
purpose: Any data file a game ships (YAML, JSON) gets a test with the real readers, not only the writer's own parser.
source: task 155 cloud run
related: [testing/a-table-stays-true-if-a-script-writes-it]
---

## Lesson (tested)

A rule check that tests only the shape of a file lets through values another reader takes differently:
YAML reads an unquoted `on` as true, so the spray setting's default `on` came back from PyYAML as `True`.
`RealDatabase.test_pyyaml_reads_the_same_front_matter` caught it in the cloud. Check a data format against
the other tools that will read it, not only your own.
