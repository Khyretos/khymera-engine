---
id: physics/metal-folds-and-tears
title: "Metal plates fold along a crease and tear where they stretch most"
area: physics
kind: technique
status: queued
date: 2026-11-25
tasks: [220]
tags: [destruction, metal, steel, aluminium, kevlar, dents, fold, tear, material]
what: "Steel and aluminium plates only dimpled: no crease from a big blow, and nothing ever tore, so steel and aluminium looked alike and Kevlar never frayed."
why: "Kees wants each material to break its own way: steel bends and tears only under a big force, aluminium tears sooner."
purpose: "A player can tell metals apart by hitting them: aluminium creases and tears open, steel holds against a pistol, Kevlar takes many rounds."
how: "kke::Dents::fold makes a straight-sided crease along a line through the hit and moves the shape dents measure from, so it stays. After every dent or fold, a triangle with a side stretched past tearStretch (MaterialInfo::stretch) is dropped: the hole opens at the hit. Values tuned on the dent mesh: steel 1.0, aluminium 0.7, Kevlar 0.55; crease steel 1500 J, aluminium 500 J."
---
Real elongation at break (steel ~25%, aluminium ~12%) tore everything at once: the cheap dent mesh bends far sharper than real metal, so stretch is a game number, tuned with a sweep of pistol, rifle and ball hits (tests/test_projectiles.cpp, Dents.MetalTearsWhereItIsStretchedMostAluminiumFirst).
The hole must open in the collision too (Kees's list, 2026-11-25: a ball bounced off a torn hole): Dents::solidParts cuts the plate into 10 cm squares, leaves out the torn ones and makes each row's run of the rest one box; the demo swaps the plate's static body for that compound at the start of its next update, never while contacts or bullets are being handled.
Counts move a little with where on the grid the hit lands; test the order (aluminium before Kevlar, steel never by a pistol), not exact counts.
