#pragma once

// The developer tool panels (F1): a few helpers for demos that show or arrange them.

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace kke::ui::tools {

// The big window of every widget the tool UI has, placed beside or under the other panels where the screen is small (a phone). Call it
// every frame, from Module::renderUi.
void showWidgetCatalogue();

// Folds the named tool panels and stacks them in the top left corner. The names are the panel titles without their icon
// ("Performance", "Audio"). Call it once, after the panels exist (the second frame).
void foldPanels(const std::vector<std::string>& names);

// Where the next tool window goes the first time it opens (window points, scaled with the UI): pos and size.
void placeNextWindow(glm::vec2 pos, glm::vec2 size);

} // namespace kke::ui::tools
