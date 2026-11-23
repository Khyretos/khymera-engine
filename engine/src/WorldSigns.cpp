// Signs in the world (kke/WorldSigns.h, task 220).
#include "kke/WorldSigns.h"

#include "kke/Application.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/Picking.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace kke {

uint32_t WorldSigns::add(Sign sign) {
    sign.reach = std::clamp(sign.reach, 1.0f, 500.0f);
    m_signs.push_back({ m_next, std::move(sign) });
    return m_next++;
}

const WorldSigns::Sign* WorldSigns::find(uint32_t id) const {
    for (const Entry& e : m_signs)
        if (e.id == id) return &e.sign;
    return nullptr;
}

bool WorldSigns::setText(uint32_t id, std::string title, std::string text) {
    for (Entry& e : m_signs)
        if (e.id == id) {
            e.sign.title = std::move(title);
            e.sign.text = std::move(text);
            return true;
        }
    return false;
}

bool WorldSigns::move(uint32_t id, const glm::vec3& position) {
    for (Entry& e : m_signs)
        if (e.id == id) {
            e.sign.position = position;
            return true;
        }
    return false;
}

bool WorldSigns::remove(uint32_t id) {
    const auto it = std::find_if(m_signs.begin(), m_signs.end(), [&](const Entry& e) { return e.id == id; });
    if (it == m_signs.end()) return false;
    m_signs.erase(it);
    return true;
}

std::vector<WorldSigns::Placed> WorldSigns::layout(const Camera& camera, const glm::vec2& viewport) const {
    std::vector<Placed> out;
    if (viewport.x < 1.0f || viewport.y < 1.0f) return out;
    const glm::mat4 view = glm::lookAt(camera.position, camera.target, camera.up);
    const glm::mat4 viewProj = engineProjection(camera.fovDegrees, viewport.x / viewport.y, camera.nearPlane, camera.farPlane) * view;
    for (const Entry& e : m_signs) {
        const float distance = glm::length(e.sign.position - camera.position);
        if (distance > e.sign.reach) continue;
        const glm::vec4 clip = viewProj * glm::vec4(e.sign.position, 1.0f);
        if (clip.w <= 1e-3f) continue; // behind the camera
        const glm::vec2 ndc = glm::vec2(clip) / clip.w;
        if (std::fabs(ndc.x) > 1.2f || std::fabs(ndc.y) > 1.2f) continue;
        Placed p;
        p.id = e.id;
        p.anchor = glm::vec2((ndc.x * 0.5f + 0.5f) * viewport.x, (ndc.y * 0.5f + 0.5f) * viewport.y);
        p.distance = distance;
        const float fadeFrom = 0.7f * e.sign.reach;
        p.alpha = distance <= fadeFrom ? 1.0f : std::clamp((e.sign.reach - distance) / (e.sign.reach - fadeFrom), 0.0f, 1.0f);
        p.scale = std::clamp(4.0f / std::max(distance, 0.1f), 0.7f, 1.0f);
        out.push_back(p);
    }
    std::sort(out.begin(), out.end(), [](const Placed& a, const Placed& b) { return a.distance > b.distance; });
    return out;
}

void WorldSigns::draw(const Camera& camera) const {
    if (m_signs.empty()) return;
    const glm::vec2 viewport(gui::displaySize().x, gui::displaySize().y);
    gui::DrawList dl = gui::backgroundDrawList();
    gui::Font* font = gui::font();
    for (const Placed& p : layout(camera, viewport)) {
        const Sign& s = *find(p.id);
        const float big = gui::fontSize() * 1.45f * p.scale, small = gui::fontSize() * 1.05f * p.scale;
        const float wrap = 300.0f * p.scale;
        const glm::vec2 titleSize = gui::fontTextSize(font, big, s.title.c_str());
        const glm::vec2 textSize = s.text.empty() ? glm::vec2(0.0f) : gui::fontTextSize(font, small, s.text.c_str(), nullptr, wrap);
        const glm::vec2 pad(big * 0.6f, big * 0.4f);
        const float w = std::max(titleSize.x, textSize.x) + 2.0f * pad.x;
        const float h = titleSize.y + (s.text.empty() ? 0.0f : textSize.y + pad.y * 0.5f) + 2.0f * pad.y;
        const glm::vec2 lo(p.anchor.x - w * 0.5f, p.anchor.y - h), hi(p.anchor.x + w * 0.5f, p.anchor.y);
        const float a = p.alpha;
        // The world buttons' prompt colours (RmlUi #10131ee0), with a thin light edge so it reads on a bright sky.
        dl.addRectFilled(lo, hi, ui::srgb(16.0f / 255.0f, 19.0f / 255.0f, 30.0f / 255.0f, 0.88f * a), big * 0.35f);
        dl.addRect(lo, hi, ui::srgb(1.0f, 1.0f, 1.0f, 0.25f * a), big * 0.35f);
        dl.addText(font, big, glm::vec2(lo.x + pad.x, lo.y + pad.y), ui::srgb(1.0f, 1.0f, 1.0f, a), s.title.c_str());
        if (!s.text.empty())
            dl.addText(font, small, glm::vec2(lo.x + pad.x, lo.y + pad.y + titleSize.y + pad.y * 0.5f), ui::srgb(0.82f, 0.85f, 0.9f, a), s.text.c_str(),
                       nullptr, wrap);
    }
}

} // namespace kke
