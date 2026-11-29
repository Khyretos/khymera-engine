#pragma once
// Learned from (idea only, nothing copied): Godot's Theme (https://docs.godotengine.org/en/stable/classes/class_theme.html)
// and Unity's USS (https://docs.unity3d.com/Manual/UIE-USS.html): a game restyles an engine page with its own sheet.

// Elements and documents on screen, in the engine's words (task 221, docs/BACKENDS.md "UI").
// A Document is one loaded .rml page; an Element is one tag inside it. Both are small handles: copy them freely, an empty one
// (not found, or its page closed) does nothing and reads as empty. The UI library behind them (RmlUi today) is never named here,
// so it can be swapped by writing engine/src/backends/<library>/ again.
//
//   ui::Document doc = ui->loadText(kRml, "loading_bar");    // or ui->load("ui/menu.rml")
//   doc.show();
//   if (ui::Element bar = doc.find("fill")) bar.setProperty("width", "40%");
//   doc.find("ok").listen("click", [](const ui::ElementEvent& e) { ... });
//   doc.close();                                              // its listeners go with it
//
// Most game UI wants khy/ui/Page.h (declared values, {{bindings}}, handlers) and never touches elements; these are for the engine's
// own panels and for code that builds rows by hand.

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy::ui {

class Document;
class Element;

// Which edge of an element's box a size or position is measured to (the CSS box model).
enum class Area : uint8_t { Content, Padding, Border, Margin };

// The curve of an animation (Element::animate). In, Out, InOut say which end is eased.
enum class Curve : uint8_t { Linear, Quadratic, Cubic, Quartic, Quintic, Sine, Circular, Exponential, Back, Elastic, Bounce };
// Which end of the curve is eased: the start (In), the end (Out) or both (InOut).
enum class Ease : uint8_t { In, Out, InOut };

// Where an element is, in the UI's pixels (the same space as ElementEvent::x, y).
struct Box {
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
    // Top-left corner, in pixels.
    glm::vec2 at() const { return { x, y }; }
    // Width and height, in pixels.
    glm::vec2 size() const { return { width, height }; }
};

// The four edge widths of one area of a box (padding, border, margin).
struct Edges {
    float top = 0.0f, right = 0.0f, bottom = 0.0f, left = 0.0f;
};

// What an element event tells: which element, where the pointer is, and for a drop what was dragged onto it.
struct ElementEvent {
    std::string type;          // "click", "dragdrop", "keydown" ...
    std::string targetId;      // the id of the element that heard it (empty if it has none)
    float x = 0.0f, y = 0.0f;  // the pointer, UI pixels
    // Attributes (data-slot="b3") of the element that heard it, of the one dragged (dragdrop and dragend), and of the one dropped on.
    std::function<std::string(const std::string&)> attr;
    std::function<std::string(const std::string&)> draggedAttr;
    std::function<std::string(const std::string&)> dropTargetAttr;
    // The elements themselves (empty when there is none): the innermost one the event started at, the one listening, the one dragged.
    std::function<Element()> target;
    std::function<Element()> current;
    std::function<Element()> dragged;
    int button = 0;            // mousedown, mouseup: 0 left, 1 right, 2 middle
    std::string value;         // change: what the field holds now
    bool linebreak = false;    // change: Enter was pressed in a text field
    float wheel = 0.0f;        // mousescroll: lines, down is positive
    // Stops the event here: parents and the page's other listeners don't hear it.
    std::function<void()> stop;
};
using ElementHandler = std::function<void(const ElementEvent&)>;

// Triangles an element draws itself (Element::onDraw): curves, dotted grids, what markup can't. Points are the element's own pixels
// (0, 0 is its top left); colours are 0..1, not premultiplied.
struct Mesh {
    // One corner: where (the element's pixels) and its colour.
    struct Vertex {
        glm::vec2 at;
        glm::vec4 colour;
    };
    std::vector<Vertex> vertices;
    std::vector<int> indices;
    // Adds a four-cornered shape, corners in order around it.
    void quad(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c, const glm::vec2& d, const glm::vec4& colour) {
        const int base = static_cast<int>(vertices.size());
        for (const glm::vec2& p : { a, b, c, d }) vertices.push_back({ p, colour });
        indices.insert(indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
};

// One element of a page. Empty (false) when a lookup found nothing.
// Element and Document are handles, like pointers: copying one is cheap, and const is about the handle, so a const
// Element can still be changed (setProperty, setText ...). A handle to an element that was removed must not be used.
class Element {
public:
    Element() = default;
    Element(std::nullptr_t) {} // "no element", so `e = nullptr` and `e == nullptr` read as they do for a pointer
    // True when it is an element (a lookup found one).
    explicit operator bool() const { return m_e != nullptr; }
    bool operator==(const Element& o) const { return m_e == o.m_e; }
    bool operator!=(const Element& o) const { return m_e != o.m_e; }
    bool operator<(const Element& o) const { return m_e < o.m_e; } // to keep elements in a std::set or std::map

    // The element's id attribute ("" if none).
    std::string id() const;
    // Sets the id attribute.
    void setId(const std::string& id) const;
    // The tag name ("div", "button" ...).
    std::string tag() const;

    // An attribute's text, or `fallback` when it is not set.
    std::string attribute(const std::string& name, const std::string& fallback = {}) const;
    // An attribute as a number (data-row="3"), or the fallback when it is missing or not a number.
    int attributeInt(const std::string& name, int fallback = 0) const;
    // The same as a decimal number.
    float attributeFloat(const std::string& name, float fallback = 0.0f) const;
    // True when the attribute is set.
    bool hasAttribute(const std::string& name) const;
    // Sets an attribute's text.
    void setAttribute(const std::string& name, const std::string& value) const;
    // Takes the attribute off.
    void removeAttribute(const std::string& name) const;

    // A style property (RCSS): setProperty("width", "40%"), false when it isn't one. property() reads the value in effect, as text.
    bool setProperty(const std::string& name, const std::string& value) const;
    // Takes off a property setProperty set; the style sheet's value applies again.
    void removeProperty(const std::string& name) const;
    // The value of the property in effect now, as text.
    std::string property(const std::string& name) const;
    // The value set for this element itself: its style="", setProperty, or a style sheet rule that matches it. Empty when it only
    // inherits the value or has the default.
    std::string localProperty(const std::string& name) const;

    // Markup inside the element ("<b>4</b> left"). setText escapes, so a player's name never becomes markup.
    void setMarkup(const std::string& markup) const;
    // The markup inside the element.
    std::string markup() const;
    // Puts plain text inside (escaped: < and & show as themselves).
    void setText(const std::string& text) const;
    // The plain text of a text node (what a player reads), empty for other elements.
    std::string text() const;

    // Adds (`on`) or removes a class.
    void setClass(const std::string& name, bool on) const;
    // Is the class set?
    bool hasClass(const std::string& name) const;
    // Every class, space separated.
    std::string classes() const;

    // The parent element (empty for the root).
    Element parent() const;
    // The element its position is measured from (the nearest positioned one it is inside).
    Element offsetParent() const;
    // How many elements are directly inside it.
    size_t childCount() const;
    // The child at `index` (from 0), or empty.
    Element child(size_t index) const;
    // Another element of the same page by its id.
    Element find(const std::string& id) const;
    // Elements inside this one with the class.
    std::vector<Element> findByClass(const std::string& name) const;
    // Adds a new <tag> element as the last child and gives it back.
    Element add(const std::string& tag) const;
    // Removes a child of this element (and everything inside it).
    void remove(Element child) const;
    // The page it is on.
    Document document() const;

    // Shown, counting its parents (false inside a hidden panel).
    bool visible() const;
    // Where it is on screen, measured to the given edge.
    Box box(Area area = Area::Border) const;
    // Its size alone, measured to the given edge.
    float width(Area area = Area::Border) const { return box(area).width; }
    // Its height alone, measured to the given edge.
    float height(Area area = Area::Border) const { return box(area).height; }
    // The widths of one area's four edges (padding, border or margin), UI pixels.
    Edges edges(Area area) const;
    // The width of the text with this element's font, in UI pixels.
    float textWidth(const std::string& text) const;

    // Form fields (<input>, <select>, <textarea>): whether it is one, and what is in it.
    bool isField() const;
    // What is in the field now ("" for other elements).
    std::string value() const;
    // Puts a value in the field.
    void setValue(const std::string& value) const;

    // Scrolls its containers so it is in view.
    void scrollIntoView() const;
    // How far its content is scrolled down, in UI pixels.
    float scrollTop() const;
    // Scrolls its content to that many UI pixels down.
    void setScrollTop(float pixels) const;
    // Gives it keyboard and pad focus.
    void focus() const;
    // Takes keyboard and pad focus away from it.
    void blur() const;
    // Clicks it, as a player would (its click listeners run).
    void click() const;
    // Animates a style property from its value now to `to` over `seconds`. False if the property can't animate.
    bool animate(const std::string& property, const std::string& to, float seconds, Curve curve = Curve::Linear,
                 Ease ease = Ease::InOut, int repeat = 1, bool alternate = false, float delay = 0.0f) const;

    // A <draw> element (in the .rml: <draw id="wires"/>) calls fn each frame it is shown and draws what fn put in the mesh, under
    // its children. False for any other element.
    bool onDraw(std::function<void(Mesh&)> fn) const;

    // Hears an event at this element or any inside it ("click", "mouseover", "dragdrop", "keydown", ...). The listener goes when the
    // document closes, or with unlisten(the number this returns).
    // capture: hear it on the way in, before the element it is for (for events that don't bubble up, such as blur).
    int listen(const std::string& event, ElementHandler fn, bool capture = false) const;
    // Stops the listener listen() returned that number for.
    static void unlisten(int id);

    // The library's own element, for engine/src/backends only.
    void* native() const { return m_e; }
    // A handle on the library's own element (backends only).
    static Element fromNative(void* e) { Element out; out.m_e = e; return out; }

private:
    void* m_e = nullptr;
};

// One loaded page.
class Document {
public:
    Document() = default;
    Document(std::nullptr_t) {}
    // True when it is a page (loading worked).
    explicit operator bool() const { return m_d != nullptr; }
    bool operator==(const Document& o) const { return m_d == o.m_d; }
    bool operator!=(const Document& o) const { return m_d != o.m_d; }
    bool operator==(const Element& e) const { return root() == e; }
    // A page is also its own top element (its <body>): it can be picked, compared and walked like one.
    operator Element() const { return root(); }
    // An attribute of the document's root element, or `fallback`.
    std::string attribute(const std::string& name, const std::string& fallback = {}) const;

    // Shows it (focus: true moves keyboard and pad focus onto it, for menus).
    void show(bool focus = false) const;
    // Hides it; it stays loaded.
    void hide() const;
    // Shown now.
    bool visible() const;
    // Draws it over the other pages.
    void toFront() const;
    // Draws it under the other pages.
    void toBack() const;
    // Closes it for good: its elements and listeners go, every handle to it is empty from now on.
    void close();
    // Lays it out now instead of before the frame draws (to read box() right after a change).
    void update() const;
    // Adds RCSS after the document's own sheets, so its rules win (a game's look for an engine page,
    // like a Godot Theme or a Unity USS file). False when the text does not parse. A style sheet hot
    // reload (UiModule::reloadStyleSheets) drops it: add it again then.
    bool addStyle(const std::string& rcss) const;

    // The document's root element.
    Element root() const;
    // The element with this id anywhere in the document (empty if none).
    Element find(const std::string& id) const { return root().find(id); }
    // The same as on root(): the page's own style and classes.
    bool setProperty(const std::string& name, const std::string& value) const { return root().setProperty(name, value); }
    // Adds (`on`) or removes a class on the page's root.
    void setClass(const std::string& name, bool on) const { root().setClass(name, on); }
    // Is the class set on the page's root?
    bool hasClass(const std::string& name) const { return root().hasClass(name); }
    // Elements of the page with the class.
    std::vector<Element> findByClass(const std::string& name) const { return root().findByClass(name); }
    // The UI it is in: its size in pixels, and how many pixels a dp is.
    glm::vec2 viewSize() const;
    // How many pixels one dp is.
    float dpRatio() const;
    // The file it came from (or the name loadText gave).
    std::string source() const;
    // Its <title> ("" when it has none).
    std::string title() const;

    // The backend's own document pointer (backends only).
    void* native() const { return m_d; }
    // A handle on a backend document pointer (backends only).
    static Document fromNative(void* d) { Document out; out.m_d = d; return out; }

private:
    void* m_d = nullptr;
};

// True when `name: value` is a style property the UI understands ("width", "40%").
bool isProperty(const std::string& name, const std::string& value);

} // namespace khy::ui
