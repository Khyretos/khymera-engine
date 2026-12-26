---
id: process/cpp-api-ratchet-drift
title: "The C++ API comment ratchet drifted to 2070 against 1833 with nobody running it"
area: process
kind: fix
status: queued
date: 2026-12-08
tasks: [rule]
tags: [docs, cpp-api, ratchet, td-21]
what: "gen_cpp_api --ratchet failed on n109: 2070 public names with no comment, baseline 1833."
why: "About 65 commits from every thread since 29 Nov added names with no comment (top: dev console 15, hitch log and trailer 13, surf 9); 58 were already over at the khy rename. The check runs in tools/ci but no thread ran it before bundling."
how: "Comments on the 185 names added since 30 Nov plus 55 in khy/ui (FormPanel, Page, Panel); baseline lowered to 1817."
purpose: "Run python3 tools/editor/gen_cpp_api.py --ratchet before every bundle; every new public name in engine/include gets a comment."
---
Measured with a copy of gen_cpp_api.scan on git archive snapshots of first-parent commits (count of names
with no comment): 1893 on 30 Nov, 1956 on 6 Dec, 2070 on n109. The commits that added them: git blame on each
new declaration line. Check: `python3 tools/editor/gen_cpp_api.py --ratchet` prints 1817 of 15764, baseline 1817.
