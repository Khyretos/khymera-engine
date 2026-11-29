#include "khy/ui/Overlay.h"

#include "khy/Gui.h"

namespace khy::ui::overlay {

namespace {
glm::vec2 v(glm::vec2 p) { return glm::vec2(p.x, p.y); }
} // namespace

glm::vec2 displaySize() { return { gui::displaySize().x, gui::displaySize().y }; }
glm::vec2 mousePos() { return { gui::mousePos().x, gui::mousePos().y }; }
float scale() { return gui::fontSize() / 13.0f; }

void circle(glm::vec2 c, float r, float t, uint32_t col) { gui::foregroundDrawList().addCircle(v(c), r, col, 0, t); }
void circleFilled(glm::vec2 c, float r, uint32_t col) { gui::foregroundDrawList().addCircleFilled(v(c), r, col); }
void rectFilled(glm::vec2 a, glm::vec2 b, uint32_t col, float rounding) { gui::foregroundDrawList().addRectFilled(v(a), v(b), col, rounding); }
void text(glm::vec2 at, const std::string& s, uint32_t col) { gui::foregroundDrawList().addText(v(at), col, s.c_str()); }
glm::vec2 textSize(const std::string& s) {
    const glm::vec2 t = gui::calcTextSize(s.c_str());
    return { t.x, t.y };
}

bool mouseOverToolWindow() { return gui::isWindowHovered(gui::HoveredFlags::AnyWindow | gui::HoveredFlags::AllowWhenBlockedByActiveItem); }
bool toolWantsText() { return gui::wantTextInput(); }

} // namespace khy::ui::overlay
