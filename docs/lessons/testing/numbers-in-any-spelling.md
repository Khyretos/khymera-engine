---
id: testing/numbers-in-any-spelling
title: Numbers in data files read in any spelling; a bad one names file and line
area: testing
kind: fix
status: merged
date: 2026-11-14
tasks: [160]
tags: [yaml, json, data files, numbers, effects, particles, parsers, errors, silent defaults]
what: "An effect file with opacity 0.900000 got opacity 0: the YAML reader keeps a number that would not write back with the same spelling as text (so version 1.10 stays '1.10'), and the reader tested is_number() and quietly used its default. Ten other readers did the same."
why: "A value that silently becomes 0 (or the default) looks like a bug in the effect, not in the file, and costs hours to find; Kees's tools and printf write numbers like 0.900000."
how: "Readers ask khy/DataFile.h for numbers. datafile::numberOf takes a JSON number or text in any number spelling (0.900000, 9e-1, -.5, +2, 5., 0x1F, 0o17); datafile::number<T>(object, key, fallback) and datafile::as<T>(value) use the fallback only for a missing key and throw datafile::BadValue for anything else; datafile::describe turns it into file:line: /flame/layers/0/opacity: 'lots' is not a number (pathOf finds the value, lineOf finds its line in the JSON or YAML text)."
purpose: "Never write `x.is_number() ? x.get<float>() : fallback` or `x.value('key', 1.0f)` on data a person or tool wrote. A wrong value must name the file, the line and the key."
source: "task 160, found by the 133j thread (test_particle_library had to print %g to dodge it)"
settings:
  - name: number spellings
    default: all
    range: decimals, exponents, signs, .5, 5., 0x, 0o
    does: what datafile::numberOf reads; .inf, .nan, 1,5 and values past a double are bad values
proof: [tests/test_data_numbers.cpp]
related: [testing/check-a-format-with-every-reader]
---

## Lesson (tested in the cloud)

1. A reader's fallback is for a missing key only. `is_number() ? get : fallback` turns every wrong
   value into the fallback without a word; nlohmann's `value("k", 1.0f)` throws a type error on
   text instead, which threw away the whole file (settings, sound visualizer) or would crash a
   reader with no catch (the goblin horde roster).
2. The YAML rule that keeps "1.10" as text is right for versions and codes, so the fix is on the
   reading side, as `datafile::text` already was for text fields: one helper for numbers, used
   everywhere.
3. File and line come for free from the parsed data: the bad value's address inside the parsed
   JSON gives its path (pathOf, depth first by address), and the path gives the line in the
   text (lineOf; JSON is parsed as YAML flow style after its comments are blanked). So readers
   only need `catch (const datafile::BadValue& bad)` where they know the file.
4. Readers that take a copy (`j.value("section", json())`) lose the address: take a reference
   into the parsed data instead.

## Readers changed

Effects (ParticleLibrary, all number, range, colour and curve fields; other effect errors now
start with the layer's file:line too), scenes (SceneFile), sound mappings (SoundLibrary),
engine settings, play blocks, hardware targets, item catalogs (Inventory), AI species, moods
(already refused a bad value; now read every spelling), the goblin horde roster, race tracks,
the racing wheel setup, climb race mountains, the sound visualizer settings, server leaderboard
scales, the game manifest's vram_mb, the input map's version and AI policies' hidden size.
Left alone: files only the engine writes and reads back (leaderboards, licences, tet meshes,
node graph positions, the legacy sandbox layout).

## Soucouyant result (2026-11-15)

Merged on soucouyant at bc73060d with the GCC 16 strict build: 2939 tests pass,
0 fail. A scan of the particles, goblin_horde and racing effect files found no
number that is still read as text.
