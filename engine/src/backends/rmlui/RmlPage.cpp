// khy::ui::Page on RmlUi: the only place a page meets the library (docs/BACKENDS.md "UI").
#include "khy/ui/Page.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/UiModule.h"
#include "RmlBackend.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/EventListener.h>

#include <algorithm>
#include <set>
#include <vector>

namespace khy::ui {

namespace {

using Rml::DataAddressEntry;
using Rml::DataVariable;
using Rml::Variant;

DataVariable variableOf(Value* v);

// Who wants to hear when the page writes a value (Page::onChange), by the value's address.
std::map<const Value*, std::function<void(const Value&)>>& watchers() {
    static std::map<const Value*, std::function<void(const Value&)>> w;
    return w;
}

// One definition per RmlUi kind, all reading a ui::Value.
class ScalarDef final : public Rml::VariableDefinition {
public:
    ScalarDef() : VariableDefinition(Rml::DataVariableType::Scalar) {}
    bool Get(void* ptr, Variant& out) override {
        const auto* v = static_cast<const Value*>(ptr);
        switch (v->kind()) {
        case Value::Kind::Bool: out = v->asBool(); break;
        case Value::Kind::Number: out = v->asNumber(); break;
        case Value::Kind::Text: out = Rml::String(v->asText()); break;
        default: out = Rml::String(); break;
        }
        return true;
    }
    // A text input or checkbox with data-value writes what the player typed back into the Value (as the kind it already is).
    bool Set(void* ptr, const Variant& in) override {
        auto* v = static_cast<Value*>(ptr);
        Value next;
        switch (v->kind()) {
        case Value::Kind::Bool: next = Value(in.Get<bool>()); break;
        case Value::Kind::Number: next = Value(in.Get<double>()); break;
        default: next = Value(in.Get<Rml::String>()); break;
        }
        if (next == *v) return true;
        *v = std::move(next);
        const auto it = watchers().find(v);
        if (it != watchers().end() && it->second) it->second(*v);
        return true;
    }
};

class ListDef final : public Rml::VariableDefinition {
public:
    ListDef() : VariableDefinition(Rml::DataVariableType::Array) {}
    int Size(void* ptr) override { return int(static_cast<const Value*>(ptr)->size()); }
    DataVariable Child(void* ptr, const DataAddressEntry& a) override {
        auto* v = static_cast<Value*>(ptr);
        if (a.index < 0 && a.name == "size") return Rml::MakeLiteralIntVariable(int(v->size())); // items.size, empty list too
        if (a.index < 0 || size_t(a.index) >= v->size()) return {};
        return variableOf(&v->at(size_t(a.index)));
    }
};

class ObjectDef final : public Rml::VariableDefinition {
public:
    ObjectDef() : VariableDefinition(Rml::DataVariableType::Struct) {}
    DataVariable Child(void* ptr, const DataAddressEntry& a) override {
        auto* v = static_cast<Value*>(ptr);
        const Value* f = v->find(a.name);
        return f ? variableOf(const_cast<Value*>(f)) : DataVariable{};
    }
    Rml::StringList ReflectMemberNames() override { return {}; }
};

ScalarDef g_scalar;
ListDef g_list;
ObjectDef g_object;

DataVariable variableOf(Value* v) {
    switch (v->kind()) {
    case Value::Kind::List: return DataVariable(&g_list, v);
    case Value::Kind::Object: return DataVariable(&g_object, v);
    default: return DataVariable(&g_scalar, v);
    }
}

Value fromVariant(const Variant& v) {
    switch (v.GetType()) {
    case Variant::BOOL: return Value(v.Get<bool>());
    case Variant::STRING: return Value(v.Get<Rml::String>());
    case Variant::NONE: return Value();
    default: return Value(v.Get<double>());
    }
}

} // namespace

// One listener on the document for every event name the page listens to; it finds the matching element from the target up.
struct Subscription {
    std::string selector, event;
    ElementHandler fn;
};

bool matches(Rml::Element* e, const std::string& selector) {
    if (selector.empty()) return false;
    if (selector[0] == '#') return e->GetId() == selector.substr(1);
    if (selector[0] == '.') return e->IsClassSet(selector.substr(1));
    return e->GetTagName() == selector;
}

// Every page that is alive, so the UI module can tell them when RmlUi goes down.
std::set<void*>& livePages();

struct Page::Impl {
    Application* app = nullptr;
    std::string model;
    std::map<std::string, Value> data;
    std::map<std::string, Handler> handlers;
    Rml::DataModelHandle handle;
    Rml::ElementDocument* doc = nullptr;
    Rml::Context* ctx = nullptr; // kept from load(): the destructor never looks the UI module up (it may be gone)
    const Value none;
    std::vector<Subscription> subscriptions;
    std::set<std::string> attached; // event names the document has our listener for
    struct Listener final : Rml::EventListener {
        Impl* owner = nullptr;
        void ProcessEvent(Rml::Event& event) override;
    } listener;

