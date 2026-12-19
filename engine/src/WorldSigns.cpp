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

// G904: one page for every set of signs, so a demo's signs and its scripts' signs (two sets, before: two pages, one
// always over the other) draw in one depth order, the nearest on top.
struct SharedSignPage {
    ui::Document doc;
    bool shown = false;
    std::vector<std::string> slotText;   // what each element of the page says now ("" = hidden)
    std::vector<WorldSigns*> sets;       // the sets on the page (shown, not hidden)
};
SharedSignPage& signPage() {
    static SharedSignPage page;
    return page;
}

} // namespace

WorldSigns::WorldSigns() = default;

WorldSigns::~WorldSigns() {
    // Off the list, so the page never reads a set that is gone (the page itself stays: the UI may be down already).
    auto& sets = signPage().sets;
    sets.erase(std::remove(sets.begin(), sets.end(), this), sets.end());
}

std::vector<WorldSigns::Owned> WorldSigns::layoutTogether(const std::vector<std::pair<const WorldSigns*, const Camera*>>& sets, const glm::vec2& viewport) {
    std::vector<Owned> out;
    for (const auto& [set, camera] : sets) {
        if (!set || !camera) continue;
        for (const Placed& p : set->layout(*camera, viewport)) out.push_back({ set, p });
    }
    std::stable_sort(out.begin(), out.end(), [](const Owned& a, const Owned& b) { return a.placed.distance > b.placed.distance; });
    if (out.size() > size_t(kMaxShown)) out.erase(out.begin(), out.end() - kMaxShown); // keep the nearest
    return out;
}

void WorldSigns::closePage() {
    hide();
    SharedSignPage& page = signPage();
    if (!page.sets.empty()) return; // another set still shows on it: the last one to leave closes it
    if (page.doc) page.doc.close();
    page.doc = nullptr;
    page.shown = false;
    page.slotText.clear();
}

void WorldSigns::hide() {
    SharedSignPage& page = signPage();
    page.sets.erase(std::remove(page.sets.begin(), page.sets.end(), this), page.sets.end());
    m_onPage = false;
    if (page.sets.empty() && page.doc && page.shown) {
        page.doc.hide();
        page.shown = false;
    }
}

void WorldSigns::show(UiModule& ui, const Camera& camera) {
    if (m_signs.empty() || m_covered) {
        hide();
        return;
    }
    if (!ui.running()) return;
    if (!m_seen) m_seen = std::make_unique<Camera>(camera);
    else *m_seen = camera;
    SharedSignPage& page = signPage();
    if (!m_onPage) {
        page.sets.push_back(this);
        m_onPage = true;
    }
    drawPage(ui);
}

void WorldSigns::drawPage(UiModule& ui) {
    SharedSignPage& page = signPage();
    if (!page.doc) {
        std::string slots;
        for (int i = 0; i < kMaxShown; ++i) slots += "<div id=\"s" + std::to_string(i) + "\" class=\"s\"/>\n";
        std::string rml = kRml;
        rml.replace(rml.find("@SLOTS@"), 7, slots);
        page.doc = ui.loadText(rml, "world_signs.rml");
        if (!page.doc) return;
        page.doc.toBack(); // under the menus and the HUD
        page.slotText.assign(size_t(kMaxShown), std::string());
    }
    if (!page.shown) {
        page.doc.show();
        page.shown = true;
    }
    const glm::vec2 frame = ui.frameSize(), origin = ui.frameOrigin();
    std::vector<std::pair<const WorldSigns*, const Camera*>> sets;
    for (const WorldSigns* set : page.sets)
        if (set->m_seen && !set->m_covered) sets.push_back({ set, set->m_seen.get() });
    const std::vector<Owned> placed = layoutTogether(sets, frame);
    // The body each set keeps its signs off (setClearBody): its box's corners on the screen, seen from that set's camera.
    auto bodyBox = [&](const WorldSigns& set, glm::vec2& bodyMin, glm::vec2& bodyMax) {
        bodyMin = glm::vec2(1e9f);
        bodyMax = glm::vec2(-1e9f);
        if (!set.hasClearBody() || frame.x < 1.0f || frame.y < 1.0f) return;
        const Camera& camera = *set.m_seen;
        const glm::mat4 viewProj = engineProjection(camera.fovDegrees, frame.x / frame.y, camera.nearPlane, camera.farPlane) *
                                   glm::lookAt(camera.position, camera.target, camera.up);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 c = set.m_bodyFeet + glm::vec3((k & 1) ? set.m_bodyRadius : -set.m_bodyRadius, (k & 2) ? set.m_bodyHeight : 0.0f,
                                                           (k & 4) ? set.m_bodyRadius : -set.m_bodyRadius);
            const glm::vec4 clip = viewProj * glm::vec4(c, 1.0f);
            if (clip.w <= 1e-3f) continue;
            const glm::vec2 ndc = glm::vec2(clip) / clip.w;
            const glm::vec2 at((ndc.x * 0.5f + 0.5f) * frame.x - origin.x, (ndc.y * 0.5f + 0.5f) * frame.y - origin.y);
            bodyMin = glm::min(bodyMin, at);
            bodyMax = glm::max(bodyMax, at);
        }
    };
    char buf[96];
    for (int i = 0; i < kMaxShown; ++i) {
        ui::Element e = page.doc.find("s" + std::to_string(i));
        if (!e) continue;
        std::string& was = page.slotText[size_t(i)];
        if (i >= int(placed.size())) {
            if (!was.empty()) {
                e.setProperty("display", "none");
                was.clear();
            }
            continue;
        }
        const Placed& p = placed[size_t(i)].placed;
        const WorldSigns& set = *placed[size_t(i)].owner;
        const Sign& s = *set.find(p.id);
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
        x = placeAcross(x, half, margin, room, set.m_clearLeft, set.m_clearRight);
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(x));
        e.setProperty("left", buf);
        // The game's top band (setClearTop): a sign reaching into it fades out over its own height, so it never
        // lies over the top HUD (pushing it down would put it over whatever sits under the band).
        const float y = p.anchor.y - origin.y;
        const float band = set.m_clearTop * frame.y, height = e.height() * p.scale;
        float alpha = p.alpha * bandAlpha(y, height, band);
        glm::vec2 bodyMin, bodyMax; // (the set's own body, seen from its camera)
        bodyBox(set, bodyMin, bodyMax);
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
