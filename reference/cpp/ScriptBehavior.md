# khy/ScriptBehavior.h

ScriptBehavior: the behaviour trees Lua scripts run with bt.* (docs/AI.md "Behaviour trees").

- `class ScriptBehavior`: A leaf answers "success", "failure" or "running" (true and false work too; nothing at all counts as success). Trees live as long as the script that made them.
- `void bind(ScriptVM& vm)`: Adds the bt table (bt.create, define, tick ...) to `vm`.
- `void release(const std::string& source)`: Frees the trees, the subtree definitions and the Lua functions `source` made.
- `size_t treeCount() const`: How many trees there are.
- `ai::BehaviorTree* tree(int id)`: A tree by id, or null.
- `std::vector<int> ids() const`: The ids of the trees there are, oldest first (the editor's list).
- `std::string sourceOf(int id) const`: The script that made tree `id` ("" when there is none).
- `bool setFrozen(int id, bool frozen)`: The editor's pause: a frozen tree answers bt.tick with its last answer and runs nothing, so a leaf can be looked at; step(id) lets the next bt.tick through once. False when there is no such tree.
- `bool frozen(int id) const`: whether tree `id` is frozen (false when there is none)
- `bool step(int id)`: lets one bt.tick through a frozen tree
- `int createDefined(const std::string& name, std::string& error)`: From C++ (a state machine state that runs a behaviour, G158): a new tree of the bt.define'd tree `name`, owned by the script that defined it (freed with it). 0 with `error` when there is no such tree or too many trees.
- `bool tickTree(int id, float dt, ai::BtStatus* status, std::string& error)`: One tick of tree `id` outside any Lua call (its leaves run on the main Lua state); the frozen and stepping rules are bt.tick's. False with `error` when a leaf failed or there is no such tree; `status` gets the answer.
- `bool destroyTree(int id)`: Frees a tree made by createDefined (or bt.create). False when there is none or it is ticking.
