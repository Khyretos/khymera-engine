---
id: testing/a-cookbook-recipe-is-run-not-only-compiled
title: "A recipe that a row's proof names is run by a test, not only compiled"
area: testing
kind: technique
status: queued
date: 2026-12-13
tasks: [101]
tags: [cookbook, recipes, parts, tests]
what: "Row 101's proof names the parts_kinds cookbook recipe, but Cookbook.EveryLuaRecipeCompiles only compiles it. A recipe could break at run time (a renamed thing.* call, a part kind gone) and every test would stay green."
why: "Compiling a Lua file checks its syntax, not the API calls it makes or what they build."
how: "ScriptParts.TheCookbookRecipeBuildsItsThreeKindsFromParts reads docs/cookbook/recipes/parts_kinds.lua through KHY_SOURCE_DIR, runs it on the test fixture and checks the three things, their parts, the part added and the one removed, and the query."
---
Proof: the test passes on 3a34acf8a with row 101's commit.
