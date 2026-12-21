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
    // In a third-person view the character stands on the crosshair, so the label keeps a share of the view's
    // width clear of it (a split screen's half is narrow: the fixed gap alone put it over the player's back).
    const float side = std::max(gap, 0.085f * (viewMax.x - viewMin.x));
    float x = cross.x + side;
    if (x + panel.x > viewMax.x - margin) x = cross.x - side - panel.x;
    float y = cross.y + gap * 0.4f;
    x = std::clamp(x, viewMin.x + margin, std::max(viewMin.x + margin, viewMax.x - margin - panel.x));
    y = std::clamp(y, viewMin.y + margin, std::max(viewMin.y + margin, viewMax.y - margin - panel.y));
    out.dotOnScreen = anchorVisible && anchor.x >= viewMin.x && anchor.x <= viewMax.x && anchor.y >= viewMin.y && anchor.y <= viewMax.y;
    out.dot = anchor;
    // The panel never covers the thing it names: with the dot under it (or right
    // against it) it moves off the shortest way that stays in the view and off
    // the crosshair.
    const float keep = 14.0f * scale;
    if (out.dotOnScreen && anchor.x > x - keep && anchor.x < x + panel.x + keep && anchor.y > y - keep && anchor.y < y + panel.y + keep) {
        const glm::vec2 tries[] = { { anchor.x + keep, y }, { anchor.x - keep - panel.x, y }, { x, anchor.y + keep }, { x, anchor.y - keep - panel.y } };
        glm::vec2 best{ x, y };
        float cost = -1.0f;
        for (const glm::vec2& t : tries) {
            const bool inView = t.x >= viewMin.x + margin && t.x + panel.x <= viewMax.x - margin && t.y >= viewMin.y + margin && t.y + panel.y <= viewMax.y - margin;
            const bool onCross = cross.x > t.x && cross.x < t.x + panel.x && cross.y > t.y && cross.y < t.y + panel.y;
            const float c = std::abs(t.x - x) + std::abs(t.y - y);
            if (inView && !onCross && (cost < 0.0f || c < cost)) { best = t; cost = c; }
        }
        x = best.x;
        y = best.y;
    }
    out.panelMin = { x, y };
    out.panelMax = { x + panel.x, y + panel.y };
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
