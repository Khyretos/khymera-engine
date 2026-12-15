#include "HudOverlay.h"

#include "khy/RmlTextSafety.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/EventListener.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace khy {

namespace {

constexpr const char* kDocName = "hud_layout_editor";

// Outlines over the game's HUD, the game's own view shaded on an upright screen, and a bar in the middle.
const char* kEditorRml = R"(
<rml>
<head>
    <title>HUD layout</title>
    <style>
        body { font-family: Noto Sans; color: #ffffff; width: 100%; height: 100%; pointer-events: auto; background-color: #00000038; }
        div { display: block; }
        #view { position: absolute; left: 0; width: 100%; background-color: #56a8ff1c; border-top: 2dp #56a8ffa0;
                border-bottom: 2dp #56a8ffa0; display: none; }
        #boxes { position: absolute; left: 0; top: 0; width: 100%; height: 100%; }
        .box { position: absolute; border: 2dp #ffffffc0; background-color: #ffffff14; cursor: move; }
        .box.selected { border-color: #ffcf5c; background-color: #ffcf5c26; }
        .box.ghost { border-color: #ffffff60; background-color: #00000040; }
        .box.overlap { border-color: #ff5a4f; background-color: #ff5a4f30; }
        .box .name { position: absolute; left: 0; top: -20dp; padding: 1dp 6dp; border-radius: 4dp; font-size: 13dp;
                     background-color: #0b0f1cd0; color: #eef1f8; white-space: nowrap; pointer-events: none; }
        .box.selected .name { color: #ffcf5c; }
        #bar { position: absolute; left: 14%; right: 14%; top: 42%; padding: 8dp 10dp; border-radius: 12dp; background-color: #0b0f1cf0;
               border-top: 3dp #56a8ff; text-align: center; }
        #info { font-size: 15dp; color: #eef1f8; margin-bottom: 6dp; }
        #buttons { display: flex; flex-wrap: wrap; justify-content: center; }
        .cmd { display: block; min-width: 44dp; height: 26dp; line-height: 26dp; margin: 3dp; padding: 6dp 10dp; border-radius: 8dp;
               font-size: 15dp; background-color: #2a3a66; color: #ffffff; cursor: pointer; }
        .cmd:hover { background-color: #3a4f88; }
        .cmd.done { background-color: #2f8a4c; font-weight: bold; }
    </style>
</head>
<body>
    <div id="view"></div>
    <div id="boxes"></div>
    <div id="bar">
        <div id="info"></div>
        <div id="buttons">
            <div class="cmd done" data-khy-hud-ui="done">Done</div>
            <div class="cmd" data-khy-hud-ui="next">Next</div>
            <div class="cmd" data-khy-hud-ui="smaller">Smaller</div>
            <div class="cmd" data-khy-hud-ui="bigger">Bigger</div>
            <div class="cmd" id="hide" data-khy-hud-ui="hide">Hide</div>
            <div class="cmd" data-khy-hud-ui="reset">Reset</div>
        </div>
    </div>
</body>
</rml>
)";

std::string px(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1fpx", static_cast<double>(v));
    return buf;
}

std::string pct(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f%%", static_cast<double>(v));
    return buf;
}

} // namespace

class HudOverlay::Listener : public Rml::EventListener {
public:
    explicit Listener(HudOverlay& o) : m_overlay(o) {}
    void ProcessEvent(Rml::Event& event) override {
        const Rml::String& type = event.GetType();
        if (type == "click") {
            for (Rml::Element* e = event.GetTargetElement(); e; e = e->GetParentNode())
                if (e->HasAttribute("data-khy-hud-ui")) {
                    m_overlay.command(e->GetAttribute<Rml::String>("data-khy-hud-ui", ""));
                    return;
                }
            return;
        }
        const glm::vec2 at(event.GetParameter<float>("mouse_x", 0.0f), event.GetParameter<float>("mouse_y", 0.0f));
        m_overlay.pointer(type, at, event.GetParameter<float>("wheel_delta_y", 0.0f), event.GetTargetElement());
    }

private:
    HudOverlay& m_overlay;
};

HudOverlay::HudOverlay(Rml::Context* context, HudLayout& layout) : m_context(context), m_layout(layout) {
    if (!m_context) return;
    m_doc = m_context->LoadDocumentFromMemory(kEditorRml, kDocName);
    if (!m_doc) return;
    m_boxes = m_doc->GetElementById("boxes");
    m_view = m_doc->GetElementById("view");
    m_bar = m_doc->GetElementById("bar");
    m_info = m_doc->GetElementById("info");
    m_hide = m_doc->GetElementById("hide");
    m_listener = std::make_unique<Listener>(*this);
    for (const char* type : { "click", "mousedown", "mousemove", "mouseup", "mousescroll" }) m_doc->AddEventListener(type, m_listener.get());
}

HudOverlay::~HudOverlay() {
    if (!m_doc) return;
    if (m_listener)
        for (const char* type : { "click", "mousedown", "mousemove", "mouseup", "mousescroll" }) m_doc->RemoveEventListener(type, m_listener.get());
    m_doc->Close();
}

bool HudOverlay::takeDone() {
    const bool d = m_done;
    m_done = false;
    return d;
}

void HudOverlay::scan() {
    m_marked.erase(std::remove_if(m_marked.begin(), m_marked.end(), [](const Marked& m) { return !m.element; }), m_marked.end());
    std::vector<Marked> found;
    for (int i = 0; i < m_context->GetNumDocuments(); ++i) {
        Rml::ElementDocument* doc = m_context->GetDocument(i);
        if (!doc || doc == m_doc) continue;
        Rml::ElementList list;
        doc->QuerySelectorAll(list, "[data-hud]");
        for (Rml::Element* e : list) {
            Marked m;
            m.element = e->GetObserverPtr();
            m.id = e->GetAttribute<Rml::String>("data-hud", "");
            if (m.id.empty()) continue;
            m.label = e->GetAttribute<Rml::String>("data-hud-label", m.id);
            // Keep what was applied to an element already known (no restyle for an unchanged one).
            for (const Marked& old : m_marked)
                if (old.element.get() == e) {
                    m.offsetPx = old.offsetPx;
                    m.scale = old.scale;
                    m.hidden = old.hidden;
                    m.ghost = old.ghost;
                    m.styled = old.styled;
                }
            found.push_back(std::move(m));
        }
    }
    m_marked = std::move(found);
    m_list.clear();
    for (const Marked& m : m_marked) m_list.emplace_back(m.id, m.label);
    m_boxesBuilt = false;
    if (m_selected >= static_cast<int>(m_marked.size())) m_selected = -1;
}

void HudOverlay::apply(Marked& m, const HudPlacement& p, float shortSide, bool editing) {
    Rml::Element* e = m.element.get();
    if (!e) return;
    const glm::vec2 offsetPx = p.offset * shortSide;
    const bool ghost = editing && p.hidden, hidden = !editing && p.hidden;
    const bool moved = std::abs(offsetPx.x - m.offsetPx.x) > 0.05f || std::abs(offsetPx.y - m.offsetPx.y) > 0.05f || std::abs(p.scale - m.scale) > 1e-4f;
    if (moved || !m.styled) {
        if (p.offset == glm::vec2(0.0f) && p.scale == 1.0f) {
            if (m.styled) e->RemoveProperty("transform");
        } else {
            char t[96];
            std::snprintf(t, sizeof(t), "translate(%.1fpx, %.1fpx) scale(%.3f)", static_cast<double>(offsetPx.x), static_cast<double>(offsetPx.y),
                          static_cast<double>(p.scale));
            e->SetProperty("transform", t);
        }
        m.offsetPx = offsetPx;
        m.scale = p.scale;
    }
    if (hidden != m.hidden || !m.styled) {
        if (hidden) e->SetProperty("visibility", "hidden");
        else if (m.styled) e->RemoveProperty("visibility");
        m.hidden = hidden;
    }
    if (ghost != m.ghost || !m.styled) {
        if (ghost) e->SetProperty("opacity", "0.35");
        else if (m.styled) e->RemoveProperty("opacity");
        m.ghost = ghost;
    }
    m.styled = true;
}

bool HudOverlay::boxOf(const Marked& m, glm::vec2& lo, glm::vec2& hi) const {
    Rml::Element* e = m.element.get(); // GetBox and GetAbsoluteOffset may bring its layout up to date
    if (!e) return false;
    const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Border);
    if (size.x < 1.0f || size.y < 1.0f) return false; // not laid out (display: none, data-if off)
    lo = glm::vec2(at.x, at.y);
    hi = lo + glm::vec2(size.x, size.y);
    return true;
}

void HudOverlay::update(const glm::vec2& screen, bool editing, const glm::vec2& viewBand) {
    if (!m_context || !m_doc) return;
    m_screen = screen;
    m_band = viewBand;
    m_shape = HudLayout::shapeOf(screen);
    // New pages, or a second gone by: look for marked elements again (a page may add some with data-for).
    const int docs = m_context->GetNumDocuments();
    if (docs != m_docCount || --m_scanIn <= 0 || editing != m_editing) {
        m_docCount = docs;
        m_scanIn = 60;
        scan();
    }
    const float shortSide = std::max(1.0f, std::min(screen.x, screen.y));
    for (Marked& m : m_marked) apply(m, m_layout.placement(m_shape, m.id), shortSide, editing);
    if (editing != m_editing) {
        m_editing = editing;
        m_dragging = false;
        if (editing) {
            m_doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::Document);
            m_doc->PullToFront();
            if (m_selected < 0 && !m_marked.empty()) m_selected = 0;
        } else {
            m_doc->Hide();
        }
    }
    // G840: a game page shown or focused after the editor opened rose over it (the order note's tape lay over the
    // "Work order" name chip, upright shot dfa439c21), and the touch buttons pull themselves up every frame: the editor
    // goes back on top whenever it is not the top page (it updates after the touch overlay, UiModule::update).
    if (m_editing) {
        const int n = m_context->GetNumDocuments();
        if (n > 0 && m_context->GetDocument(n - 1) != m_doc) m_doc->PullToFront();
        drawEditor(screen, viewBand);
    }
}

void HudOverlay::drawEditor(const glm::vec2& screen, const glm::vec2& viewBand) {
    const bool upright = m_shape == HudShape::Portrait;
    m_view->SetProperty("display", upright ? "block" : "none");
    if (upright) {
        const float a = std::clamp(std::min(viewBand.x, viewBand.y), 0.0f, 1.0f), b = std::clamp(std::max(viewBand.x, viewBand.y), 0.0f, 1.0f);
        m_view->SetProperty("top", pct(a * 100.0f));
        m_view->SetProperty("height", pct((b - a) * 100.0f));
    }
    if (!m_boxesBuilt) {
        m_boxesBuilt = true;
        while (m_boxes->GetNumChildren() > 0) m_boxes->RemoveChild(m_boxes->GetFirstChild());
        m_boxElements.clear();
        for (size_t i = 0; i < m_marked.size(); ++i) {
            Rml::ElementPtr box = m_doc->CreateElement("div");
            box->SetClass("box", true);
            box->SetAttribute("data-khy-hud-box", static_cast<int>(i));
            Rml::ElementPtr name = m_doc->CreateElement("div");
            name->SetClass("name", true);
            name->SetInnerRML(escapeRmlText(m_marked[i].label));
            box->AppendChild(std::move(name));
            m_boxElements.push_back(m_boxes->AppendChild(std::move(box)));
        }
    }
    const float shortSide = std::max(1.0f, std::min(screen.x, screen.y));
    std::vector<HudLayout::Box> chipBoxes; // the shown boxes, for their name chips
    std::vector<size_t> chipOf;            // which part each is
    for (size_t i = 0; i < m_marked.size() && i < m_boxElements.size(); ++i) {
        Rml::Element* box = m_boxElements[i];
        glm::vec2 lo, hi;
        if (!boxOf(m_marked[i], lo, hi)) {
            box->SetProperty("display", "none");
            continue;
        }
        const HudPlacement p = m_layout.placement(m_shape, m_marked[i].id);
        HudLayout::placedBox(p, lo, hi, shortSide, lo, hi);
        box->SetProperty("display", "block");
        box->SetProperty("left", px(lo.x));
        box->SetProperty("top", px(lo.y));
        box->SetProperty("width", px(hi.x - lo.x));
        box->SetProperty("height", px(hi.y - lo.y));
        box->SetClass("selected", static_cast<int>(i) == m_selected);
        // While a part is dragged, the parts it lies on are outlined red (it is moved off them when let go).
        bool onTop = false;
        if (m_dragging && m_selected >= 0 && static_cast<int>(i) != m_selected && !p.hidden && static_cast<size_t>(m_selected) < m_marked.size()) {
            glm::vec2 slo, shi;
            const HudPlacement sp = m_layout.placement(m_shape, m_marked[static_cast<size_t>(m_selected)].id);
            if (!sp.hidden && boxOf(m_marked[static_cast<size_t>(m_selected)], slo, shi)) {
                HudLayout::placedBox(sp, slo, shi, shortSide, slo, shi);
                onTop = HudLayout::overlaps(HudLayout::Box{ lo, hi }, HudLayout::Box{ slo, shi });
            }
        }
        box->SetClass("overlap", onTop);
        box->SetClass("ghost", p.hidden);
        chipBoxes.push_back(HudLayout::Box{ lo, hi });
        chipOf.push_back(i);
    }
    // The name chips kept off each other and off the other parts (G504: "Skill points" lay over "Money and level"): each
    // measured as it was drawn last frame, placed by HudLayout::placeChips, then set relative to its own box.
    {
        std::vector<glm::vec2> sizes;
        for (const size_t i : chipOf) {
            Rml::Element* name = m_boxElements[i]->GetFirstChild();
            const float fs = std::max(8.0f, shortSide * 0.018f);
            glm::vec2 size(static_cast<float>(m_marked[i].label.size()) * fs * 0.55f + 12.0f, fs + 6.0f); // before its first layout
            if (name && name->GetOffsetWidth() > 0.0f) size = glm::vec2(name->GetOffsetWidth(), name->GetOffsetHeight());
            sizes.push_back(size);
        }
        const std::vector<glm::vec2> at = HudLayout::placeChips(chipBoxes, sizes, screen);
        for (size_t k = 0; k < chipOf.size() && k < at.size(); ++k) {
            if (Rml::Element* name = m_boxElements[chipOf[k]]->GetFirstChild()) {
                name->SetProperty("left", px(at[k].x - chipBoxes[k].lo.x));
                name->SetProperty("top", px(at[k].y - chipBoxes[k].lo.y));
            }
        }
    }
    std::string info;
    std::string hideWord = "Hide";
    if (m_marked.empty()) {
        info = "This game's pages mark nothing as movable (data-hud).";
    } else if (m_selected < 0) {
        info = "Drag a part of the HUD to move it; Bigger and Smaller (or the mouse wheel) size it.";
    } else {
        const HudPlacement p = m_layout.placement(m_shape, m_marked[static_cast<size_t>(m_selected)].id);
        char size[32];
        std::snprintf(size, sizeof(size), "%.0f%%", static_cast<double>(p.scale * 100.0f));
        info = m_marked[static_cast<size_t>(m_selected)].label + ": " + size + (p.hidden ? ", hidden" : "") +
               (upright ? "  (upright screen layout)" : "  (sideways screen layout)");
        if (p.hidden) hideWord = "Show";
    }
    // The band's meaning in the bar, not on the band: a line there lay over the game's own cards (phone n109, KD's contractor).
    if (upright) info += "\nThe blue band is the game's view: the HUD keeps to the edges.";
    if (info != m_infoShown) {
        m_infoShown = info;
        std::string rml = escapeRmlText(info);
        for (size_t at = rml.find('\n'); at != std::string::npos; at = rml.find('\n', at)) rml.replace(at, 1, "<br/>");
        m_info->SetInnerRML(rml);
    }
    if (hideWord != m_hideShown) {
        m_hideShown = hideWord;
        m_hide->SetInnerRML(hideWord);
    }
}

void HudOverlay::pointer(const std::string& type, const glm::vec2& at, float wheel, Rml::Element* target) {
    if (!m_editing) return;
    int index = -1;
    for (Rml::Element* e = target; e; e = e->GetParentNode())
        if (e->HasAttribute("data-khy-hud-box")) {
            index = e->GetAttribute<int>("data-khy-hud-box", -1);
            break;
        }
    if (index >= static_cast<int>(m_marked.size())) index = -1;
    const float shortSide = std::max(1.0f, std::min(m_screen.x, m_screen.y));
    if (type == "mousedown") {
        if (index < 0) return; // the bar or the empty screen
        m_selected = index;
        m_dragging = true;
        m_dragAt = at;
    } else if (type == "mousemove") {
        if (!m_dragging || m_selected < 0) return;
        m_layout.moveBy(m_shape, m_marked[static_cast<size_t>(m_selected)].id, (at - m_dragAt) / shortSide);
        m_dragAt = at;
    } else if (type == "mouseup") {
        if (!m_dragging) return;
        m_dragging = false;
        settle(m_selected);
    } else if (type == "mousescroll") {
        const int which = index >= 0 ? index : m_selected;
        if (which < 0 || wheel == 0.0f) return;
        m_selected = which;
        m_layout.scaleBy(m_shape, m_marked[static_cast<size_t>(which)].id, std::pow(1.1f, -wheel));
        settle(which);
    }
}

void HudOverlay::settle(int index) {
    if (index < 0 || index >= static_cast<int>(m_marked.size())) return;
    glm::vec2 lo, hi;
    if (!boxOf(m_marked[static_cast<size_t>(index)], lo, hi)) return;
    const float shortSide = std::max(1.0f, std::min(m_screen.x, m_screen.y));
    const std::string& id = m_marked[static_cast<size_t>(index)].id;
    HudLayout::placedBox(m_layout.placement(m_shape, id), lo, hi, shortSide, lo, hi);
    glm::vec2 move = HudLayout::keepOnScreen(lo, hi, m_screen);
    if (m_shape == HudShape::Portrait) {
        const glm::vec2 clear = HudLayout::keepClear(lo + move, hi + move, m_screen, m_band);
        move += clear;
    }
    // Off the other parts too (KD n108: the money note dropped over the work order), still on the screen.
    std::vector<HudLayout::Box> others = placedBoxes(index);
    if (m_shape == HudShape::Portrait) {
        // ... and still out of the game's view band (G498, Windows 97edafbf0: pushed below the work order, the money card
        // ended 26 px inside the band). The band counts as one more part to keep off, when the box is clear of it now.
        const float top = std::clamp(std::min(m_band.x, m_band.y), 0.0f, 1.0f) * m_screen.y;
        const float bottom = std::clamp(std::max(m_band.x, m_band.y), 0.0f, 1.0f) * m_screen.y;
        if (bottom > top && (hi.y + move.y <= top || lo.y + move.y >= bottom))
            others.push_back(HudLayout::Box{ glm::vec2(0.0f, top), glm::vec2(m_screen.x, bottom) });
    }
    move += HudLayout::keepApart(HudLayout::Box{ lo + move, hi + move }, others, m_screen);
    if (move != glm::vec2(0.0f)) m_layout.moveBy(m_shape, id, move / shortSide);
}

std::vector<HudLayout::Box> HudOverlay::placedBoxes(int except) const {
    std::vector<HudLayout::Box> out;
    const float shortSide = std::max(1.0f, std::min(m_screen.x, m_screen.y));
    for (size_t i = 0; i < m_marked.size(); ++i) {
        if (static_cast<int>(i) == except) continue;
        const HudPlacement p = m_layout.placement(m_shape, m_marked[i].id);
        HudLayout::Box b;
        if (p.hidden || !boxOf(m_marked[i], b.lo, b.hi)) continue;
        HudLayout::placedBox(p, b.lo, b.hi, shortSide, b.lo, b.hi);
        out.push_back(b);
    }
    return out;
}

void HudOverlay::command(const std::string& what) {
    if (what == "done") {
        m_done = true;
        return;
    }
    if (what == "reset") {
        m_layout.reset(m_shape);
        return;
    }
    if (m_marked.empty()) return;
    if (what == "next") {
        m_selected = (m_selected + 1) % static_cast<int>(m_marked.size());
        return;
    }
    if (m_selected < 0) m_selected = 0;
    const std::string& id = m_marked[static_cast<size_t>(m_selected)].id;
    if (what == "smaller" || what == "bigger") {
        m_layout.scaleBy(m_shape, id, what == "bigger" ? 1.1f : 1.0f / 1.1f);
        settle(m_selected);
    } else if (what == "hide") {
        m_layout.setHidden(m_shape, id, !m_layout.placement(m_shape, id).hidden);
    }
}

} // namespace khy
