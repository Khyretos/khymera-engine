# khy/GameNodes.h

GameNodes: the nodes that let a node graph build a game on its own (G20, G22, G23 of the lessons' gap list).

- `std::vector<ApiFunction> gameApiFunctions()`: The helper functions as nodes (table "node"): keys, shapes, models, animation, the camera and lists.
- `std::vector<ApiEvent> gameApiEvents()`: The events they need that the engine runs every frame: "Every frame" (the Think hook).
- `const char* gameNodePrelude()`: The Lua that defines the `node` table (run once in the VM's own globals; scripts see it read-only).
