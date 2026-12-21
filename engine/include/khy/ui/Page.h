#pragma once

// A page on screen: a menu, a HUD, a dialog (task 223, docs/BACKENDS.md "UI").
// A page is an .rml file plus the values it shows and the handlers its buttons call. A game uses these types
// and never the UI library's, so the library behind (RmlUi today) can change. Nothing here names it.
//
//   ui::Page hud(app, "hud");
//   hud.declare("score", 0);                      // every value the .rml reads, with its starting value
//   hud.declare("players", ui::Value::list());
//   hud.on("restart", [&](const ui::Args&) { restart(); });   // data-event-click="restart"
//   hud.load("ui/hud.rml");
//   ...
//   hud.set("score", 120);                        // refreshes the page, only when the value changed
//   hud.show();
//
// In the .rml: {{score}}, data-for="p : players" with {{p.name}}, data-event-click="restart", data-if="...".

#include "khy/ui/Element.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <source_location>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class Application;

namespace ui {

// What a page shows: a switch, a number, text, a list, or named fields.
class Value {
public:
    // What a page value holds: nothing, a bool, a number, a text, a list or an object.
    enum class Kind : uint8_t { None, Bool, Number, Text, List, Object };

    Value() = default;
    Value(bool b) : m_kind(Kind::Bool), m_number(b ? 1.0 : 0.0) {}
    Value(int n) : m_kind(Kind::Number), m_number(n) {}
    Value(unsigned n) : m_kind(Kind::Number), m_number(n) {}
    Value(float n) : m_kind(Kind::Number), m_number(double(n)) {}
    Value(double n) : m_kind(Kind::Number), m_number(n) {}
    Value(const char* s) : m_kind(Kind::Text), m_text(s ? s : "") {}
    Value(std::string s) : m_kind(Kind::Text), m_text(std::move(s)) {}

    // Makes an empty list value.
    static Value list() { Value v; v.m_kind = Kind::List; return v; }
    // Makes an empty object value.
    static Value object() { Value v; v.m_kind = Kind::Object; return v; }

    // What kind of value this is.
    Kind kind() const { return m_kind; }
    // The value as true or false.
    bool asBool() const { return m_kind == Kind::Text ? !m_text.empty() : m_number != 0.0; }
    // The value as a number.
    double asNumber() const { return m_number; }
    // The value as a whole number.
    int asInt() const { return static_cast<int>(m_number); }
    // The value as text.
    const std::string& asText() const { return m_text; }

    // A list: push() adds an item, at() reads one, size() counts them.
    Value& push(Value item) { m_kind = Kind::List; m_items.push_back(std::move(item)); return m_items.back(); }
    // How many items a list holds.
    size_t size() const { return m_items.size(); }
    // A list's item (read only).
    const Value& at(size_t i) const { return m_items[i]; }
    // A list's item.
    Value& at(size_t i) { return m_items[i]; }
    // An object: value["name"] makes the field when it is not there.
    Value& operator[](const std::string& field) { m_kind = Kind::Object; return m_fields[field]; }
    // A field of an object value, or null.
    const Value* find(const std::string& field) const {
        const auto it = m_fields.find(field);
        return it == m_fields.end() ? nullptr : &it->second;
    }
    // All fields of an object value.
    const std::map<std::string, Value>& fields() const { return m_fields; }

    bool operator==(const Value& o) const {
        return m_kind == o.m_kind && m_number == o.m_number && m_text == o.m_text && m_items == o.m_items && m_fields == o.m_fields;
    }
    bool operator!=(const Value& o) const { return !(*this == o); }

private:
    Kind m_kind = Kind::None;
    double m_number = 0.0;
    std::string m_text;
    std::vector<Value> m_items;
    std::map<std::string, Value> m_fields;
};

// What a button hands its handler: data-event-click="pick(3, 'red')" gives [3, "red"].
using Args = std::vector<Value>;
using Handler = std::function<void(const Args&)>;

// One value a page declared, for tools (the editor's UI tab lists them to bind, so a binding is picked, never typed).
struct PageValue {
    std::string model; // the page's data-model name
    std::string name;  // what the .rml reads: {{name}}
    Value value;       // its value now
};
// Every value every live page declared, by model then name.
std::vector<PageValue> pageValues();

// Called by the UI module when RmlUi goes down: every page still alive forgets its document, so destroying it afterwards touches
// nothing. Games never call this.
void pagesUiShutDown();

// A page on screen: declare its values and handlers, load a .rml file, then show it.
class Page {
public:
    // `model` is the name the .rml's data-model attribute uses.
    Page(Application& app, std::string model);
    ~Page();
    Page(const Page&) = delete;
    Page& operator=(const Page&) = delete;

    // Before load(): the values the page reads and the handlers it calls.
    void declare(const std::string& name, Value start);
    // Calls the handler when the page sends that event (data-event-click="name" in the .rml).
    void on(const std::string& event, Handler handler);
    // A value an input in the .rml writes (<input data-value="address"/>, a checkbox): get(name) reads what the player typed, and
    // onChange calls `fn` each time it changes. Works after declare(), before or after load().
    void onChange(const std::string& name, std::function<void(const Value&)> fn);

    // Reads the .rml (a path under the game's folder, or an absolute path). False, with a warning in the log, when it can't.
    [[nodiscard]] bool load(const std::string& path);
    // The same with markup made in code; `name` is what the log calls it and where its relative paths (images, style sheets) start.
    // `where` (left as it is) is the C++ file that holds the markup: the editor's UI view shows it as the page's source (G600).
    [[nodiscard]] bool loadText(const std::string& markup, const std::string& name, std::source_location where = std::source_location::current());
    // True when the page's markup loaded.
    [[nodiscard]] bool loaded() const;
    // The loaded page's elements (khy/ui/Element.h), for what values and handlers don't cover. Empty before load().
    Document document() const;

    // Shows the page.
    void show();
    // Draws the page over the other pages from now on.
    void toFront();
    // Hides the page.
    void hide();
    // True when the page is shown.
    bool visible() const;

    // After load(): changes a declared value. A value that is the same as before does nothing.
    void set(const std::string& name, Value value);
    // A value set on the page (or declared), or none.
    const Value& get(const std::string& name) const;

    // Elements by their id="" in the .rml.
    bool has(const std::string& id) const;
    // Sets an element's text by its id.
    void setText(const std::string& id, const std::string& text);
    // Sets or clears a class on an element by its id.
    void setClass(const std::string& id, const std::string& name, bool on);
    // Sets a style property on an element by its id.
    void setProperty(const std::string& id, const std::string& property, const std::string& value);
    // Sets an attribute on an element by its id.
    void setAttribute(const std::string& id, const std::string& attribute, const std::string& value);
    // Where an element is on screen, by its id.
    Box box(const std::string& id) const;
    // Hears an event of the elements a selector names: "#id" or ".class". Events: click, dblclick, mouseover, mouseout, focus, blur,
    // dragstart, dragover, dragdrop, dragend (the .rml marks what can be dragged with drag="drag"). It reaches `fn` for the matching
    // element or the one inside it. Before or after load().
    void listen(const std::string& selector, const std::string& event, ElementHandler fn);
    // Is the point (window points, like a mouse event's x, y) inside the element? False if there is no such element or it is hidden.
    bool over(const std::string& id, float x, float y) const;

private:
    struct Impl;
    // Closes every page when the UI shuts down.
    friend void pagesUiShutDown();
    // Every page's values, for the editor's watch.
    friend std::vector<PageValue> pageValues();
    std::unique_ptr<Impl> m;
};

} // namespace ui
} // namespace khy
