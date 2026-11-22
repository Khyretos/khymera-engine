#pragma once

// The game UI as a screen reader sees it (docs/ACCESSIBILITY.md "Screen
// reader"): RmlUi's visible documents turned into a tree of named, roled
// nodes (buttons, check boxes, sliders, text fields, headings, text), with
// the focused one marked. The platform bridge (kke/AccessKitBridge.h) hands
// it to AT-SPI (Linux), UI Automation (Windows) and NSAccessibility (macOS);
// without one, focus changes are spoken through Accessibility::announce.
//
// Markup can help: role="button" (or checkbox, radio, slider, link, heading,
// tab, dialog, alert, image, group, label) on any element, aria-label="..."
// for a name other than its text, aria-hidden="true" to leave a subtree out.
// An element with data-event-click / onclick / tab-index: auto is a button.

#include <cstdint>
#include <string>
#include <vector>

namespace Rml {
class Context;
class Element;
} // namespace Rml

namespace kke::ui {

// What an element is to a screen reader: a window, a button, a label and so on.
enum class AccessRole : uint8_t {
    Window,
    Document,
    Dialog,
    Alert,
    Group,
    Label,
    Heading,
    Image,
    Button,
    Link,
    Tab,
    CheckBox,
    RadioButton,
    Slider,
    ComboBox,
    TextInput,
    PasswordInput,
    MultilineTextInput,
    ProgressIndicator,
};

// The role as a word, for speech: "button", "check box", "slider" (English;
// translated through kke::Localization when the language has the key
// "a11y.role.<word>").
const char* roleWord(AccessRole role);

// One element: its id, role, name and state.
struct AccessNode {
    uint64_t id = 0; // stable while the element lives (the root is kRootId)
    AccessRole role = AccessRole::Group;
    std::string name;  // what it is called: aria-label, alt, title, or its text
    std::string value; // a text field's text (never a password's), a list's choice
    float x = 0, y = 0, width = 0, height = 0; // in window pixels
    bool focusable = false;
    bool disabled = false;
    int checked = -1;   // check box / radio: 0 or 1; -1 when it has no such state
    int level = 0;      // heading level (h1 = 1)
    bool hasNumber = false;
    double number = 0, minimum = 0, maximum = 0, step = 0; // slider, progress
    std::vector<uint64_t> children;

    bool operator==(const AccessNode&) const = default;
};

constexpr uint64_t kRootId = 1;

// All elements as a tree, and which one has the focus.
struct AccessTree {
    std::vector<AccessNode> nodes; // nodes[0] is the root (the window)
    uint64_t focus = kRootId;      // the focused node: the root when nothing is

    // An element by id, or null.
    const AccessNode* find(uint64_t id) const;
};

// The tree of the context's visible documents, under a window named `title`.
AccessTree accessTree(Rml::Context& context, const std::string& title);

// The nodes of `after` that are new or differ from `before` (what an update
// has to send). A node that went away is gone from its parent's children,
// so the parent is in the list.
std::vector<const AccessNode*> changedNodes(const AccessTree& before, const AccessTree& after);

// The element behind a node id, if it is still in the context (looked up,
// never dereferenced from the id).
Rml::Element* elementFor(Rml::Context& context, uint64_t id);

// What to say when the node gets focus: "Start game, button", "Music volume,
// slider, 80", "Subtitles, check box, checked", "Name, text field, Ken".
std::string spoken(const AccessNode& node);

} // namespace kke::ui
