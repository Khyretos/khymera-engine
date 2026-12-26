# khy/ai/AiScript.h

The AI core in Lua, as `ai.*` (docs/AI.md "Lua"), documented so every binding is also a node in the node graph (khy/NodeGraph.h) and so the Simple palette's animal recipes are graphs of real blocks (docs/PLAY_TO_MAKE.md). Ids are the game's thing ids.

- `std::vector<ApiFunction> aiApiFunctions()`: Events (hook.Add(name, id, function(e) ... end)): "Spotted"     { who, what }          who noticed what "LostSight"   { who, what } "Heard"       { who, where, by } "Scared"      { who, of }            started running away "Calmed"      { who } "Attacks"     { who, target }        in reach: the game deals the damage "Arrived"     { who, at, thing }     reached where it was sent (thing: fetch target) "StartsDoing" { who, action }        "graze", "flee", "order_follow", ... "Crosses"     { who, kind, from, to } set off over a navmesh link: "jump", "ladder", "drop" "Lands"       { who, kind, at }      reached the link's far end
- `std::vector<ApiEvent> aiApiEvents()`: the events above, documented the same way
- `void bindAi(ScriptVM& vm, AiWorld& world, LocateFn locate)`: Binds ai.* over `world`; `world` must outlive `vm`.
- `void fireAiEvents(ScriptVM& vm, const std::vector<AiEvent>& events)`: Runs the Lua hooks for a batch of AiWorld::takeEvents().
