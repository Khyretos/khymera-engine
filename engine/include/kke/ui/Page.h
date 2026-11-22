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

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kke {

class Application;

namespace ui {

// What a page shows: a switch, a number, text, a list, or named fields.
class Value {
public:
    enum class Kind : uint8_t { None, Bool, Number, Text, List, Object };

    Value() = default;
    Value(bool b) : m_kind(Kind::Bool), m_number(b ? 1.0 : 0.0) {}
    Value(int n) : m_kind(Kind::Number), m_number(n) {}
    Value(unsigned n) : m_kind(Kind::Number), m_number(n) {}
    Value(float n) : m_kind(Kind::Number), m_number(n) {}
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
    size_t size() const { return m_items.size(); }
    const Value& at(size_t i) const { return m_items[i]; }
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

// What an element event tells: which element, where the pointer is, and for a drop what was dragged onto it.
struct ElementEvent {
    std::string type;          // "click", "dragdrop" ...
    std::string targetId;      // the id of the element the selector matched (empty if it has none)
    float x = 0.0f, y = 0.0f;  // the pointer, window points
    // Attributes (data-slot="b3") of the matched element, of the one dragged (dragdrop and dragend), and of the one dropped on.
    std::function<std::string(const std::string&)> attr;
    std::function<std::string(const std::string&)> draggedAttr;
    std::function<std::string(const std::string&)> dropTargetAttr;
};
using ElementHandler = std::function<void(const ElementEvent&)>;

// Where an element is, in the page's pixels.
struct Box {
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
};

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
    void on(const std::string& event, Handler handler);
    // A value an input in the .rml writes (<input data-value="address"/>, a checkbox): get(name) reads what the player typed, and
    // onChange calls `fn` each time it changes. Works after declare(), before or after load().
    void onChange(const std::string& name, std::function<void(const Value&)> fn);

    // Reads the .rml (a path under the game's folder, or an absolute path). False, with a warning in the log, when it can't.
    bool load(const std::string& path);
    bool loaded() const;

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
    const Value& get(const std::string& name) const;

    // Elements by their id="" in the .rml.
    bool has(const std::string& id) const;
    void setText(const std::string& id, const std::string& text);
    void setClass(const std::string& id, const std::string& name, bool on);
    void setProperty(const std::string& id, const std::string& property, const std::string& value);
    void setAttribute(const std::string& id, const std::string& attribute, const std::string& value);
    Box box(const std::string& id) const;
    // Hears an event of the elements a selector names: "#id" or ".class". Events: click, dblclick, mouseover, mouseout, focus, blur,
    // dragstart, dragover, dragdrop, dragend (the .rml marks what can be dragged with drag="drag"). It reaches `fn` for the matching
    // element or the one inside it. Before or after load().
    void listen(const std::string& selector, const std::string& event, ElementHandler fn);
    // Is the point (window points, like a mouse event's x, y) inside the element? False if there is no such element or it is hidden.
    bool over(const std::string& id, float x, float y) const;

private:
    struct Impl;
    friend void pagesUiShutDown();
    friend std::vector<PageValue> pageValues();
    std::unique_ptr<Impl> m;
};

} // namespace ui
} // namespace kke
