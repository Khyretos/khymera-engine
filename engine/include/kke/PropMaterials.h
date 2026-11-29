#pragma once
// What each prop is made of (docs/MATERIALS.md "Props"): a MaterialLibrary id for an asset, read from its name
// ("SM_Prop_CardboardBox_01" is cardboard, "SM_Prop_Pipe_Concrete_01" concrete), with a project's own choices over
// that (prop_materials.json; the editor's Inspector sets them).
//
//   const std::string made = kke::PropMaterials::shared().of("POLYGON_Construction/SM_Prop_Cone_01"); // "plastic"
#include "kke/MaterialTuning.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <map>
#include <string>

namespace kke {

// The material an asset's name says it is (a MaterialLibrary id, "plastic"); "" when the name doesn't say. A named
// material wins over what things usually are: a "Barrier_Plastic" is plastic, a "Barricade_Concrete" concrete.
std::string guessPropMaterial(const std::string& assetName);

// A project's props and what they are made of.
class PropMaterials {
public:
    // The one scripts, breakables and the editor share.
    static PropMaterials& shared();

    // What `asset` is made of: the project's choice, else the guess from its name ("" unknown).
    std::string of(const std::string& asset) const;
    // The project's choice for `asset` ("" when it has none).
    std::string chosen(const std::string& asset) const;
    // Chooses what `asset` is made of; "" goes back to the guess.
    void set(const std::string& asset, const std::string& material);
    // Choices from data ({ "Pack/Asset": "plastic" }); false with `error` when it is not that.
    bool add(const nlohmann::json& choices, std::string* error = nullptr);
    // The choices as data, the format add() reads.
    nlohmann::json toJson() const;
    // Forgets every choice.
    void clear();
    // How every copy of `asset` differs from its material (tougher, hollow, ...): default when it doesn't.
    MaterialTuning tuning(const std::string& asset) const;
    // Sets it; a default tuning removes it. Saved with the choices ({ "Pack/Asset": { "material": "wood", "pierce": 2 } }).
    void setTuning(const std::string& asset, const MaterialTuning& tuning);

private:
    std::map<std::string, std::string> m_chosen;
    std::map<std::string, MaterialTuning> m_tuning;
};

} // namespace kke
