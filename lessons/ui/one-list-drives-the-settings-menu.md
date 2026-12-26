---
id: ui/one-list-drives-the-settings-menu
title: One list drives the settings menu, the scripts and the tests
area: ui
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [settings, menu, translations]
what: "A settings menu written row by row drifts: saved but never shown, untranslated rows."
why: Every setting must reach the player in three languages.
how: One catalogue drives the menu rows, the Lua names and the tests.
source: thread lesson file lessons/settings-menu-one-list.md
---

## The lesson as written by its thread

**Problem.** A settings menu written row by row drifts. A new setting gets saved but never shown, a row stops being translated, and a script can't reach the value.

**Approach.** Keep one table (a catalog) of every setting: key, tab, label, hint, kind, range, and get/set functions on the settings struct. The menu builds its rows from the table, the Lua `settings.get/set` reads it by key, and the tests walk it.

**Tests that catch the drift (khymera-engine tests/test_settings_catalog.cpp):**
- Every field in settings.json has a row, or is on a short "not a row" list.
- Every row's value can be written and read back unchanged. Bad text is refused and numbers are clamped.
- Every label, hint and option has a Dutch and a Spanish line in assets/locales.
- Each quality preset matches itself, and High equals the defaults.

**Check it:** build, then `ctest -R SettingsCatalog`. Add a field to EngineSettings without a row and EverySavedSettingHasARow fails, naming the field.

**Gotcha.** Display changes (mode, resolution, monitor) can leave the player on a black screen. Always pair them with a timed "keep or go back" prompt that reverts on its own.

From the thread lesson file lessons/settings-menu-one-list.md.
