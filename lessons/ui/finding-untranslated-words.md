---
id: ui/finding-untranslated-words
title: A tool lists the words a game shows and the languages that lack them
area: ui
kind: technique
status: queued
date: 2026-11-23
tasks: [F84]
tags: [localization, tools, ui]
what: "Translators had no way to know which words of a game still lacked a translation, or whether a translation had lost a {placeholder}."
why: A game that says it supports Dutch and shows English in half its menus looks unfinished, and a lost {name} prints a hole.
how: "tools/locale/extract_strings.py reads the game's .rml, Lua and C++, compares with the language files, and prints errors, untranslated words, unused keys, or the file a new language needs."
purpose: Run it on a game before a release, and with --template to start a new language.
proof: []
---

## What happened

F84 shipped localization (tables, plurals, fonts) but not a way to find the words. The "not yet" note in docs/GAPS.md asked for a string-extraction tool.

## The fix

`tools/locale/extract_strings.py GAME_DIR` with `--strict` and `--template LANG`. English text in RML is the key, `@key` is a named key, Lua and C++ calls are found by pattern. A plural set without `other` is not a set to the loader (it reads it as a dotted key), so the tool does not call it one.

## How to check it

`python3 tools/locale/test_extract_strings.py`, and `python3 tools/locale/extract_strings.py games/showcase`: 11 words, 66 untranslated across the shipped languages, 0 errors.

## Lesson

Text built at run time can't be found by reading files, so write words as keys; and test an attribute value that holds a `>`, which a naive tag pattern cuts in half.
