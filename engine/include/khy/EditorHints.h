#pragma once

// Guided hints (docs/EDITOR.md "Hints"): short "this is missing, add it?" lines the editor shows over the
// inspector for the picked thing, each with one button that fixes it. Pure logic: the editor gathers the facts,
// this says which hints apply (tests/test_editor_hints.cpp).

#include <string>
#include <vector>

namespace khy::editor {

// What the editor knows about a picked model, for the hints.
struct ModelFacts {
    bool character = false;   // it has bones (a person, an animal)
    bool collider = false;    // a physics body overlaps it, or its asset has a "body" shape
    bool canKeep = true;      // its asset has a key in interactions.json (a pack's or the game's file)
    bool pickup = false;      // tagged pickup or inventory
    bool grip = false;        // its asset has a grab point
    bool weapon = false;      // its name says it is a weapon (Wep_, sword, gun, pistol, rifle, axe ...)
    bool forward = false;     // its asset says which way it points
};

// One hint: what is missing, and what its button does.
struct Hint {
    std::string id;     // "collider", "grip", "forward": what the button runs (EditorModule::runHint)
    std::string text;   // the line shown
    std::string action; // the button's label
};

// The hints for a picked model, most important first. Empty when nothing is missing.
std::vector<Hint> modelHints(const ModelFacts& facts);

// True when a model's name looks like a weapon's (case blind): Wep_, sword, gun, pistol, rifle, axe, bow, spear ...
bool looksLikeWeapon(const std::string& name);

} // namespace khy::editor
