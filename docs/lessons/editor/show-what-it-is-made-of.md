---
id: editor/show-what-it-is-made-of
title: "Pick a thing in the editor and see what it is made of, and change it live"
area: editor
kind: technique
status: queued
date: 2026-11-25
tasks: [220]
tags: [editor, inspector, material, density, strength, destruction, breakable, live]
what: "In the destruction demo you could not tell what anything was made of, nor how strong it was, without reading code."
why: "Kees: in the editor you can see what it's composed of: this is its density, this is its strength."
purpose: "Any game that says what its bodies are made of gets a Made of section in the Inspector, with every number editable."
how: "The game tags bodies (MaterialLibrary::tagBody) or gives a lookup (setBodyLookup) for pieces that differ; the scene list row says the material and the Inspector shows the shared MaterialInfo, written back with MaterialLibrary::set."
---
A change is for every object of that material, and the tooltip says so, plus when it shows: plates at their next hit, walls when built again.
The tooltips give real numbers to compare with (concrete 25 MPa crush, steel 250), so a beginner has a scale.
