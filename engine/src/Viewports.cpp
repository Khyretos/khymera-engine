#include "khy/Viewports.h"

#include <algorithm>
#include <cmath>

namespace khy {

std::vector<ViewRect> splitScreen(int count, bool sideBySide) {
    switch (std::clamp(count, 1, 4)) {
    case 1: return { { 0.0f, 0.0f, 1.0f, 1.0f } };
    case 2:
        if (sideBySide) return { { 0.0f, 0.0f, 0.5f, 1.0f }, { 0.5f, 0.0f, 0.5f, 1.0f } };
        return { { 0.0f, 0.0f, 1.0f, 0.5f }, { 0.0f, 0.5f, 1.0f, 0.5f } };
    case 3: return { { 0.0f, 0.0f, 0.5f, 0.5f }, { 0.5f, 0.0f, 0.5f, 0.5f }, { 0.0f, 0.5f, 0.5f, 0.5f } };
    default:
        return { { 0.0f, 0.0f, 0.5f, 0.5f }, { 0.5f, 0.0f, 0.5f, 0.5f }, { 0.0f, 0.5f, 0.5f, 0.5f }, { 0.5f, 0.5f, 0.5f, 0.5f } };
    }
}

std::vector<ViewRect> playerViews(const std::vector<bool>& in, bool split, bool sideBySide) {
    // A player who is not in has no part of the window (w = h = 0); one player in, or no split: the whole window.
    std::vector<ViewRect> out(in.size(), ViewRect{ 0.0f, 0.0f, 0.0f, 0.0f });
    const int n = static_cast<int>(std::count(in.begin(), in.end(), true));
    if (!split || n <= 1) {
        for (size_t i = 0; i < in.size(); ++i)
            if (in[i]) out[i] = ViewRect{};
        return out;
    }
    const std::vector<ViewRect> rects = splitScreen(n, sideBySide);
    size_t k = 0;
    for (size_t i = 0; i < in.size(); ++i)
        if (in[i]) out[i] = rects[std::min(k++, rects.size() - 1)];
    return out;
}

ViewRect pictureInPicture(int corner, float size, float margin) {
    size = std::clamp(size, 0.05f, 1.0f);
    margin = std::clamp(margin, 0.0f, (1.0f - size) * 0.5f);
    ViewRect r{ margin, margin, size, size };
    if (corner == 1 || corner == 3) r.x = 1.0f - margin - size;
    if (corner == 2 || corner == 3) r.y = 1.0f - margin - size;
    return r;
}

PixelRect viewPixels(const ViewRect& r, PixelSize extent) {
    auto px = [](float f, uint32_t n) {
        return static_cast<int32_t>(std::lround(std::clamp(f, 0.0f, 1.0f) * static_cast<float>(n)));
    };
    const int32_t x0 = px(r.x, extent.width), x1 = px(r.x + r.w, extent.width);
    const int32_t y0 = px(r.y, extent.height), y1 = px(r.y + r.h, extent.height);
    return { x0, y0, static_cast<uint32_t>(std::max(0, x1 - x0)), static_cast<uint32_t>(std::max(0, y1 - y0)) };
}

float viewAspect(const ViewRect& r, PixelSize extent) {
    const PixelRect p = viewPixels(r, extent);
    return p.height ? static_cast<float>(p.width) / static_cast<float>(p.height) : 1.0f;
}

WindowCanvas windowCanvas(const std::vector<PixelSize>& windows) {
    WindowCanvas c;
    c.windows.reserve(windows.size());
    uint32_t x = 0;
    for (const PixelSize& w : windows) {
        const bool shown = w.width > 0 && w.height > 0;
        c.windows.push_back({ static_cast<int32_t>(x), 0, shown ? w.width : 0u, shown ? w.height : 0u });
        if (!shown) continue;
        x += w.width;
        c.size.height = std::max(c.size.height, w.height);
    }
    c.size.width = x;
    return c;
}

ViewRect viewInCanvas(const ViewRect& r, const PixelRect& window, PixelSize canvas) {
    if (canvas.width == 0 || canvas.height == 0) return r;
    const float cw = static_cast<float>(canvas.width), ch = static_cast<float>(canvas.height);
    const float ww = static_cast<float>(window.width), wh = static_cast<float>(window.height);
    return { (static_cast<float>(window.x) + r.x * ww) / cw, (static_cast<float>(window.y) + r.y * wh) / ch, r.w * ww / cw, r.h * wh / ch };
}

} // namespace khy
