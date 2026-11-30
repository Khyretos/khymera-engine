// The pickup callout's layout (khy/Callout.h).
#include "khy/Callout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace khy {

CalloutLayout layoutCallout(const glm::vec2& anchor, bool anchorVisible, const glm::vec2& cross, const glm::vec2& viewMin,
                            const glm::vec2& viewMax, const glm::vec2& panel, float gap, float scale) {
    CalloutLayout out;
    // The panel: right of and below the crosshair; left of it when no room on the right.
    const float margin = 12.0f * scale;
    float x = cross.x + gap;
    if (x + panel.x > viewMax.x - margin) x = cross.x - gap - panel.x;
    float y = cross.y + gap * 0.7f;
    x = std::clamp(x, viewMin.x + margin, std::max(viewMin.x + margin, viewMax.x - margin - panel.x));
    y = std::clamp(y, viewMin.y + margin, std::max(viewMin.y + margin, viewMax.y - margin - panel.y));
    out.panelMin = { x, y };
    out.panelMax = { x + panel.x, y + panel.y };
    out.dotOnScreen = anchorVisible && anchor.x >= viewMin.x && anchor.x <= viewMax.x && anchor.y >= viewMin.y && anchor.y <= viewMax.y;
    out.dot = anchor;
    if (!out.dotOnScreen) return out;
    // Where the line meets the panel: its left edge (the name row) when the
    // dot is to the left, the right edge when to the right, else the top.
    const float row = std::min(panel.y * 0.5f, 16.0f * scale);
    glm::vec2 to;
    if (anchor.x < out.panelMin.x) to = { out.panelMin.x, out.panelMin.y + row };
    else if (anchor.x > out.panelMax.x) to = { out.panelMax.x, out.panelMin.y + row };
    else to = { std::clamp(anchor.x, out.panelMin.x + 6.0f * scale, out.panelMax.x - 6.0f * scale), anchor.y < out.panelMin.y ? out.panelMin.y : out.panelMax.y };
    out.lineFrom = anchor;
    out.lineTo = to;
    return out;
}

std::string conditionText(float condition) {
    if (!(condition >= 0.0f)) return {};
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%%", int(std::lround(std::min(condition, 1.0f) * 100.0f)));
    return buf;
}

int conditionTier(float condition) {
    if (condition >= 0.6f) return 0;
    return condition >= 0.3f ? 1 : 2;
}

} // namespace khy
