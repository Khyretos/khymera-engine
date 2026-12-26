# khy/EditorAnim.h

EditorAnim: the editor's Animation panel without the drawing (docs/EDITOR.md "The Animation panel"). What a live AnimPlayer is doing, as rows to draw: its layers, their states, mixer children under their mixer, each with its weight, time and events; where a mixer's children and parameter sit on its axis or plane; the events it fired, newest last. No ImGui here, so it is tested by itself (tests/test_editor_anim.cpp).

- `struct AnimRow`: One line of the panel's tree: a layer's state, or a mixer's child under it.
- `struct AnimLayerRow`: One row of the layers list: its index, weight and whether it adds on.
- `std::vector<AnimLayerRow> animLayers(AnimPlayer& player)`: Layer i's rows follow each other; a mixer's children come right under it (deepest last). layer() never makes layers here: only the ones there. Last, with layer -1, the states made but never played (what the game is ready to play: its jump, its fall...).
- `std::vector<AnimRow> animRows(AnimPlayer& player)`: The panel's tree rows in the same order: each layer's states with their mixers' children under them, then the states made but never played (layer -1).
- `const char* animKindName(AnimState::Kind kind)`: "Clip", "1D mixer", "2D mixer", "Manual mixer", "Custom".
- `struct AxisRange`: A 1D mixer's axis: every threshold and the parameter fit, with a little room each end.
- `float at(float v) const`: 0..1 across
- `float value(float t) const`: back from 0..1 across to the axis
- `AxisRange mixerAxis(const std::vector<float>& thresholds, float parameter)`: The range of a mixer's axis around a parameter.
- `struct PlaneRange`: A 2D mixer's plane: a square around every point and the parameter (around 0 when polar).
- `glm::vec2 at(glm::vec2 v) const`: 0..1 across, 0..1 up
- `glm::vec2 value(glm::vec2 t) const`: back from 0..1 across and up to the plane
- `PlaneRange mixerPlane(const std::vector<glm::vec2>& points, glm::vec2 parameter, bool polar)`: The range of a mixer's plane around a parameter.
- `std::vector<int> findClips(const AnimationSet& set, const std::string& query)`: The clips of a set whose names have every word of `query` in them (any case), by name. The name is the part after a rig's "Armature|", as the lists show it.
- `class AnimEventLog`: The events players fired, newest last, at most `capacity`.
- `struct Entry`: One fired event: when, which state, its key and name.
- `void feed(const std::vector<AnimPlayer::Fired>& fired, double dt)`: Takes this update's events (call once a frame with that frame's dt).
- `void clear()`: forgets the events (the clock runs on)
- `const std::deque<Entry>& entries() const`: oldest first
- `double now() const`: the log's clock: every dt fed so far
