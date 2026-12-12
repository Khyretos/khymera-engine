#pragma once
// Small, careful edits to an .rml file's text (task 158-12, the editor's UI
// tab): set one style property, the text inside one element or add a child,
// finding the element by its id. Everything else in the file (comments,
// spacing, the other elements, data bindings) stays exactly as it was, so a
// page a person wrote and the editor saved still reads like theirs. RML is
// XML-shaped: an element is closed by its own end tag or by "/>".
#include <string>

namespace khy::rmlpatch {

// Where an element is found in the text.
struct Found {
    size_t openStart = 0, openEnd = 0;   // "<div id=..." .. just past its '>'
    size_t closeStart = 0, closeEnd = 0; // "</div>" (both openEnd when it closes itself)
    bool selfClosing = false;
    int line = 0;                        // 1-based line of the opening tag
};

// The element whose id attribute is `id` (outside comments). "" finds <body>.
bool find(const std::string& text, const std::string& id, Found& out);
// `prop: value;` in the element's style attribute (added when missing,
// replaced when there); an empty value takes the property out.
bool setStyle(std::string& text, const std::string& id, const std::string& prop, const std::string& value);
// Everything between the element's tags becomes `rml` (a self-closing element
// is opened up). Pass text through escapeText() unless it is markup.
bool setInner(std::string& text, const std::string& id, const std::string& rml);
// `rml` added as the last child of the element (`parentId` "" = <body>), on
// its own line, indented like the parent's children.
bool appendChild(std::string& text, const std::string& parentId, const std::string& rml);
// The value a style attribute string gives `prop` ("" when it has none).
std::string styleValue(const std::string& style, const std::string& prop);
// & < > " made safe for RML text and attribute values.
std::string escapeText(const std::string& s);
// A style value as a number and its unit, for the UI view's drag fields (G545): "24dp" -> 24 "dp", "50%" -> 50 "%",
// "0.8" -> 0.8 "". False for a word ("auto", "bold") or anything after the unit.
bool styleNumber(const std::string& text, float* value, std::string* unit);

} // namespace khy::rmlpatch
