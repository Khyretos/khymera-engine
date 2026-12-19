---
id: testing/one-sheet-per-vehicle-with-the-rider-seated
title: "G669: one labelled sheet per vehicle with the rider seated, from six views"
area: testing
kind: method
status: queued
date: 2026-12-19
tasks: [G669, G668, G670]
tags: [vehicles, rider, proof, tools]
what: "The vehicle fit run gave five loose shots per vehicle (one side only) and log numbers apart from them; in the bus, school bus and town truck the close view showed only body panels, so a rider through the shell could not be seen."
why: "The shots were named by frame and nothing tied them to a vehicle, a view or the fit numbers, and the close camera sat inside a big cab with the body drawn solid."
how: "zz_vehfit.lua holds six views (front, back, left, right, top, close), draws the body 0.3 see-through (models.opacity) in the close view, and logs VFITSHOT <vehicle> | <view> | <frame>. tools/vehicles/vehfit_sheet.py reads those lines with VFIT, VFITP and VFITTILT and the build line, finds each shot by its frame number and writes one labelled sheet per vehicle plus an index.md with the flagged parts."
purpose: "Judge a seat fix (G668, G648) on the same sheets before and after: the flagged list in index.md going to 0, every view of every vehicle side by side."
---
Proof: tools/vehicles/test_vehfit_sheet.py (PC gate); a CB KHY_OPTION_VEHFIT=1 run on the PC turned into one sheet per vehicle.
