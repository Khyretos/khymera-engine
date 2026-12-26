# khy/ui/GraphEditor.h

The node graph window of play-to-make's Intermediate level (docs/PLAY_TO_MAKE.md), in RmlUi and styled after Drawflow (github.com/jerosoler/drawflow, MIT): white rounded blocks with a coloured head, round ports on their edges, soft curved wires, a dotted canvas. Drawflow is a JavaScript library, so its look (the RCSS in GraphEditor.cpp) and its way of working are ported, not its code.

- `class GraphEditor`: Made for fingers and gamepads as much as a mouse (one finger and the gamepad's cursor are the mouse): - Blocks are added by tapping them in the list on the left (they land in the middle of the view), or by dragging a wire from a port into empty space, which offers only the blocks that fit it and wires them up. - A wire is made by dragging from a port to another; dragging from a wired input picks that wire up again. Tapping a wire or a block selects it and shows a round x to remove it. - Values change with - / + buttons and by tapping through choices, so typing is rarely needed. - Drag the empty canvas to move around; the wheel, pinch, the zoom buttons or the triggers zoom. pan()/zoom() take two-finger gestures and the right stick (the sandbox routes them here). - Group, then tap blocks, then Make a block: they become your own block (khy::NodeGraph::makeBlock), listed under My blocks. Open on it shows inside, where its Start has its name; Back goes out again. - New block makes an empty one of your own to build from nothing; its Start and End have "+ In" / "+ Out" to give it values in and out, each with a type button and an x. - Variables (the list's top): + New variable, then each one has a name, a type, a start value, "Each thing" or "Shared", and a Get and a Set block to add.
- `void attach(khy::UiModule& ui)`: Shows it with this UI; before the UI runs the editor stays closed.
- `void detach()`: Closes the page; before the UI shuts down.
- `void open(khy::NodeGraph* graph, const khy::NodeLibrary* library, std::string title)`: Starts editing `graph` (kept by pointer: it must outlive the edit or be reopened). `title` is what it belongs to: "Bat", "Level", ...
- `void close()`: 
- `bool isOpen() const`: 
- `void raise()`: Puts its page over the others (a game's HUD that comes to the front again must not cover it).
- `const khy::NodeGraph* graph() const`: 
- `void setCompiled(const khy::CompiledGraph& compiled, const std::string& shownLua)`: What the last compile said, shown on the blocks, and the Lua it made.
- `void setRuntimeError(int node, const std::string& message)`: A Lua error while it ran, on node `node` (0: the graph as a whole).
- `void ran(int node)`: `node` just ran: it and the wires into it light up for a moment.
- `void saw(int node, const std::string& pin, const std::string& text)`: A value just went along the wire into `pin` of `node` (CompileOptions:: watch): shown on that input as "= 7" while the game plays.
- `void setBlockChoices(std::vector<std::string> blocks)`: The block ids a "What" port can be set to, in palette order.
- `void allowToLua(bool on)`: One thing's own graph can be turned into plain Lua ("Write Lua"): the button shows only when allowed, and update() says ToLua (and closes) when it is pressed.
- `enum class Result : uint8_t`: 
- `Result update(float dt, const glm::vec2& mouse, bool mouseDown)`: Once a frame. `mouse`: the pointer in window points and whether the (first) button is down; drags follow it even off the window. Changed: recompile and reload. Moved: only positions changed (save, don't restart the graph).
- `bool contains(const glm::vec2& point) const`: Whether a point (window points) is on the editor.
- `void pan(const glm::vec2& deltaPoints)`: 
- `void zoom(float steps, const glm::vec2& aroundPoints)`: + in, - out
- `void removeSelected()`: 
- `void showAll()`: 
- `struct Wire`: For the wires element: what to draw.
- `const std::vector<Wire>& wires() const`: 
- `glm::vec2 gridOffset() const`: 
- `float zoomLevel() const`: 
- `void onMouseDown(Element target, const glm::vec2& px)`: The listener's entry points (events on the document).
- `void onClick(Element target)`: 
- `void onValue(Element target, const std::string& value)`: 
- `void onScroll(float delta, const glm::vec2& px)`: 
