---
id: editor/name-colours-by-their-job
title: Name colours by their job; a theme is a table
area: editor
kind: technique
status: merged
date: 2026-11-12
tasks: [themes]
tags: [editor, themes, colours, contrast, accessibility]
what: Four editor themes needed no change in any of the 12 panel files.
why: Themes and accessibility stay cheap when no panel names a raw colour.
how: "Panels ask for ui::colour(Colour::Plum) (the panel) or Colour::Mist (the text); each theme is one table row. Tests compute contrast for every theme: 4.5 for text, 3 for icons."
purpose: Game UIs name colours by role too, so a colour-blind or light theme is one row.
source: job sheet TEST-themes
---

## Lesson (tested)

Contrast = (lighter + 0.05) / (darker + 0.05) on the colours' luminance. The tests caught two colours that
fell just short (4.43 and 4.41) before any picture was taken. What numbers did not catch: a white check box
on a near-white panel, found in the first picture and fixed with a line around fields, now a test too.
Numbers for what can be measured, a picture for the rest.

Try it: change a theme's Muted colour to a pale one in `kLooks`, run
`kke_tests --gtest_filter='EditorUi.*'`, and two tests fail naming the theme.
