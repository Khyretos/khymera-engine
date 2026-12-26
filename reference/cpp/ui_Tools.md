# khy/ui/Tools.h

The developer tool panels (F1): a few helpers for demos that show or arrange them.

- `void showWidgetCatalogue()`: The big window of every widget the tool UI has, placed beside or under the other panels where the screen is small (a phone). Call it every frame, from Module::renderUi.
- `void foldPanels(const std::vector<std::string>& names)`: Folds the named tool panels and stacks them in the top left corner. The names are the panel titles without their icon ("Performance", "Audio"). Call it once, after the panels exist (the second frame).
- `void placeNextWindow(glm::vec2 pos, glm::vec2 size)`: Where the next tool window goes the first time it opens (window points, scaled with the UI): pos and size.
