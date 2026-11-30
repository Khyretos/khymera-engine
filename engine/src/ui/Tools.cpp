#include "khy/ui/Tools.h"

#include "ToolPlacement.h"

#include "khy/Gui.h"

#include <algorithm>

namespace khy::ui::tools {

void showWidgetCatalogue() {
    static bool placed = false;
    bool alwaysOpen = true;
    gui::showDemoWindow(&alwaysOpen);
    // The catalogue asks for 550x680 unscaled pixels at x 650: narrow and half off a phone's screen. Where that doesn't fit, place it
    // once beside or under the other panels. (gui::Cond::Once doesn't do: its own FirstUseEver call uses up the window's once.)
    const float s = gui::fontSize() / 13.0f;
    const glm::vec2 origin = gui::mainViewport()->workPos;
    const glm::vec2 view = gui::mainViewport()->workSize;
    if (placed || (view.x >= 1200.0f * s && view.y >= 700.0f * s)) return;
    placed = true;
    const bool tall = view.y >= view.x;
    // Under half the width in landscape, so the stacked panels on the left stay clear of it on a phone.
    const glm::vec2 size(std::min(550.0f * s, tall ? view.x - 16.0f * s : view.x * 0.47f), std::min(680.0f * s, tall ? view.y * 0.6f : view.y - 16.0f * s));
    // Right of (landscape) or under (portrait) the stacked panels.
    const glm::vec2 pos = !tall ? glm::vec2(origin.x + view.x - size.x - 8.0f * s, origin.y + 8.0f * s) : glm::vec2(origin.x + 8.0f * s, origin.y + view.y * 0.2f);
    gui::setWindowSize("Dear ImGui Demo", size);
    gui::setWindowPos("Dear ImGui Demo", pos);
}

void foldPanels(const std::vector<std::string>& names) {
    const float s = gui::fontSize() / 13.0f;
    for (size_t i = 0; i < names.size(); ++i) {
        const std::string id = "###" + names[i]; // titles carry icons (khy::ui::title): the id is what follows ###
        gui::setWindowCollapsed(id.c_str(), true, gui::Cond::Always);
        gui::setWindowPos(id.c_str(), glm::vec2(10 * s, (10 + 26 * static_cast<float>(i)) * s), gui::Cond::Always);
    }
}

void placeNextWindow(glm::vec2 pos, glm::vec2 size) { placeNextDebugWindow(glm::vec2(pos.x, pos.y), glm::vec2(size.x, size.y)); }

} // namespace khy::ui::tools
