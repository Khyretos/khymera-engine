// Credit: see khy/WorldSigns.h.
// Signs in the world (khy/WorldSigns.h, task 220).
#include "khy/WorldSigns.h"

#include "khy/Application.h"
#include "khy/Picking.h"
#include "khy/modules/UiModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace khy {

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

WorldSigns::Sign* WorldSigns::edit(uint32_t id) {
    for (Entry& e : m_signs)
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
    if (m_covered || viewport.x < 1.0f || viewport.y < 1.0f) return out;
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
        p.scale = std::clamp(5.0f / std::max(distance, 0.1f), 0.6f, 1.0f);
        out.push_back(p);
    }
    std::sort(out.begin(), out.end(), [](const Placed& a, const Placed& b) { return a.distance > b.distance; });
    return out;
}

namespace {

const char* kRml = R"(<rml><head><style>
body { width: 100%; height: 100%; pointer-events: none; font-family: Noto Sans; }
.s { position: absolute; left: 0px; top: 0px; display: none; max-width: 250dp; padding: 7dp 14dp 8dp 14dp;
     background-color: #10131ee0; border-radius: 8dp; border: 1dp #ffffff40; color: #ffffff; text-align: center; }
.s .t { display: block; font-size: 22dp; font-weight: bold; }
.s .x { display: block; font-size: 15dp; color: #d2d9e6; }
.s .i { font-weight: normal; }
.s.bare { background-color: #00000000; border-width: 0dp; padding: 0dp; }
.s.bare .t { font-size: 34dp; font-effect: shadow(2dp 2dp #000000c0); }
.s.bare .x { font-effect: shadow(1dp 1dp #000000c0); }
.s.bubble { background-color: #ffffffee; border-width: 0dp; border-radius: 12dp; padding: 4dp 10dp 5dp 10dp; color: #10131e; margin-bottom: 8dp; }
.s.bubble .t { font-size: 15dp; color: #10131e; }
.s.bubble .x { font-size: 13dp; color: #2a2f3d; }
.s.bubble .tail { position: absolute; left: 50%; bottom: -5dp; width: 10dp; height: 10dp; margin-left: -5dp;
                  background-color: #ffffffee; transform: rotate(45deg); }
</style></head><body>
@SLOTS@</body></rml>)";

std::string escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '&': out += "&amp;"; break;
        case '"': out += "&quot;"; break;
        default: out += c;
        }
    }
    return out;
}

} // namespace

void WorldSigns::closePage() {
    if (m_doc) m_doc.close();
    m_doc = nullptr;
    m_docShown = false;
    m_slotText.clear();
}

void WorldSigns::hide() {
    if (m_doc && m_docShown) m_doc.hide();
    m_docShown = false;
}

void WorldSigns::show(UiModule& ui, const Camera& camera) {
    if (m_signs.empty() || m_covered) {
        hide();
        return;
    }
    if (!ui.running()) return;
    if (!m_doc) {
        std::string slots;
        for (int i = 0; i < kMaxShown; ++i) slots += "<div id=\"s" + std::to_string(i) + "\" class=\"s\"/>\n";
        std::string rml = kRml;
        rml.replace(rml.find("@SLOTS@"), 7, slots);
        m_doc = ui.loadText(rml, "world_signs.rml");
        if (!m_doc) return;
        m_doc.toBack(); // under the menus and the HUD
        m_slotText.assign(size_t(kMaxShown), std::string());
    }
    if (!m_docShown) {
        m_doc.show();
        m_docShown = true;
    }
    const glm::vec2 frame = ui.frameSize(), origin = ui.frameOrigin();
    std::vector<Placed> placed = layout(camera, frame);
    // The body the signs keep off (setClearBody): its box's corners on the screen.
    glm::vec2 bodyMin(1e9f), bodyMax(-1e9f);
    if (hasClearBody() && frame.x >= 1.0f && frame.y >= 1.0f) {
        const glm::mat4 viewProj = engineProjection(camera.fovDegrees, frame.x / frame.y, camera.nearPlane, camera.farPlane) *
                                   glm::lookAt(camera.position, camera.target, camera.up);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 c = m_bodyFeet + glm::vec3((k & 1) ? m_bodyRadius : -m_bodyRadius, (k & 2) ? m_bodyHeight : 0.0f,
                                                       (k & 4) ? m_bodyRadius : -m_bodyRadius);
            const glm::vec4 clip = viewProj * glm::vec4(c, 1.0f);
            if (clip.w <= 1e-3f) continue;
            const glm::vec2 ndc = glm::vec2(clip) / clip.w;
            const glm::vec2 at((ndc.x * 0.5f + 0.5f) * frame.x - origin.x, (ndc.y * 0.5f + 0.5f) * frame.y - origin.y);
            bodyMin = glm::min(bodyMin, at);
            bodyMax = glm::max(bodyMax, at);
        }
    }
    if (placed.size() > size_t(kMaxShown)) placed.erase(placed.begin(), placed.end() - kMaxShown); // keep the nearest
    char buf[96];
    for (int i = 0; i < kMaxShown; ++i) {
        ui::Element e = m_doc.find("s" + std::to_string(i));
        if (!e) continue;
        std::string& was = m_slotText[size_t(i)];
        if (i >= int(placed.size())) {
            if (!was.empty()) {
                e.setProperty("display", "none");
                was.clear();
            }
            continue;
        }
        const Placed& p = placed[size_t(i)];
        const Sign& s = *find(p.id);
        std::string icon;
        if (!s.icon.empty())
            icon = (s.iconFont.empty() ? std::string("<span class=\"i\">") : "<span class=\"i\" style=\"font-family: " + escape(s.iconFont) + ";\">") +
                   escape(s.icon) + "</span> ";
        // (the style rides in the text kept for the slot, so a slot taken over by a sign of another style changes too)
        const std::string want = "<span class=\"t\">" + icon + escape(s.title) + "</span>" + (s.text.empty() ? "" : "<span class=\"x\">" + escape(s.text) + "</span>") +
                                 (s.style == "bubble" ? "<div class=\"tail\"/>" : "");
        const std::string key = want + '\n' + s.style;
        if (key != was) {
            e.setMarkup(want);
            e.setClass("bare", s.style == "bare");
            e.setClass("bubble", s.style == "bubble");
            if (was.empty()) e.setProperty("display", "block");
            was = key;
        }
        // Its bottom middle on the anchor; nearer signs a little bigger. Kept whole on the screen across (KD on the
        // phone 2026-12-07: the contractor's "You the new guy?" ran off the right edge): its width as last laid out.
        float x = p.anchor.x - origin.x;
        const float half = e.width() * p.scale * 0.5f, margin = 8.0f;
        // Inside the UI's own area, not the whole frame: a phone's safe area starts 18 px in (KD n105 portrait).
        const float room = ui.size().x > 0.0f ? ui.size().x : frame.x - 2.0f * origin.x;
        // Past the game's side bands too (setClearSides), when the sign fits between them; else only on the screen.
        x = placeAcross(x, half, margin, room, m_clearLeft, m_clearRight);
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(x));
        e.setProperty("left", buf);
        // The game's top band (setClearTop): a sign reaching into it fades out over its own height, so it never
        // lies over the top HUD (pushing it down would put it over whatever sits under the band).
        const float y = p.anchor.y - origin.y;
        const float band = m_clearTop * frame.y, height = e.height() * p.scale;
        float alpha = p.alpha * bandAlpha(y, height, band);
        if (!s.overBody && bodyMax.x > bodyMin.x) alpha *= bodyAlpha(glm::vec2(x - half, y - height), glm::vec2(x + half, y), bodyMin, bodyMax);
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(y));
        e.setProperty("top", buf);
        std::snprintf(buf, sizeof(buf), "translate(-50%%, -100%%) scale(%.3f)", double(p.scale));
        e.setProperty("transform", buf);
        e.setProperty("transform-origin", "50% 100%");
        std::snprintf(buf, sizeof(buf), "%.3f", double(alpha));
        e.setProperty("opacity", buf);
    }
}

} // namespace khy
