---
id: cloth/garment-rows-are-checked-on-dressed-pictures
title: "The garment rows are checked on pictures of a dressed UBC body, before and after"
area: cloth
kind: fix
status: queued
date: 2026-12-20
tasks: [G712, G714, G715, G717, G729]
tags: [garment, proof, pictures, ubc, layers]
what: "Five garment rows had only code and tests: no program sewed a garment on a UBC body and drew it, so a PC could not show how they look. Now one khy_tests case does, on one build, the old way next to the new."
why: "Coordinator, 20 Dec: the PCs need dressed pictures of G712, G714, G715, G717 and G729, before and after on one build."
how: "GarmentPictures.BeforeAndAfterOnAUbcBody (tests/test_garment_pictures.cpp) runs only with KHY_WRITE_GARMENT_PICTURES=<folder>; KHY_GARMENT_BODY picks the .fbx (default the UBC woman). It sews on body proxies with SewOptions switched per row, draws with a small software rasteriser (2x supersampled, no GPU) and writes one PNG per row: old way left, new way right, front over side. It prints the numbers each row is judged by. The jacket is sewn with the sewn shirt in the world as a cloth-only mesh: without it the jacket lay under the shirt on the chest."
purpose: "A row about how cloth looks gets a picture anyone can open, made the same way on every PC."
proof: [tests/test_garment_pictures.cpp]
source: "EDITOR, coordinator request 20 Dec"
---

## How to check it

`KHY_WRITE_GARMENT_PICTURES=<folder> khy_tests --gtest_filter=GarmentPictures.*` writes g712, g714, g715, g717 and g729 PNGs for the UBC woman. Set KHY_GARMENT_BODY to the UBC man's .fbx from the Universal Base Characters pack for his. In the cloud run on 02bad8adb (not proof): G712 old way the shirt goes on back to front; G714 the free skirt drops to her knees (waistband 0.56 m), held it stays at 1.00 m; G715 and G729 as described in the recipe. G717 showed no open seam either way on today's head (2.5 mm); its proof is the test AnOpenTopDownSewingIsSewnAgainAllAtOnce.

## The lesson

An outer layer is only outside the inner one if the inner one is in the world when the outer one is sewn: room in the cut alone does not keep it out.
