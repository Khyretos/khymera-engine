// The pickup callout (khy/modules/CalloutModule.h, docs/CALLOUT.md).
#include "khy/modules/CalloutModule.h"

#include "khy/Application.h"
#include "khy/Picking.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <typeindex>

namespace khy {

namespace {

constexpr const char* kHead = R"(<rml><head><style>
body { width: 100%; height: 100%; pointer-events: none; font-family: Noto Sans; }
.dot { position: absolute; left: 0px; top: 0px; display: none; background-color: #00000066; }
.core { position: absolute; }
.ln { position: absolute; left: 0px; top: 0px; width: 0px; height: 0px; display: none; transform-origin: 0px 50%; }
.pn { position: absolute; left: 0px; top: 0px; display: none; border-left: 3dp #ff8c1f; }
.nm { display: block; padding: 5dp 12dp 5dp 11dp; background-color: #0d1017ea; color: #ffffff; font-size: 15dp; letter-spacing: 1dp; white-space: nowrap; }
.ac { display: block; padding: 4dp 12dp 4dp 11dp; background-color: #232938f0; color: #ffffffe0; font-size: 15dp; letter-spacing: 1dp; white-space: nowrap; }
.cd { color: #ffb066; padding-left: 9dp; font-size: 13dp; }
.cd.t1 { color: #ffd23f; }
.cd.t2 { color: #ff5a4d; }
.dt { color: #ffffff99; padding-left: 8dp; font-size: 13dp; }
.bar { display: block; height: 3dp; background-color: #ffffff22; }
.fill { display: block; height: 3dp; }
</style></head><body>)";

std::string escape(const std::string& s) {
    std::string out;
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

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string rgba(const glm::vec3& c, float a) {
    char buf[48];
    const auto ch = [](float v) { return int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    std::snprintf(buf, sizeof(buf), "rgba(%d,%d,%d,%d)", ch(c.r), ch(c.g), ch(c.b), ch(a));
    return buf;
}

std::string px(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1fpx", double(v));
    return buf;
}

std::string document() {
    std::string s = kHead;
    for (int i = 0; i < CalloutModule::kSlots; ++i) {
        const std::string n = std::to_string(i);
        s += "<div id=\"ln" + n + "\" class=\"ln\"/>";
        s += "<div id=\"dt" + n + "\" class=\"dot\"><div id=\"dc" + n + "\" class=\"core\"/></div>";
        s += "<div id=\"pn" + n + "\" class=\"pn\"></div>";
    }
    s += "</body></rml>";
    return s;
}

} // namespace

CalloutModule::CalloutModule() = default;

std::vector<ModuleDependency> CalloutModule::dependencies() const {
    return { { std::type_index(typeid(InputModule)), true, "the key that uses the thing, and its picture" },
             { std::type_index(typeid(UiModule)), false, "draws the callout" } };
}

void CalloutModule::init(Application& app) {
    m_app = &app;
    m_input = app.getModule<InputModule>();
    if (auto* ui = app.getModule<UiModule>()) m_layoutHook = ui->addBeforeLayout([this] { layoutAll(); });
}

void CalloutModule::show(const std::string& key, const Callout& callout) {
    Live& l = m_live[key];
    if (l.until < m_time) l.since = m_time; // new (or came back): fades in again
    l.callout = callout;
    l.until = m_time + std::max(m_settings.hold, 0.02f);
}

void CalloutModule::hide(const std::string& key) {
    m_live.erase(key);
}

void CalloutModule::update(const UpdateContext& ctx) {
    m_time += ctx.dt;
    std::erase_if(m_live, [&](const auto& kv) { return kv.second.until < m_time; });
}

void CalloutModule::ensureDoc() {
    if (m_doc) return;
    auto* ui = m_app->getModule<UiModule>();
    if (!ui || !ui->running()) return;
    m_doc = ui->loadText(document(), "callout.rml");
    if (m_doc) m_doc.show();
}

// Dot, line and panel of each callout, placed with this frame's camera just
// before the UI lays itself out (like the interaction outline).
void CalloutModule::layoutAll() {
    auto* ui = m_app->getModule<UiModule>();
    if (!ui || !ui->running()) return;
    const bool any = m_settings.enabled && !m_live.empty();
    if (!m_doc && !any) return;
    ensureDoc();
    if (!m_doc) return;
    const glm::vec2 frame = ui->frameSize();
    const glm::vec2 origin = ui->frameOrigin();
    const float s = std::max(frame.y, 1.0f) / 1080.0f;
    const Camera& c = m_app->camera();
    m_haveLayout = false;
    m_plain.clear();
    int slot = 0;
    // The ones nearest the crosshair first, at most kSlots.
    struct Item {
        const Live* live;
        float d;
    };
    std::vector<Item> items;
    if (any && frame.x >= 1.0f && frame.y >= 1.0f) {
        const glm::mat4 view = glm::lookAt(c.position, c.target, c.up);
        // Each callout is projected into its own view (a split screen's half has its own picture shape).
        auto project = [&](const Callout& co, glm::vec4& clip) {
            const glm::vec2 size = (co.viewMax - co.viewMin) * frame;
            const float aspect = size.y > 1.0f ? size.x / size.y : frame.x / frame.y;
            clip = engineProjection(c.fovDegrees, aspect, c.nearPlane, c.farPlane) * view * glm::vec4(co.world, 1.0f);
        };
        for (const auto& kv : m_live) {
            glm::vec4 clip;
            project(kv.second.callout, clip);
            const glm::vec2 ndc = clip.w > 1e-3f ? glm::vec2(clip) / clip.w : glm::vec2(9.0f);
            items.push_back({ &kv.second, glm::length(ndc) });
        }
        std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.d < b.d; });
        for (const Item& it : items) {
            if (slot >= kSlots) break;
            const Callout& co = it.live->callout;
            glm::vec4 clip;
            project(co, clip);
            const bool visible = clip.w > 1e-3f;
            const glm::vec2 vmin = co.viewMin * frame, vmax = co.viewMax * frame;
            glm::vec2 anchor(0.0f);
            if (visible) {
                const glm::vec2 ndc = glm::vec2(clip) / clip.w;
                anchor = vmin + glm::vec2(ndc.x * 0.5f + 0.5f, ndc.y * 0.5f + 0.5f) * (vmax - vmin);
            }
            const glm::vec2 cross = vmin + co.cross * (vmax - vmin);
            const std::string n = std::to_string(slot);
            ui::Element pn = m_doc.find("pn" + n), ln = m_doc.find("ln" + n), dt = m_doc.find("dt" + n), dc = m_doc.find("dc" + n);
            if (!pn || !ln || !dt || !dc) break;
            // The panel's markup (only when it changed: setting it relayouts).
            std::string label = co.label;
            // A thing with no name of its own is named by its action: then the key row says it, once (G998: the showcase
            // stand read "START TARGET PRACTICE" above "[E] START TARGET PRACTICE").
            const bool nameRow = !co.detail.empty() || co.condition >= 0.0f || upper(co.name) != upper(label);
            std::string markup;
            if (nameRow) {
                markup = "<div class=\"nm\">" + escape(m_settings.upper ? upper(co.name) : co.name);
                if (!co.detail.empty()) markup += "<span class=\"dt\">" + escape(co.detail) + "</span>";
                if (co.condition >= 0.0f)
                    markup += "<span class=\"cd t" + std::to_string(conditionTier(co.condition)) + "\">" + conditionText(co.condition) + "</span>";
                markup += "</div>";
            }
            if (co.condition >= 0.0f) {
                char buf[160];
                const glm::vec3 col = conditionTier(co.condition) == 0 ? m_settings.accent : conditionTier(co.condition) == 1 ? glm::vec3(1.0f, 0.82f, 0.25f) : glm::vec3(1.0f, 0.35f, 0.3f);
                std::snprintf(buf, sizeof(buf), "<div class=\"bar\"><div class=\"fill\" style=\"width: %d%%; background-color: %s;\"/></div>",
                              int(std::lround(std::clamp(co.condition, 0.0f, 1.0f) * 100.0f)), rgba(col, 1.0f).c_str());
                markup += buf;
            }
            std::string keyRow = m_input ? m_input->promptRml(co.input, m_settings.upper ? upper(label) : label) : escape(label);
            markup += "<div class=\"ac\">" + keyRow + "</div>";
            if (markup != m_markup[slot]) {
                m_markup[slot] = markup;
                pn.setMarkup(markup);
            }
            pn.setProperty("border-left-color", rgba(m_settings.accent, 1.0f));
            pn.setProperty("display", "block");
            // Its size from the last layout; the first frame guesses.
            glm::vec2 size(pn.width(ui::Area::Border), pn.height(ui::Area::Border));
            if (size.x < 8.0f || size.y < 8.0f) size = { 230.0f * s, 64.0f * s };
            const float fade = std::min(1.0f, (m_time - it.live->since) / 0.12f);
            const CalloutLayout lay = layoutCallout(anchor, visible, cross, vmin, vmax, size, m_settings.gap * s, s);
            if (!m_haveLayout) {
                m_layout = lay;
                m_haveLayout = true;
            }
            char op[24];
            std::snprintf(op, sizeof(op), "%.2f", double(fade));
            pn.setProperty("opacity", op);
            ln.setProperty("opacity", op);
            dt.setProperty("opacity", op);
            const glm::vec2 pmin = lay.panelMin - origin;
            pn.setProperty("left", px(pmin.x));
            pn.setProperty("top", px(pmin.y));
            if (lay.dotOnScreen) {
                const float d = m_settings.dot * s;
                const glm::vec2 dp = lay.dot - origin;
                dt.setProperty("display", "block");
                dt.setProperty("left", px(dp.x - d * 0.5f));
                dt.setProperty("top", px(dp.y - d * 0.5f));
                dt.setProperty("width", px(d));
                dt.setProperty("height", px(d));
                dt.setProperty("border", px(std::max(1.5f * s, 1.0f)) + " " + rgba(m_settings.line, 0.95f));
                dt.setProperty("border-radius", px(d));
                dc.setProperty("border-radius", px(d));
                dc.setProperty("left", px(d * 0.22f));
                dc.setProperty("top", px(d * 0.22f));
                dc.setProperty("width", px(d * 0.56f - 2.0f));
                dc.setProperty("height", px(d * 0.56f - 2.0f));
                dc.setProperty("background-color", rgba(m_settings.accent, 1.0f));
                const glm::vec2 from = lay.lineFrom, to = lay.lineTo;
                const glm::vec2 dir = to - from;
                const float len = glm::length(dir);
                if (len > d * 0.5f + 1.0f) {
                    const glm::vec2 u = dir / len;
                    const glm::vec2 start = from + u * (d * 0.5f) - origin; // from the dot's rim
                    const float th = std::max(m_settings.lineWidth * s, 1.0f);
                    ln.setProperty("display", "block");
                    ln.setProperty("left", px(start.x));
                    ln.setProperty("top", px(start.y - th * 0.5f));
                    ln.setProperty("width", px(len - d * 0.5f));
                    ln.setProperty("height", px(th));
                    char rot[48];
                    std::snprintf(rot, sizeof(rot), "rotate(%.2fdeg)", double(std::atan2(u.y, u.x) * 57.29578f));
                    ln.setProperty("transform", rot);
                    ln.setProperty("background-color", rgba(m_settings.line, 0.9f));
                } else {
                    ln.setProperty("display", "none");
                }
            } else {
                dt.setProperty("display", "none");
                ln.setProperty("display", "none");
            }
            m_shown[slot] = true;
            if (slot == 0) {
                m_plain = upper(label) + (upper(co.name) == upper(label) ? std::string() : "  " + co.name);
                if (co.condition >= 0.0f) m_plain += " " + conditionText(co.condition);
            }
            ++slot;
        }
    }
    for (int i = slot; i < kSlots; ++i) {
        if (!m_shown[i]) continue;
        const std::string n = std::to_string(i);
        for (const char* id : { "pn", "ln", "dt" })
            if (ui::Element e = m_doc.find(id + n)) e.setProperty("display", "none");
        m_markup[i].clear();
        m_shown[i] = false;
    }
}

void CalloutModule::shutdown() {
    if (auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr; ui && m_layoutHook) ui->removeBeforeLayout(m_layoutHook);
    m_layoutHook = 0;
    if (m_doc) {
        m_doc.close();
        m_doc = nullptr;
    }
    m_live.clear();
}

} // namespace khy
