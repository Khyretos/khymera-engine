#pragma once

// GameNodes: the nodes that let a node graph build a game on its own (G20, G22, G23 of the lessons' gap list).
//
// The graph library is made from documented bindings (khy/LuaApi.h). The ones here are small helpers in a Lua table
// `node` (kePrelude below, loaded into every ScriptVM), each wrapping the real bindings (input, physics, models, camera)
// so one node does one plain thing: read a key, make a box, load a model, play an animation, move the camera, keep a list.
// A graph that uses them compiles to ordinary Lua calling `node.xxx(...)`: "Show Lua" teaches the real bindings too, because
// every helper is a few lines of Lua in docs/NODES.md.

#include "khy/LuaApi.h"

#include <vector>

namespace khy {

// The helper functions as nodes (table "node"): keys, shapes, models, animation, the camera and lists.
std::vector<ApiFunction> gameApiFunctions();
// The events they need that the engine runs every frame: "Every frame" (the Think hook).
std::vector<ApiEvent> gameApiEvents();
// The Lua that defines the `node` table (run once in the VM's own globals; scripts see it read-only).
const char* gameNodePrelude();

} // namespace khy
