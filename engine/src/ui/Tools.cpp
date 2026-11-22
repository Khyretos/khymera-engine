#include "kke/ui/Tools.h"

#include "kke/ImGuiPlacement.h"

#include <imgui.h>

#include <algorithm>

namespace kke::ui::tools {

void showWidgetCatalogue() {
    static bool placed = false;
    bool alwaysOpen = true;
    ImGui::ShowDemoWindow(&alwaysOpen);
    // The catalogue asks for 550x680 unscaled pixels at x 650: narrow and half off a phone's screen. Where that doesn't fit, place it
    // once beside or under the other panels. (ImGuiCond_Once doesn't do: its own FirstUseEver call uses up the window's once.)
    const float s = ImGui::GetFontSize() / 13.0f;
    const ImVec2 origin = ImGui::GetMainViewport()->WorkPos;
    const ImVec2 view = ImGui::GetMainViewport()->WorkSize;
    if (placed || (view.x >= 1200.0f * s && view.y >= 700.0f * s)) return;
    placed = true;
    const bool tall = view.y >= view.x;
    const ImVec2 size(std::min(550.0f * s, tall ? view.x - 16.0f * s : view.x * 0.6f), std::min(680.0f * s, tall ? view.y * 0.6f : view.y - 16.0f * s));
    // Right of (landscape) or under (portrait) the stacked panels.
    const ImVec2 pos = !tall ? ImVec2(origin.x + view.x - size.x - 8.0f * s, origin.y + 8.0f * s) : ImVec2(origin.x + 8.0f * s, origin.y + view.y * 0.2f);
    ImGui::SetWindowSize("Dear ImGui Demo", size);
    ImGui::SetWindowPos("Dear ImGui Demo", pos);
}

void foldPanels(const std::vector<std::string>& names) {
    const float s = ImGui::GetFontSize() / 13.0f;
    for (size_t i = 0; i < names.size(); ++i) {
        const std::string id = "###" + names[i]; // titles carry icons (kke::ui::title): the id is what follows ###
        ImGui::SetWindowCollapsed(id.c_str(), true, ImGuiCond_Always);
        ImGui::SetWindowPos(id.c_str(), ImVec2(10 * s, (10 + 26 * static_cast<float>(i)) * s), ImGuiCond_Always);
    }
}

void placeNextWindow(glm::vec2 pos, glm::vec2 size) { placeNextDebugWindow(ImVec2(pos.x, pos.y), ImVec2(size.x, size.y)); }

} // namespace kke::ui::tools
