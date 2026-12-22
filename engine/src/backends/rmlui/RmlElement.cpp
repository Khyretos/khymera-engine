// khy::ui::Element and khy::ui::Document on RmlUi (docs/BACKENDS.md "UI"). Handles hold the library's pointers as void*;
// only this folder turns them back.
#include "khy/Parse.h"
#include "khy/ui/Element.h"
#include "khy/ui/Ring.h"

#include "khy/RmlTextSafety.h"
#include "khy/modules/UiModule.h"
#include "RmlBackend.h"
#include "RmlAccess.h"

#include <cmath>
#include <cstdio>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <RmlUi/Core/StyleSheetSpecification.h>
#include <RmlUi/Core/Tween.h>

#include <algorithm>
#include <map>
#include <memory>
#include <vector>

namespace khy::ui {

bool g_countMutations = false;
std::unordered_map<const Rml::ElementDocument*, MutationTally>& mutationTally() {
    static std::unordered_map<const Rml::ElementDocument*, MutationTally> t;
    return t;
}
namespace {
inline void noted(Rml::Element* e, uint32_t MutationTally::*field) {
    if (g_countMutations && e) ++(mutationTally()[e->GetOwnerDocument()].*field);
}
} // namespace


namespace {

Rml::Element* el(void* p) { return static_cast<Rml::Element*>(p); }
Rml::ElementDocument* doc(void* p) { return static_cast<Rml::ElementDocument*>(p); }

Rml::BoxArea area(Area a) {
    switch (a) {
    case Area::Content: return Rml::BoxArea::Content;
    case Area::Padding: return Rml::BoxArea::Padding;
    case Area::Margin: return Rml::BoxArea::Margin;
    default: return Rml::BoxArea::Border;
    }
}

// One Element::listen: owns the handler until RmlUi detaches it (unlisten, or the element went).
class Listener final : public Rml::EventListener {
public:
    Listener(int id, ElementHandler fn) : m_id(id), m_fn(std::move(fn)) {}
    void ProcessEvent(Rml::Event& event) override { rml::dispatch(event, m_fn); }
    void OnDetach(Rml::Element*) override;
    int id() const { return m_id; }

private:
    int m_id;
    ElementHandler m_fn;
};

struct Registered {
    Rml::Element* element = nullptr;
    std::string event;
    bool capture = false;
    std::unique_ptr<Listener> listener;
};

std::map<int, Registered>& listeners() {
    static std::map<int, Registered> l;
    return l;
}
// Detached listeners wait here until rml::collectListeners(): one may be detached from inside its own ProcessEvent.
std::vector<std::unique_ptr<Listener>>& graveyard() {
    static std::vector<std::unique_ptr<Listener>> g;
    return g;
}
int g_nextListener = 1;

void Listener::OnDetach(Rml::Element*) {
    auto& all = listeners();
    const auto it = all.find(m_id);
    if (it == all.end()) return;
    graveyard().push_back(std::move(it->second.listener));
    all.erase(it);
}

std::function<std::string(const std::string&)> attrOf(Rml::Element* e) {
    return [e](const std::string& name) { return e ? e->GetAttribute<Rml::String>(name, "") : std::string(); };
}

// <draw>: an element whose triangles the engine side gives (Element::onDraw).
class DrawElement final : public Rml::Element {
public:
    explicit DrawElement(const Rml::String& tag) : Rml::Element(tag) {}
    std::function<void(Mesh&)> draw;

protected:
    void OnRender() override {
        if (!draw) return;
        Mesh m;
        draw(m);
        if (m.indices.empty()) return;
        Rml::Mesh mesh;
        mesh.vertices.reserve(m.vertices.size());
        auto byte = [](float v) { return Rml::byte(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        for (const Mesh::Vertex& v : m.vertices) {
            const Rml::Colourb c(byte(v.colour.r), byte(v.colour.g), byte(v.colour.b), byte(v.colour.a));
            mesh.vertices.push_back(Rml::Vertex{ Rml::Vector2f(v.at.x, v.at.y), c.ToPremultiplied(), Rml::Vector2f(0.0f, 0.0f) });
        }
        mesh.indices = std::move(m.indices);
        Rml::RenderManager* rm = GetRenderManager();
        if (!rm) return;
        Rml::Geometry geometry = rm->MakeGeometry(std::move(mesh));
        geometry.Render(GetAbsoluteOffset(Rml::BoxArea::Border));
    }
};

// Turns an engine Mesh into RmlUi geometry (premultiplied colours, as RmlUi wants them).
Rml::Mesh toRml(const Mesh& m) {
    Rml::Mesh mesh;
    mesh.vertices.reserve(m.vertices.size());
    auto byte = [](float v) { return Rml::byte(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (const Mesh::Vertex& v : m.vertices) {
        const Rml::Colourb c(byte(v.colour.r), byte(v.colour.g), byte(v.colour.b), byte(v.colour.a));
        mesh.vertices.push_back(Rml::Vertex{ Rml::Vector2f(v.at.x, v.at.y), c.ToPremultiplied(), Rml::Vector2f(0.0f, 0.0f) });
    }
    mesh.indices = m.indices;
    return mesh;
}

// <ring value="0.4" mark="0.7 0.85" thickness="6" fill="#ffc840" track="#00000059" mark-color="#ffffffcc" mark-fill="#5ce05c">:
// a ring that fills clockwise from the top, one smooth band (khy/ui/Ring.h). Its size is the element's (width and height);
// thickness is in dp; fill defaults to the RCSS color. The triangles are made again only when an attribute or the size
// changes.
class RingElement final : public Rml::Element {
public:
    explicit RingElement(const Rml::String& tag) : Rml::Element(tag) {}

protected:
    void OnAttributeChange(const Rml::ElementAttributes& changed) override {
        Rml::Element::OnAttributeChange(changed);
        m_dirty = true;
    }
    void OnPropertyChange(const Rml::PropertyIdSet& changed) override {
        Rml::Element::OnPropertyChange(changed);
        if (changed.Contains(Rml::PropertyId::Color)) m_dirty = true;
    }
    void OnResize() override {
        Rml::Element::OnResize();
        m_dirty = true;
    }
    void OnRender() override {
        Rml::RenderManager* rm = GetRenderManager();
        if (!rm) return;
        const Rml::Vector2f size = GetBox().GetSize(Rml::BoxArea::Content);
        const float dp = GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.0f;
        if (m_dirty || size != m_size || dp != m_dp) {
            m_dirty = false;
            m_size = size;
            m_dp = dp;
            RingLook look;
            look.value = GetAttribute<float>("value", 0.0f);
            const Rml::Colourb c = GetComputedValues().color();
            look.fill = glm::vec4(c.red, c.green, c.blue, c.alpha) / 255.0f;
            auto colour = [this](const char* name, glm::vec4& out) { parseRingColour(GetAttribute<Rml::String>(name, ""), out); };
            colour("fill", look.fill);
            colour("track", look.track);
            colour("mark-color", look.mark);
            colour("mark-fill", look.markFill);
            const Rml::String mark = GetAttribute<Rml::String>("mark", "");
            if (readNumbers(mark, ' ', look.markFrom, look.markTo) != 2) look.markFrom = look.markTo = -1.0f;
            const float radius = 0.5f * std::min(size.x, size.y);
            look.thickness = GetAttribute<float>("thickness", 0.0f) * dp;
            if (!(look.thickness > 0.0f)) look.thickness = std::max(2.0f, radius * 0.22f);
            Mesh m;
            const Rml::Vector2f padding = GetBox().GetPosition(Rml::BoxArea::Content);
            ringMesh(m, look, glm::vec2(padding.x + size.x * 0.5f, padding.y + size.y * 0.5f), radius);
            m_geometry = m.indices.empty() ? Rml::Geometry() : rm->MakeGeometry(toRml(m));
        }
        if (m_geometry) m_geometry.Render(GetAbsoluteOffset(Rml::BoxArea::Border));
    }

private:
    Rml::Geometry m_geometry;
    Rml::Vector2f m_size{ -1.0f, -1.0f };
    float m_dp = 0.0f;
    bool m_dirty = true;
};

} // namespace

namespace rml {

void registerElements() {
    static Rml::ElementInstancerGeneric<DrawElement> draw;
    Rml::Factory::RegisterElementInstancer("draw", &draw);
    static Rml::ElementInstancerGeneric<RingElement> ring;
    Rml::Factory::RegisterElementInstancer("ring", &ring);
}

void dispatch(Rml::Event& event, const ElementHandler& fn) {
    if (!fn) return;
    Rml::Element* current = event.GetCurrentElement();
    Rml::Element* target = event.GetTargetElement();
    auto* dragged = static_cast<Rml::Element*>(event.GetParameter<void*>("drag_element", nullptr));
    ElementEvent ev;
    ev.type = event.GetType();
    ev.targetId = current ? current->GetId() : std::string();
    ev.x = event.GetParameter<float>("mouse_x", 0.0f);
    ev.y = event.GetParameter<float>("mouse_y", 0.0f);
    ev.attr = attrOf(current);
    ev.dropTargetAttr = attrOf(current);
    ev.draggedAttr = attrOf(dragged);
    ev.target = [target] { return Element::fromNative(target); };
    ev.current = [current] { return Element::fromNative(current); };
    ev.dragged = [dragged] { return Element::fromNative(dragged); };
    ev.stop = [&event] { event.StopPropagation(); };
    ev.button = event.GetParameter<int>("button", 0);
    ev.value = event.GetParameter<Rml::String>("value", "");
    ev.linebreak = event.GetParameter<bool>("linebreak", false);
    ev.wheel = event.GetParameter<float>("wheel_delta_y", 0.0f);
    fn(ev);
}

void collectListeners() { graveyard().clear(); }

Rml::Context* context(const UiModule& ui) { return static_cast<Rml::Context*>(ui.native()); }

} // namespace rml

std::string Element::id() const { return m_e ? el(m_e)->GetId() : std::string(); }
void Element::setId(const std::string& id) const {
    if (m_e) el(m_e)->SetId(id);
}
std::string Element::tag() const { return m_e ? el(m_e)->GetTagName() : std::string(); }

std::string Element::attribute(const std::string& name, const std::string& fallback) const {
    return m_e ? el(m_e)->GetAttribute<Rml::String>(name, fallback) : fallback;
}
int Element::attributeInt(const std::string& name, int fallback) const { return m_e ? el(m_e)->GetAttribute<int>(name, fallback) : fallback; }
float Element::attributeFloat(const std::string& name, float fallback) const {
    return m_e ? el(m_e)->GetAttribute<float>(name, fallback) : fallback;
}
bool Element::hasAttribute(const std::string& name) const { return m_e && el(m_e)->HasAttribute(name); }
void Element::setAttribute(const std::string& name, const std::string& value) const {
    if (m_e) { noted(el(m_e), &MutationTally::attr); el(m_e)->SetAttribute(name, value); }
}
void Element::removeAttribute(const std::string& name) const {
    if (m_e) el(m_e)->RemoveAttribute(name);
}

bool Element::setProperty(const std::string& name, const std::string& value) const {
    if (m_e) noted(el(m_e), &MutationTally::property);
    return m_e && el(m_e)->SetProperty(name, value);
}
void Element::removeProperty(const std::string& name) const {
    if (m_e) el(m_e)->RemoveProperty(name);
}
std::string Element::property(const std::string& name) const {
    if (!m_e) return {};
    const Rml::Property* p = el(m_e)->GetProperty(name);
    return p ? p->ToString() : std::string();
}

std::string Element::localProperty(const std::string& name) const {
    const Rml::Property* p = m_e ? el(m_e)->GetLocalProperty(name) : nullptr;
    return p ? p->ToString() : std::string();
}

void Element::setMarkup(const std::string& markup) const {
    if (m_e) { noted(el(m_e), &MutationTally::markup); el(m_e)->SetInnerRML(markup); }
}
std::string Element::markup() const { return m_e ? el(m_e)->GetInnerRML() : std::string(); }
void Element::setText(const std::string& text) const {
    if (m_e) { noted(el(m_e), &MutationTally::text); el(m_e)->SetInnerRML(escapeRmlText(text)); }
}
std::string Element::text() const {
    auto* t = m_e ? dynamic_cast<Rml::ElementText*>(el(m_e)) : nullptr;
    return t ? t->GetText() : std::string();
}

void Element::setClass(const std::string& name, bool on) const {
    if (m_e) { noted(el(m_e), &MutationTally::cls); el(m_e)->SetClass(name, on); }
}
bool Element::hasClass(const std::string& name) const { return m_e && el(m_e)->IsClassSet(name); }
std::string Element::classes() const { return m_e ? el(m_e)->GetClassNames() : std::string(); }

Element Element::parent() const { return fromNative(m_e ? el(m_e)->GetParentNode() : nullptr); }
Element Element::offsetParent() const { return fromNative(m_e ? el(m_e)->GetOffsetParent() : nullptr); }
size_t Element::childCount() const { return m_e ? size_t(el(m_e)->GetNumChildren()) : 0; }
Element Element::child(size_t index) const { return fromNative(m_e ? el(m_e)->GetChild(int(index)) : nullptr); }
Element Element::find(const std::string& id) const {
    if (!m_e) return {};
    Rml::ElementDocument* d = el(m_e)->GetOwnerDocument();
    return fromNative(d ? d->GetElementById(id) : el(m_e)->GetElementById(id));
}
std::vector<Element> Element::findByClass(const std::string& name) const {
    std::vector<Element> out;
    if (!m_e) return out;
    Rml::ElementList list;
    el(m_e)->GetElementsByClassName(list, name);
    out.reserve(list.size());
    for (Rml::Element* e : list) out.push_back(fromNative(e));
    return out;
}
Element Element::add(const std::string& tag) const {
    if (!m_e) return {};
    Rml::ElementDocument* d = el(m_e)->GetOwnerDocument();
    if (!d) return {};
    noted(el(m_e), &MutationTally::add);
    return fromNative(el(m_e)->AppendChild(d->CreateElement(tag)));
}
void Element::remove(Element child) const {
    if (m_e && child.m_e) { noted(el(m_e), &MutationTally::remove); el(m_e)->RemoveChild(el(child.m_e)); }
}
Document Element::document() const { return Document::fromNative(m_e ? el(m_e)->GetOwnerDocument() : nullptr); }

bool Element::visible() const { return m_e && el(m_e)->IsVisible(true); }
Box Element::box(Area a) const {
    if (!m_e) return {};
    const Rml::Vector2f at = el(m_e)->GetAbsoluteOffset(area(a));
    const Rml::Vector2f size = el(m_e)->GetBox().GetSize(area(a));
    return { at.x, at.y, size.x, size.y };
}
Edges Element::edges(Area a) const {
    if (!m_e) return {};
    const Rml::Box& b = el(m_e)->GetBox();
    const Rml::BoxArea ba = area(a);
    return { b.GetEdge(ba, Rml::BoxEdge::Top), b.GetEdge(ba, Rml::BoxEdge::Right), b.GetEdge(ba, Rml::BoxEdge::Bottom),
             b.GetEdge(ba, Rml::BoxEdge::Left) };
}
float Element::textWidth(const std::string& text) const {
    return m_e ? float(Rml::ElementUtilities::GetStringWidth(el(m_e), text)) : 0.0f;
}

bool Element::isField() const { return m_e && dynamic_cast<Rml::ElementFormControl*>(el(m_e)) != nullptr; }
std::string Element::value() const {
    auto* f = m_e ? dynamic_cast<Rml::ElementFormControl*>(el(m_e)) : nullptr;
    return f ? f->GetValue() : std::string();
}
void Element::setValue(const std::string& value) const {
    if (auto* f = m_e ? dynamic_cast<Rml::ElementFormControl*>(el(m_e)) : nullptr) f->SetValue(value);
}

void Element::scrollIntoView() const {
    if (m_e) el(m_e)->ScrollIntoView(false);
}
float Element::scrollTop() const { return m_e ? el(m_e)->GetScrollTop() : 0.0f; }
void Element::setScrollTop(float pixels) const {
    if (m_e) el(m_e)->SetScrollTop(pixels);
}
void Element::blur() const {
    if (m_e) el(m_e)->Blur();
}
void Element::focus() const {
    if (m_e) el(m_e)->Focus();
}
void Element::click() const {
    if (m_e) el(m_e)->Click();
}

bool Element::animate(const std::string& property, const std::string& to, float seconds, Curve curve, Ease ease, int repeat, bool alternate,
                      float delay) const {
    if (!m_e) return false;
    const Rml::PropertyDefinition* def = Rml::StyleSheetSpecification::GetProperty(property);
    Rml::Property target;
    if (!def || !def->ParseValue(target, to)) return false;
    static const Rml::Tween::Type kCurves[] = { Rml::Tween::Linear,  Rml::Tween::Quadratic, Rml::Tween::Cubic,       Rml::Tween::Quartic,
                                                Rml::Tween::Quintic, Rml::Tween::Sine,      Rml::Tween::Circular,    Rml::Tween::Exponential,
                                                Rml::Tween::Back,    Rml::Tween::Elastic,   Rml::Tween::Bounce };
    const Rml::Tween::Direction dir = ease == Ease::In ? Rml::Tween::In : ease == Ease::Out ? Rml::Tween::Out : Rml::Tween::InOut;
    return el(m_e)->Animate(property, target, seconds, Rml::Tween(kCurves[size_t(curve)], dir), repeat, alternate, delay);
}

bool Element::onDraw(std::function<void(Mesh&)> fn) const {
    auto* d = m_e ? dynamic_cast<DrawElement*>(el(m_e)) : nullptr;
    if (!d) return false;
    d->draw = std::move(fn);
    return true;
}

int Element::listen(const std::string& event, ElementHandler fn, bool capture) const {
    if (!m_e) return 0;
    const int id = g_nextListener++;
    Registered& r = listeners()[id];
    r.element = el(m_e);
    r.event = event;
    r.listener = std::make_unique<Listener>(id, std::move(fn));
    r.capture = capture;
    el(m_e)->AddEventListener(event, r.listener.get(), capture);
    return id;
}

void Element::unlisten(int id) {
    auto& all = listeners();
    const auto it = all.find(id);
    if (it == all.end()) return;
    Listener* l = it->second.listener.get();
    it->second.element->RemoveEventListener(it->second.event, l, it->second.capture); // OnDetach moves it to the graveyard
    if (all.count(id)) { // RmlUi didn't know it (already detached): drop it here
        graveyard().push_back(std::move(all[id].listener));
        all.erase(id);
    }
}

void Document::show(bool focus) const {
    if (m_d) doc(m_d)->Show(Rml::ModalFlag::None, focus ? Rml::FocusFlag::Auto : Rml::FocusFlag::None);
}
void Document::hide() const {
    if (m_d) doc(m_d)->Hide();
}
bool Document::visible() const { return m_d && doc(m_d)->IsVisible(); }
void Document::toFront() const {
    if (m_d) doc(m_d)->PullToFront();
}
void Document::toBack() const {
    if (m_d) doc(m_d)->PushToBack();
}
void Document::close() {
    if (!m_d) return;
    doc(m_d)->Close();
    m_d = nullptr;
}
void Document::update() const {
    if (m_d) doc(m_d)->UpdateDocument();
}
bool Document::addStyle(const std::string& rcss) const {
    if (!m_d || rcss.empty()) return false;
    Rml::ElementDocument* d = doc(m_d);
    Rml::SharedPtr<Rml::StyleSheetContainer> extra = Rml::Factory::InstanceStyleSheetString(rcss);
    if (!extra) return false;
    const Rml::StyleSheetContainer* base = d->GetStyleSheetContainer();
    d->SetStyleSheetContainer(base ? base->CombineStyleSheetContainer(*extra) : std::move(extra));
    return true;
}
Element Document::root() const { return Element::fromNative(m_d); }
std::string Document::attribute(const std::string& name, const std::string& fallback) const { return root().attribute(name, fallback); }
glm::vec2 Document::viewSize() const {
    const Rml::Context* c = m_d ? doc(m_d)->GetContext() : nullptr;
    return c ? glm::vec2(float(c->GetDimensions().x), float(c->GetDimensions().y)) : glm::vec2(0.0f);
}
float Document::dpRatio() const {
    const Rml::Context* c = m_d ? doc(m_d)->GetContext() : nullptr;
    return c ? c->GetDensityIndependentPixelRatio() : 1.0f;
}
std::string Document::source() const { return m_d ? doc(m_d)->GetSourceURL() : std::string(); }
std::string Document::title() const { return m_d ? doc(m_d)->GetTitle() : std::string(); }

bool isProperty(const std::string& name, const std::string& value) {
    const Rml::PropertyDefinition* def = Rml::StyleSheetSpecification::GetProperty(name);
    Rml::Property parsed;
    return def && def->ParseValue(parsed, value);
}

} // namespace khy::ui
