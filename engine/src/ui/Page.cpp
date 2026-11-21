// kke::ui::Page on RmlUi: the only place a page meets the library (docs/BACKENDS.md "UI").
#include "kke/ui/Page.h"

#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/RuntimeFolder.h"
#include "kke/modules/UiModule.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>

namespace kke::ui {

namespace {

using Rml::DataAddressEntry;
using Rml::DataVariable;
using Rml::Variant;

DataVariable variableOf(Value* v);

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
    bool Set(void*, const Variant&) override { return false; } // a page shows values; the game sets them
};

class ListDef final : public Rml::VariableDefinition {
public:
    ListDef() : VariableDefinition(Rml::DataVariableType::Array) {}
    int Size(void* ptr) override { return int(static_cast<const Value*>(ptr)->size()); }
    DataVariable Child(void* ptr, const DataAddressEntry& a) override {
        auto* v = static_cast<Value*>(ptr);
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

struct Page::Impl {
    Application* app = nullptr;
    std::string model;
    std::map<std::string, Value> data;
    std::map<std::string, Handler> handlers;
    Rml::DataModelHandle handle;
    Rml::ElementDocument* doc = nullptr;
    const Value none;

    Rml::Context* context() const {
        auto* ui = app->getModule<UiModule>();
        return ui ? ui->context() : nullptr;
    }
    Rml::Element* element(const std::string& id) const { return doc ? doc->GetElementById(id) : nullptr; }
};

Page::Page(Application& app, std::string model) : m(std::make_unique<Impl>()) {
    m->app = &app;
    m->model = std::move(model);
}

Page::~Page() {
    if (!m->doc) return;
    if (Rml::Context* ctx = m->context()) { // gone already when the UI shut down first
        m->doc->Close();
        ctx->RemoveDataModel(m->model);
    }
}

void Page::declare(const std::string& name, Value start) {
    if (m->doc) {
        log::get("UI")->warn("Page '{}': declare('{}') after load() does nothing", m->model, name);
        return;
    }
    m->data[name] = std::move(start);
}

void Page::on(const std::string& event, Handler handler) { m->handlers[event] = std::move(handler); }

bool Page::load(const std::string& path) {
    Rml::Context* ctx = m->context();
    if (!ctx) return false;
    Rml::DataModelConstructor c = ctx->CreateDataModel(m->model);
    if (!c) {
        log::get("UI")->warn("Page '{}': the model name is taken", m->model);
        return false;
    }
    for (auto& [name, value] : m->data) c.BindCustomDataVariable(name, variableOf(&value));
    for (auto& [event, handler] : m->handlers) {
        Handler* h = &handler; // the map's nodes stay put
        c.BindEventCallback(event, [h](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& list) {
            Args args;
            args.reserve(list.size());
            for (const Variant& v : list) args.push_back(fromVariant(v));
            (*h)(args);
        });
    }
    m->handle = c.GetModelHandle();
    const char* base = runtimeBasePath();
    const std::string full = std::string(base ? base : "") + path;
    m->doc = ctx->LoadDocument(full);
    if (!m->doc) {
        log::get("UI")->warn("Page '{}': could not load {}", m->model, full);
        ctx->RemoveDataModel(m->model);
        return false;
    }
    return true;
}

bool Page::loaded() const { return m->doc != nullptr; }

void Page::show() {
    if (m->doc) m->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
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

} // namespace kke::ui
