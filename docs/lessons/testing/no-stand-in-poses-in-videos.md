---
id: testing/no-stand-in-poses-in-videos
title: A video never goes out with stand-in poses or missing assets
area: testing
kind: direction
status: standing
date: 2026-11-12
tasks: [46c]
tags: [capture, video, stand-in, missing asset, log, animations]
what: Before any capture goes to Kees, read the run log for stand-in or missing-asset warnings and re-record if there are any.
why: A missing UAL2.fbx silently fell back to hand-made stand-in poses; Kees judged them "absolutely horrendous" and lost trust in the animation work.
how: tools/ci/check_capture_log.py reads the run log and exits non-zero on a stand-in or missing-asset line; tools/anim_weight/record*.sh call it; the demos show a red MISSING ASSETS banner (kke::assetwarn, AssetWarningModule); tools/templates/TEST-job-sheet.md lists the check.
purpose: Judge a game's look only with its full asset set.
kees: absolutely horrendous
source: Kees 2026-11-12 (ground-mist-walk.mp4)
related: [assets/test-with-the-target-asset-set]
---

## The warning to look for

`UAL2.fbx not in build/bin/assets/animations: vault and climb use stand-in poses` (and any
"missing asset" line). The cloud usually lacks packs, so cloud stills are never a look check.
