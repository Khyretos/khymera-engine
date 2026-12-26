# khy/UiAccess.h

The game UI as a screen reader sees it (docs/ACCESSIBILITY.md "Screen reader"): the UI's visible pages turned into a tree of named, roled nodes (buttons, check boxes, sliders, text fields, headings, text), with the focused one marked. The platform bridge (khy/AccessKitBridge.h) hands it to AT-SPI (Linux), UI Automation (Windows) and NSAccessibility (macOS); without one, focus changes are spoken through Accessibility::announce.

- `enum class AccessRole : uint8_t`: What an element is to a screen reader: a window, a button, a label and so on.
- `const char* roleWord(AccessRole role)`: The role as a word, for speech: "button", "check box", "slider" (English; translated through khy::Localization when the language has the key "a11y.role.<word>").
- `struct AccessNode`: One element: its id, role, name and state.
- `struct AccessTree`: All elements as a tree, and which one has the focus.
- `const AccessNode* find(uint64_t id) const`: An element by id, or null.
- `std::vector<const AccessNode*> changedNodes(const AccessTree& before, const AccessTree& after)`: The nodes of `after` that are new or differ from `before` (what an update has to send). A node that went away is gone from its parent's children, so the parent is in the list.
- `std::string spoken(const AccessNode& node)`: What to say when the node gets focus: "Start game, button", "Music volume, slider, 80", "Subtitles, check box, checked", "Name, text field, Ken".
