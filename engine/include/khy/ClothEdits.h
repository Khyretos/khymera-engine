#pragma once
// ClothEdits: what the editor's Cloth panel changes about a game's cloth
// (docs/EDITOR.md "The Cloth panel"), kept next to the game's scripts in
// editor_cloth.json and used by the game whether the editor is open or not,
// as editor_animation.json is for clips (khy/AnimEdits.h).
//
// Per cloth, by its ClothDesc::name: the fabric (every number of
// khy::Fabric, behaviour and look), how much gravity and wind reach it, and
// the back-stop of worn cloth. RigidWorld::addCloth lays the edits the game
// has (watch::clothEdits(), khy/LiveWatch.h) over a cloth with that name as
// it is added; the panel retunes the live ones (RigidWorld::retuneCloth).
// Pure data, no GPU: tests/test_cloth_edits.cpp.
#include "khy/Cloth.h"

#include <filesystem>
#include <map>
#include <string>

namespace khy {

// One cloth's tune: its fabric numbers and how strongly gravity and wind pull it.
struct ClothTune {
    Fabric fabric;
    float gravity = 1.0f;   // ClothDesc::gravity
    float wind = 1.0f;      // ClothDesc::wind
    float backStop = 0.02f; // ClothDesc::backStop (m)
};

// A description's tune, and a tune laid over a description.
ClothTune clothTuneOf(const ClothDesc& desc);
void applyClothTune(ClothDesc& desc, const ClothTune& tune); // the tune's values into desc
bool operator==(const ClothTune& a, const ClothTune& b);
inline bool operator!=(const ClothTune& a, const ClothTune& b) { return !(a == b); }

// The Cloth panel's saved tunes, one per named cloth (editor_cloth.json in the game's scripts folder).
struct ClothEdits {
    std::map<std::string, ClothTune> cloths; // by ClothDesc::name

    // Where the edits live for a game: <scriptsDir>/editor_cloth.json.
    static std::filesystem::path fileIn(const std::filesystem::path& scriptsDir) { return scriptsDir / "editor_cloth.json"; }
    // load: a missing file is no edits and not an error.
    [[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr);
    [[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const;
    std::string toJson() const;
    [[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr);
    // The edit for this description's name over it; false when there is none (or it has no name).
    bool apply(ClothDesc& desc) const;
};

// The tune as C++ a game can paste where it makes the cloth: only what
// differs from the fabric preset of the same name (clothFabric()), and from
// ClothDesc's defaults. `desc` is the variable's name ("d").
std::string clothTuneCpp(const ClothTune& tune, const std::string& desc = "d");

} // namespace khy
