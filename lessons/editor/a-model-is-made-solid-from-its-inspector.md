---
id: editor/a-model-is-made-solid-from-its-inspector
title: "Any model is made solid from its Inspector: box, convex or exact, parts with handles"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, physics, colliders, inspector, interactions]
what: "A user couldn't make a Synty road tile walkable: colliders hid under Interactions > Add > Collider, were boxes only, and gave no sign the model wasn't solid. The Inspector now has a Physics section: not solid / N parts, one click Box, Convex or Exact, + Box/Sphere/Capsule parts, rows that pick handles, a form per part."
why: "User 19 Dec 16:24 NL: 'make it physical, and then make like the bounding boxes ... simple boxes, or convex shapes where it does it automatically, or contact where it's the actual shape ... I just have no indication of how to do that'."
how: "interact::BodyForm on a body shape (interactions.json \"collider\"); ScriptInteractions bodyFor builds the sphere, capsule, convex hull or mesh from the copy's model; EditorInteractUi physicsInspector, drawCollider wireframes, gizmo R sizes a part."
purpose: "Whether a thing is solid, and how to make it so, is on the thing itself, one click away, for every copy, script-placed ones too."
proof: [engine/src/modules/EditorInteractUi.cpp, engine/src/modules/ScriptInteractions.cpp, tests/test_interactions.cpp, docs/EDITOR.md]
source: "EDITOR, user message 19 Dec 16:24 NL"
---

## How to check it

See docs/EDITOR.md "Physics: make a model solid (colliders)", and proof-recipe.md "Physics / colliders".
