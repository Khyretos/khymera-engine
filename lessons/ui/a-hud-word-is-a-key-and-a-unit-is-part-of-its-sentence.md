---
id: ui/a-hud-word-is-a-key-and-a-unit-is-part-of-its-sentence
title: A HUD word is a key, and a unit belongs inside its sentence
area: ui
kind: fix
status: queued
date: 2026-11-23
tasks: [rule]
tags: [localization, hebrew, hud]
what: "The showcase HUD showed Standing m/s 0.0 in Hebrew: English literals, and the unit apart from the number."
why: In a right-to-left line the order of number and unit is the language's to choose, and English words stay English when a C++ HUD never asks Localization.
how: hud.* keys in assets/locales for every language, and hud.speed is "{value} m/s" (Hebrew writes its own unit). Test Localization.EveryLanguageHasTheHudWordsAndTheSpeedTakesAValue.
purpose: A new game HUD reads like the language it is shown in; tools/locale/extract_strings.py finds the keys.
proof: []
---

Check on the PC with KHY_LANGUAGE=he and the showcase game: the state word in Hebrew, the speed with its Hebrew unit, "תפריט" beside Esc.
