# khy/EditorHints.h

Guided hints (docs/EDITOR.md "Hints"): short "this is missing, add it?" lines the editor shows over the inspector for the picked thing, each with one button that fixes it. Pure logic: the editor gathers the facts, this says which hints apply (tests/test_editor_hints.cpp).

- `struct ModelFacts`: What the editor knows about a picked model, for the hints.
- `struct Hint`: One hint: what is missing, and what its button does.
- `std::vector<Hint> modelHints(const ModelFacts& facts)`: The hints for a picked model, most important first. Empty when nothing is missing.
- `bool looksLikeWeapon(const std::string& name)`: True when a model's name looks like a weapon's (case blind): Wep_, sword, gun, pistol, rifle, axe, bow, spear ...
