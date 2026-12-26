# khy/LoadingTips.h

What the load screen says while a game starts, under the logo (Kees 2026-12-06: "a percentage, and with what it's busy, and maybe some fun text underneath ... so people see something moving"): a line with the step and how far the start is ("Loading models" at the bar's left end, "42%" at its right), and at the bottom one tip at a time, changing every few seconds.

- `struct LoadingTips`: Pure logic: unit-tested (tests/test_load_progress.cpp).
- `std::string at(float clock) const`: The tip to show `clock` seconds into the start, of those for this profile, without its tag (they take turns; "" when there are none at all).
- `static bool showsOn(const std::string& tip, UiProfile screen, std::string* text = nullptr)`: Whether `tip` shows on `screen`; `text` (when given) gets it without its tag.
- `static const std::vector<std::string>& engineTips()`: The engine's own tips and fun lines.
- `static std::string stepWords(const std::string& label, bool wordsFromModule)`: What the start is doing: the words a module said (Application::reportLoading) as they are, or a module's name in plain words ("Models" -> "Loading models", "RigidBodies" -> "Waking up the physics").
- `static std::string percent(float fraction)`: How far, as the player reads it: "42%".