    Rml::Context* context() const {
        auto* ui = app->getModule<UiModule>();
        return ui ? rml::context(*ui) : nullptr;
    }
    Rml::Element* element(const std::string& id) const { return doc ? doc->GetElementById(id) : nullptr; }
    bool open(const std::string& full, const std::string* markup); // load() and loadText()
};

void Page::Impl::Listener::ProcessEvent(Rml::Event& event) {
    const std::string& type = event.GetType();
    auto attrOf = [](Rml::Element* e) {
        return [e](const std::string& name) { return e ? e->GetAttribute<Rml::String>(name, "") : std::string(); };
    };
    for (Rml::Element* e = event.GetTargetElement(); e; e = e->GetParentNode()) {
        bool any = false;
        for (const Subscription& s : owner->subscriptions) {
            if (s.event != type || !matches(e, s.selector)) continue;
            any = true;
            ElementEvent ev;
            ev.type = type;
            ev.targetId = e->GetId();
            ev.x = event.GetParameter<float>("mouse_x", 0.0f);
            ev.y = event.GetParameter<float>("mouse_y", 0.0f);
            ev.attr = attrOf(e);
            ev.dropTargetAttr = attrOf(e);
            auto* dragged = static_cast<Rml::Element*>(event.GetParameter<void*>("drag_element", nullptr));
            ev.draggedAttr = attrOf(dragged);
            Rml::Element* target = event.GetTargetElement();
            ev.target = [target] { return Element::fromNative(target); };
            ev.current = [e] { return Element::fromNative(e); };
            ev.dragged = [dragged] { return Element::fromNative(dragged); };
            ev.stop = [&event] { event.StopPropagation(); };
            ev.button = event.GetParameter<int>("button", 0);
            ev.value = event.GetParameter<Rml::String>("value", "");
            ev.linebreak = event.GetParameter<bool>("linebreak", false);
            ev.wheel = event.GetParameter<float>("wheel_delta_y", 0.0f);
            s.fn(ev);
        }
        if (any) break; // the innermost match hears it
    }
}

void Page::listen(const std::string& selector, const std::string& event, ElementHandler fn) {
    m->subscriptions.push_back({ selector, event, std::move(fn) });
    if (m->doc && m->attached.insert(event).second) m->doc->AddEventListener(event, &m->listener);
}

Page::Page(Application& app, std::string model) : m(std::make_unique<Impl>()) {
    m->listener.owner = m.get();
    livePages().insert(m.get());
    m->app = &app;
    m->model = std::move(model);
}

Page::~Page() {
    livePages().erase(m.get());
    for (auto& entry : m->data) watchers().erase(&entry.second);
    if (!m->doc || !m->ctx) return; // the UI shut down first (pagesUiShutDown): the document went with it
    for (const std::string& event : m->attached) m->doc->RemoveEventListener(event, &m->listener); // BUG-025: before the document goes
    m->doc->Close();
    m->ctx->RemoveDataModel(m->model);
}

void pagesUiShutDown() {
    for (void* entry : livePages()) {
        auto* page = static_cast<Page::Impl*>(entry);
        page->doc = nullptr;
        page->ctx = nullptr;
        page->handle = {};
    }
}

void Page::declare(const std::string& name, Value start) {
    if (m->doc) {
        log::get("UI")->warn("Page '{}': declare('{}') after load() does nothing", m->model, name);
        return;
    }
    m->data[name] = std::move(start);
}

void Page::onChange(const std::string& name, std::function<void(const Value&)> fn) {
    const auto it = m->data.find(name);
    if (it == m->data.end()) {
        log::get("UI")->warn("Page '{}': onChange('{}'): never declared", m->model, name);
        return;
    }
    watchers()[&it->second] = std::move(fn);
}

void Page::on(const std::string& event, Handler handler) { m->handlers[event] = std::move(handler); }

bool Page::load(const std::string& path) {
    const char* base = runtimeBasePath();
    const std::string full = (!path.empty() && path[0] == '/') || (path.size() > 1 && path[1] == ':') ? path : std::string(base ? base : "") + path;
    return m->open(full, nullptr);
}

bool Page::loadText(const std::string& markup, const std::string& name, std::source_location where) {
    if (!m->open(name, &markup)) return false;
    if (const Document d = document()) d.root().setAttribute("data-khy-cpp", where.file_name()); // the UI view's Source (G600)
    return true;
}

Document Page::document() const { return Document::fromNative(m->doc); }

bool Page::Impl::open(const std::string& full, const std::string* markup) {
    Impl* const mHere = this;
    Rml::Context* ctxHere = mHere->context();
    if (!ctxHere) return false;
    Rml::DataModelConstructor c = ctxHere->CreateDataModel(mHere->model);
    if (!c) {
        log::get("UI")->warn("Page '{}': the model name is taken", mHere->model);
        return false;
    }
    for (auto& [name, value] : mHere->data) c.BindCustomDataVariable(name, variableOf(&value));
    for (auto& [event, handler] : mHere->handlers) {
        Handler* h = &handler; // the map's nodes stay put
        c.BindEventCallback(event, [h](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& list) {
            Args args;
            args.reserve(list.size());
            for (const Variant& v : list) args.push_back(fromVariant(v));
            (*h)(args);
        });
    }
    mHere->handle = c.GetModelHandle();
    mHere->ctx = ctxHere;
    mHere->doc = markup ? ctxHere->LoadDocumentFromMemory(*markup, full) : ctxHere->LoadDocument(full);
    if (!mHere->doc) {
        log::get("UI")->warn("Page '{}': could not load {}", mHere->model, full);
        ctxHere->RemoveDataModel(mHere->model);
        return false;
    }
    for (const Subscription& s : mHere->subscriptions)
        if (mHere->attached.insert(s.event).second) mHere->doc->AddEventListener(s.event, &mHere->listener);
    return true;
}

std::set<void*>& livePages() {
    static std::set<void*> pages;
    return pages;
}

std::vector<PageValue> pageValues() {
    std::vector<PageValue> out;
    for (void* entry : livePages()) {
        const auto* page = static_cast<const Page::Impl*>(entry);
        for (const auto& [name, value] : page->data) out.push_back({ page->model, name, value });
    }
    std::sort(out.begin(), out.end(), [](const PageValue& a, const PageValue& b) { return a.model != b.model ? a.model < b.model : a.name < b.name; });
    return out;
}

bool Page::loaded() const { return m->doc != nullptr; }

void Page::show() {
    if (m->doc) m->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
}

void Page::toFront() {
    if (m->doc) m->doc->PullToFront();
}

void Page::hide() {
    if (m->doc) m->doc->Hide();
}

bool Page::visible() const { return m->doc && m->doc->IsVisible(); }

void Page::set(const std::string& name, Value value) {
    auto it = m->data.find(name);
    if (it == m->data.end()) {
        log::get("UI")->warn("Page '{}': '{}' was never declared", m->model, name);
        return;
    }
    if (it->second == value) return;
    const bool nested = value.kind() == Value::Kind::List || value.kind() == Value::Kind::Object;
    if (nested && it->second.kind() != value.kind()) {
        log::get("UI")->warn("Page '{}': '{}' changed between a list, an object and a plain value", m->model, name);
        return;
    }
    it->second = std::move(value);
    if (m->handle) m->handle.DirtyVariable(name);
}

const Value& Page::get(const std::string& name) const {
    const auto it = m->data.find(name);
    return it == m->data.end() ? m->none : it->second;
}

bool Page::has(const std::string& id) const { return m->element(id) != nullptr; }

void Page::setText(const std::string& id, const std::string& text) {
    if (Rml::Element* e = m->element(id)) e->SetInnerRML(text);
}

void Page::setClass(const std::string& id, const std::string& name, bool on) {
    if (Rml::Element* e = m->element(id)) e->SetClass(name, on);
}

void Page::setProperty(const std::string& id, const std::string& property, const std::string& value) {
    if (Rml::Element* e = m->element(id)) e->SetProperty(property, value);
}

void Page::setAttribute(const std::string& id, const std::string& attribute, const std::string& value) {
    if (Rml::Element* e = m->element(id)) e->SetAttribute(attribute, value);
}

Box Page::box(const std::string& id) const {
    Rml::Element* e = m->element(id);
    if (!e) return {};
    const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Padding);
    const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Padding);
    return { at.x, at.y, size.x, size.y };
}

bool Page::over(const std::string& id, float x, float y) const {
    Rml::Element* e = m->element(id);
    if (!e || !e->IsVisible(true)) return false;
    const Box b = box(id);
    return x >= b.x && y >= b.y && x < b.x + b.width && y < b.y + b.height;
}

} // namespace khy::ui
