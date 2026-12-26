#pragma once

#include <nlohmann/json.hpp>

#include <utility>
#include <vector>

namespace khy::editor {

// A panel's change to the JSON it is showing (Effects, Sound Graph). A panel is halfway through drawing `current` when a
// slider or button in it makes the change, and what it still draws this frame points into the old value. So the old value
// is not freed: it moves, with every node where it was, into the undo list (`step`), or into `kept` for a change that
// joins the step before it (a drag). R44, R47: it was copied and freed, and the panel read freed memory.
inline void replaceKeepingOld(nlohmann::json& current, nlohmann::json next, bool step, std::vector<nlohmann::json>& undo, nlohmann::json& kept) {
    if (step) undo.push_back(std::move(current));
    else kept = std::move(current);
    current = std::move(next);
}

} // namespace khy::editor
