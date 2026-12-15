#include "khy/ui/Panel.h"

#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"

#include <cstring>

namespace khy::ui {

namespace {
float scaleNow() { return gui::fontSize() / 13.0f; }
glm::vec2 scaled(glm::vec2 v) { return glm::vec2(v.x * scaleNow(), v.y * scaleNow()); }
} // namespace

bool Panel::begin(const std::string& title, bool* open, glm::vec2 pos, glm::vec2 size) {
    if (size.x != 0.0f || size.y != 0.0f) {
        gui::setNextWindowPos(scaled(pos), gui::Cond::FirstUseEver);
        gui::setNextWindowSize(scaled(size), gui::Cond::FirstUseEver);
    }
    // G706 (row 158 audit: the showcase's "Khymera Showcase" tab sat bare among the editor's icon tabs in the bottom dock):
    // a game's panel gets the module-panel mark, as the engine's own panels have theirs. Its id stays "###<title>".
    if (title.find("##") == std::string::npos) return gui::begin(ui::title(ui::icons::tb::Tool, title.c_str()).c_str(), open);
    return gui::begin(title.c_str(), open);
}

bool Panel::beginFixed(const std::string& title, glm::vec2 pos, glm::vec2 size) {
    gui::setNextWindowPos(scaled(pos), gui::Cond::Always);
    gui::setNextWindowSize(scaled(size), gui::Cond::Always);
    return gui::begin(title.c_str());
}

void Panel::end() { gui::end(); }
bool Panel::appearing() { return gui::isWindowAppearing(); }
void Panel::foldNext() { gui::setNextWindowCollapsed(true, gui::Cond::Once); }

void Panel::text(const std::string& s) { gui::textUnformatted(s.c_str()); }
void Panel::wrapped(const std::string& s) { gui::textWrapped("%s", s.c_str()); }
void Panel::separator(const std::string& label) {
    if (label.empty()) gui::separator();
    else gui::separatorText(label.c_str());
}
void Panel::sameLine() { gui::sameLine(); }
void Panel::textDisabled(const std::string& s) { gui::textDisabled("%s", s.c_str()); }
void Panel::textColored(uint32_t rgba, const std::string& s) { gui::textColored(gui::toVec4(rgba), "%s", s.c_str()); }

bool Panel::button(const std::string& label) { return gui::button(label.c_str()); }
bool Panel::checkbox(const std::string& label, bool& value) { return gui::checkbox(label.c_str(), &value); }
bool Panel::radio(const std::string& label, bool active) { return gui::radioButton(label.c_str(), active); }

bool Panel::input(const std::string& label, std::string& value, const std::string& hint) {
    char buf[512];
    std::strncpy(buf, value.c_str(), sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    const bool changed = hint.empty() ? gui::inputText(label.c_str(), buf, sizeof(buf)) : gui::inputTextWithHint(label.c_str(), hint.c_str(), buf, sizeof(buf));
    if (changed) value = buf;
    return changed;
}

void Panel::focusNextField() { gui::setKeyboardFocusHere(); }
void Panel::setNextWidth(float width) { gui::setNextItemWidth(width < 0.0f ? width : width * scaleNow()); }

bool Panel::slider(const std::string& label, float& value, float min, float max, const std::string& fmt) {
    return gui::sliderFloat(label.c_str(), &value, min, max, fmt.empty() ? "%.3f" : fmt.c_str());
}
bool Panel::slider(const std::string& label, int& value, int min, int max, const std::string& fmt) {
    return gui::sliderInt(label.c_str(), &value, min, max, fmt.empty() ? "%d" : fmt.c_str());
}
bool Panel::combo(const std::string& label, int& current, const std::vector<std::string>& items) {
    const char* shown = current >= 0 && current < static_cast<int>(items.size()) ? items[static_cast<size_t>(current)].c_str() : "";
    bool changed = false;
    if (gui::beginCombo(label.c_str(), shown)) {
        for (size_t i = 0; i < items.size(); ++i) {
            const bool on = static_cast<int>(i) == current;
            if (gui::selectable(items[i].c_str(), on) && !on) {
                current = static_cast<int>(i);
                changed = true;
            }
            if (on) gui::setItemDefaultFocus();
        }
        gui::endCombo();
    }
    return changed;
}
bool Panel::colorEdit(const std::string& label, glm::vec3& rgb) { return gui::colorEdit3(label.c_str(), &rgb.x); }
bool Panel::section(const std::string& label, bool defaultOpen) { return gui::collapsingHeader(label.c_str(), defaultOpen ? gui::TreeNodeFlags::DefaultOpen : 0); }
void Panel::tooltip(const std::string& s) {
    if (gui::isItemHovered()) gui::setTooltip("%s", s.c_str());
}

bool Panel::treeNode(const std::string& label, bool defaultOpen, int forceOpen) {
    if (forceOpen >= 0) gui::setNextItemOpen(forceOpen != 0, gui::Cond::Always);
    int flags = gui::TreeNodeFlags::SpanAvailWidth;
    if (defaultOpen) flags |= gui::TreeNodeFlags::DefaultOpen;
    return gui::treeNodeEx(label.c_str(), flags);
}
void Panel::treePop() { gui::treePop(); }

bool Panel::selectable(const std::string& label, bool selected, bool scrollToHere) {
    const bool clicked = gui::selectable(label.c_str(), selected);
    if (scrollToHere) gui::setScrollHereY();
    return clicked;
}

bool Panel::child(const std::string& id, glm::vec2 size) {
    return gui::beginChild(id.c_str(), scaled(size), gui::ChildFlags::Borders);
}
void Panel::endChild() { gui::endChild(); }
void Panel::pushId(int id) { gui::pushId(id); }
void Panel::popId() { gui::popId(); }
float Panel::rowHeight() { return gui::frameHeightWithSpacing(); }
float Panel::fontSize() { return gui::fontSize(); }
glm::vec2 Panel::workArea() { return { gui::mainViewport()->workPos.x, gui::mainViewport()->workPos.y }; }
glm::vec2 Panel::workSize() { return { gui::mainViewport()->workSize.x, gui::mainViewport()->workSize.y }; }
bool Panel::wantsText() { return gui::wantTextInput(); }

} // namespace khy::ui
