#include "kke/ui/Panel.h"

#include <imgui.h>

#include <cstring>

namespace kke::ui {

namespace {
float scaleNow() { return ImGui::GetFontSize() / 13.0f; }
ImVec2 scaled(glm::vec2 v) { return ImVec2(v.x * scaleNow(), v.y * scaleNow()); }
} // namespace

bool Panel::begin(const std::string& title, bool* open, glm::vec2 pos, glm::vec2 size) {
    if (size.x != 0.0f || size.y != 0.0f) {
        ImGui::SetNextWindowPos(scaled(pos), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(scaled(size), ImGuiCond_FirstUseEver);
    }
    return ImGui::Begin(title.c_str(), open);
}

bool Panel::beginFixed(const std::string& title, glm::vec2 pos, glm::vec2 size) {
    ImGui::SetNextWindowPos(scaled(pos), ImGuiCond_Always);
    ImGui::SetNextWindowSize(scaled(size), ImGuiCond_Always);
    return ImGui::Begin(title.c_str());
}

void Panel::end() { ImGui::End(); }
bool Panel::appearing() { return ImGui::IsWindowAppearing(); }

void Panel::text(const std::string& s) { ImGui::TextUnformatted(s.c_str()); }
void Panel::wrapped(const std::string& s) { ImGui::TextWrapped("%s", s.c_str()); }
void Panel::separator(const std::string& label) {
    if (label.empty()) ImGui::Separator();
    else ImGui::SeparatorText(label.c_str());
}
void Panel::sameLine() { ImGui::SameLine(); }
void Panel::textDisabled(const std::string& s) { ImGui::TextDisabled("%s", s.c_str()); }
void Panel::textColored(uint32_t rgba, const std::string& s) { ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgba), "%s", s.c_str()); }

bool Panel::button(const std::string& label) { return ImGui::Button(label.c_str()); }
bool Panel::checkbox(const std::string& label, bool& value) { return ImGui::Checkbox(label.c_str(), &value); }
bool Panel::radio(const std::string& label, bool active) { return ImGui::RadioButton(label.c_str(), active); }

bool Panel::input(const std::string& label, std::string& value, const std::string& hint) {
    char buf[512];
    std::strncpy(buf, value.c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    const bool changed = hint.empty() ? ImGui::InputText(label.c_str(), buf, sizeof(buf)) : ImGui::InputTextWithHint(label.c_str(), hint.c_str(), buf, sizeof(buf));
    if (changed) value = buf;
    return changed;
}

void Panel::focusNextField() { ImGui::SetKeyboardFocusHere(); }
void Panel::setNextWidth(float width) { ImGui::SetNextItemWidth(width < 0.0f ? width : width * scaleNow()); }

bool Panel::slider(const std::string& label, float& value, float min, float max, const std::string& fmt) {
    return ImGui::SliderFloat(label.c_str(), &value, min, max, fmt.empty() ? "%.3f" : fmt.c_str());
}
bool Panel::slider(const std::string& label, int& value, int min, int max, const std::string& fmt) {
    return ImGui::SliderInt(label.c_str(), &value, min, max, fmt.empty() ? "%d" : fmt.c_str());
}
bool Panel::combo(const std::string& label, int& current, const std::vector<std::string>& items) {
    const char* shown = current >= 0 && current < static_cast<int>(items.size()) ? items[static_cast<size_t>(current)].c_str() : "";
    bool changed = false;
    if (ImGui::BeginCombo(label.c_str(), shown)) {
        for (size_t i = 0; i < items.size(); ++i) {
            const bool on = static_cast<int>(i) == current;
            if (ImGui::Selectable(items[i].c_str(), on) && !on) {
                current = static_cast<int>(i);
                changed = true;
            }
            if (on) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}
bool Panel::colorEdit(const std::string& label, glm::vec3& rgb) { return ImGui::ColorEdit3(label.c_str(), &rgb.x); }
bool Panel::section(const std::string& label, bool defaultOpen) { return ImGui::CollapsingHeader(label.c_str(), defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0); }
void Panel::tooltip(const std::string& s) {
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", s.c_str());
}

bool Panel::treeNode(const std::string& label, bool defaultOpen, int forceOpen) {
    if (forceOpen >= 0) ImGui::SetNextItemOpen(forceOpen != 0, ImGuiCond_Always);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth;
    if (defaultOpen) flags |= ImGuiTreeNodeFlags_DefaultOpen;
    return ImGui::TreeNodeEx(label.c_str(), flags);
}
void Panel::treePop() { ImGui::TreePop(); }

bool Panel::selectable(const std::string& label, bool selected, bool scrollToHere) {
    const bool clicked = ImGui::Selectable(label.c_str(), selected);
    if (scrollToHere) ImGui::SetScrollHereY();
    return clicked;
}

bool Panel::child(const std::string& id, glm::vec2 size) {
    return ImGui::BeginChild(id.c_str(), scaled(size), ImGuiChildFlags_Borders);
}
void Panel::endChild() { ImGui::EndChild(); }
void Panel::pushId(int id) { ImGui::PushID(id); }
void Panel::popId() { ImGui::PopID(); }
float Panel::rowHeight() { return ImGui::GetFrameHeightWithSpacing(); }
float Panel::fontSize() { return ImGui::GetFontSize(); }
glm::vec2 Panel::workArea() { return { ImGui::GetMainViewport()->WorkPos.x, ImGui::GetMainViewport()->WorkPos.y }; }
glm::vec2 Panel::workSize() { return { ImGui::GetMainViewport()->WorkSize.x, ImGui::GetMainViewport()->WorkSize.y }; }
bool Panel::wantsText() { return ImGui::GetIO().WantTextInput; }

} // namespace kke::ui
