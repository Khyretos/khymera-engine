#include "kke/ui/Overlay.h"

#include <imgui.h>

namespace kke::ui::overlay {

namespace {
ImVec2 v(glm::vec2 p) { return ImVec2(p.x, p.y); }
} // namespace

glm::vec2 displaySize() { return { ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y }; }
glm::vec2 mousePos() { return { ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y }; }
float scale() { return ImGui::GetFontSize() / 13.0f; }

void circle(glm::vec2 c, float r, float t, uint32_t col) { ImGui::GetForegroundDrawList()->AddCircle(v(c), r, col, 0, t); }
void circleFilled(glm::vec2 c, float r, uint32_t col) { ImGui::GetForegroundDrawList()->AddCircleFilled(v(c), r, col); }
void rectFilled(glm::vec2 a, glm::vec2 b, uint32_t col, float rounding) { ImGui::GetForegroundDrawList()->AddRectFilled(v(a), v(b), col, rounding); }
void text(glm::vec2 at, const std::string& s, uint32_t col) { ImGui::GetForegroundDrawList()->AddText(v(at), col, s.c_str()); }
glm::vec2 textSize(const std::string& s) {
    const ImVec2 t = ImGui::CalcTextSize(s.c_str());
    return { t.x, t.y };
}

bool mouseOverToolWindow() { return ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem); }
bool toolWantsText() { return ImGui::GetIO().WantTextInput; }

} // namespace kke::ui::overlay
