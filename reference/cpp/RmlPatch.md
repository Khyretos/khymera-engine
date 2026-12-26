# khy/RmlPatch.h

Small, careful edits to an .rml file's text (task 158-12, the editor's UI tab): set one style property, the text inside one element or add a child, finding the element by its id. Everything else in the file (comments, spacing, the other elements, data bindings) stays exactly as it was, so a page a person wrote and the editor saved still reads like theirs. RML is XML-shaped: an element is closed by its own end tag or by "/>".

- `struct Found`: Where an element is found in the text.
- `bool find(const std::string& text, const std::string& id, Found& out)`: The element whose id attribute is `id` (outside comments). "" finds <body>.
- `bool setStyle(std::string& text, const std::string& id, const std::string& prop, const std::string& value)`: `prop: value;` in the element's style attribute (added when missing, replaced when there); an empty value takes the property out.
- `bool setInner(std::string& text, const std::string& id, const std::string& rml)`: Everything between the element's tags becomes `rml` (a self-closing element is opened up). Pass text through escapeText() unless it is markup.
- `bool appendChild(std::string& text, const std::string& parentId, const std::string& rml)`: `rml` added as the last child of the element (`parentId` "" = <body>), on its own line, indented like the parent's children.
- `std::string styleValue(const std::string& style, const std::string& prop)`: The value a style attribute string gives `prop` ("" when it has none).
- `std::string escapeText(const std::string& s)`: & < > " made safe for RML text and attribute values.
- `bool styleNumber(const std::string& text, float* value, std::string* unit)`: A style value as a number and its unit, for the UI view's drag fields (G545): "24dp" -> 24 "dp", "50%" -> 50 "%", "0.8" -> 0.8 "". False for a word ("auto", "bold") or anything after the unit.
