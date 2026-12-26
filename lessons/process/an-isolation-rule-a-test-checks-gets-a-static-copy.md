---
id: process/an-isolation-rule-a-test-checks-gets-a-static-copy
title: An isolation rule the C++ tests check also runs as a static check in the hand gate
area: process
kind: method
status: queued
date: 2026-12-19
tasks: [G913]
tags: [gate, guard, isolation, R7, cloud]
what: "Raw readers and writers round khy::isolation were caught only by Isolation.NoRawReadersOrOpenSettingsInGamesAndDemos and IsolationWrites.NoRawWritersInTheEditor, which need a PC build (Known mistake 48). Games' own writes were not checked at all: 17 raw writes in games and demos on 404fd35ac."
why: "The cloud threads have no compiler, so a raw std::ofstream in an editor panel cost a whole gate round; a game's raw write leaks once an editor runs that game's code with the write guard armed."
how: "tools/ci/check_isolation_io.py: the tests' rules line by line (the editor's file list read from the test itself, so they never differ) plus raw writes in games/ and demos/; file:line for each; 'R7 allowed' and why on purpose. Game writes now use isolation::ofstream, makeFolders, rename; env-named dumps and the player's own saves say R7 allowed."
purpose: "An isolation slip is caught in a second where there is no build."
proof: [tools/ci/check_isolation_io.py, tools/ci/test_check_isolation_io.py]
source: "LIST row G913 (QW, 19 Dec 2026)"
---

## The lesson

When a C++ test only reads the sources (a grep in a test), copy it as a Python check in the hand gate, so patches made
where nothing builds are held to it too. Read anything the two must share, such as the test's list of files, from the
test itself, so they can't drift apart. Check it both ways: it must flag a raw sample, and pass on the merged head
(after the fixes it found). It found EDITOR's town-layout Save (a raw std::ofstream, fixed in EDITOR's build-fixes patch)
and the 17 raw game writes the old tests never looked at.
