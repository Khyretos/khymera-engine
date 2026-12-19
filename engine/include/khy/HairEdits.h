#pragma once
// HairEdits: what the editor's Hair panel changes about a game's hair
// (docs/EDITOR.md "The Hair panel"), kept next to the game's scripts in
// editor_hair.json and used by the game whether the editor is open or not,
// as editor_cloth.json is for cloth (khy/ClothEdits.h).
//
// Per hair, by its HairDesc::name: how the strands move (stiffness, bend,
// damping, air drag, friction, hold, the tethers), the hair as a whole
// (volume, cohesion) and how much wind reaches it. How the hair looks
// (colour, shine, curl, length) is the game's own: it is drawn from its
// description, not from the simulation. RigidWorld::addHair lays the edits
// the game has (watch::hairEdits(), khy/LiveWatch.h) over a hair with that
// name as it is added; the panel retunes the live ones
// (RigidWorld::retuneHair). Pure data, no GPU: tests/test_hair_edits.cpp.
#include "khy/Hair.h"

#include <filesystem>
#include <map>
#include <string>

namespace khy {

// One head of hair's tune: how stiff, soft and heavy its strands are, and how the wind takes them.
struct HairTune {
    float stretch = 0.0f, bend = 4.0f, stiffRoot = 0.25f; // softness (HairStyle)
    float density = 0.004f, damping = 0.2f, airDrag = 1.0f, friction = 0.3f;
    float thickness = 0.004f, hold = 0.0f, maxStretch = 1.05f, gravity = 1.0f;
    int iterations = 6;
    float volume = 0.0f, cohesion = 0.0f; // the hair as a whole
    float wind = 1.0f;                    // HairDesc::wind
};

// A description's tune, and a tune laid over a description.
HairTune hairTuneOf(const HairDesc& desc);
void applyHairTune(HairDesc& desc, const HairTune& tune); // (see hairTuneOf)
bool operator==(const HairTune& a, const HairTune& b);
inline bool operator!=(const HairTune& a, const HairTune& b) { return !(a == b); }

// The Hair panel's saved tunes, one per named hair (editor_hair.json in the project folder).
struct HairEdits {
    std::map<std::string, HairTune> hairs; // by HairDesc::name

    // Where the edits live for a game folder: <folder>/editor_hair.json.
    static std::filesystem::path fileIn(const std::filesystem::path& scriptsDir) { return scriptsDir / "editor_hair.json"; }
    // load: a missing file is no edits and not an error.
    [[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr);
    // Writes the file (false and why when it can't).
    [[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const;
    std::string toJson() const; // the file's text
    // Reads the file's text; false and why for a damaged one.
    [[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr);
    // The edit for this description's name over it; false when there is none (or it has no name).
    bool apply(HairDesc& desc) const;
};

// The tune as C++ a game can paste where it makes the hair: only what
// differs from HairStyle's defaults. `desc` is the variable's name ("d").
std::string hairTuneCpp(const HairTune& tune, const std::string& desc = "d");

} // namespace khy
