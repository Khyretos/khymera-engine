# khy/UiProbe.h

UI probe (tools/editor/uitest/README.md): what the editor's ImGui drew in the last frame, as a list of controls with their screen rectangles, so a test can click every one of them with real (injected) mouse input and measure which were reached.

- `struct Item`: One control the editor drew last frame: its panel, name, kind and rectangle (for the mouse tests and the live link's ui_items).
- `struct Hover`: What the mouse is over now and what ImGui wants the mouse and keyboard for.
- `struct TextRun`: One run of drawn text (the glyphs of one string, as the draw list holds them): where, how big, what colour, on what background. The words are not in a draw list; a test matches a run to a control's label by its rectangle.
- `void start()`: forget what was seen, start listening
- `void stop()`: stop listening (what was seen stays readable)
- `bool active()`: between start() and stop()
- `void nextCombo(const char* label, const char* value, std::vector<std::string> options = {})`: The next control is a drop-down list (gui::beginCombo, gui::combo): its label, the value it shows, its choices.
- `void noteName(const char* text)`: the last item shows this text (ui::button and friends call it)
- `void noteTip(const char* text)`: the last item drawn has this tooltip (ui::tip and friends call it)
- `void noteTipFor(unsigned id, const char* text)`: the item with this ImGui id has this tooltip (a docked panel's tab, ui::tabTips)
- `void harvestText()`: after ImGui::Render(): read this frame's text runs from the draw lists (a no-op when off)
- `std::vector<TextRun> textRuns()`: the last harvested frame
- `std::vector<Item> items()`: the last complete frame
- `bool tabsSettled()`: false while a docked tab's rectangle changed since the frame before (or is still empty): ImGui's tab layout is a frame late, ask again
- `Hover hover()`: what is under the mouse now
- `std::vector<std::string> openPopups()`: the popups and menus open now, by window name
