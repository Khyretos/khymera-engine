# khy/PropMaterials.h

What each prop is made of (docs/MATERIALS.md "Props"): a MaterialLibrary id for an asset, read from its name ("SM_Prop_CardboardBox_01" is cardboard, "SM_Prop_Pipe_Concrete_01" concrete), with a project's own choices over that (prop_materials.json; the editor's Inspector sets them).

- `std::string guessPropMaterial(const std::string& assetName)`: The material an asset's name says it is (a MaterialLibrary id, "plastic"); "" when the name doesn't say. A named material wins over what things usually are: a "Barrier_Plastic" is plastic, a "Barricade_Concrete" concrete.
- `class PropMaterials`: A project's props and what they are made of.
- `static PropMaterials& shared()`: The one scripts, breakables and the editor share.
- `std::string of(const std::string& asset) const`: What `asset` is made of: the project's choice, else the guess from its name ("" unknown).
- `std::string chosen(const std::string& asset) const`: The project's choice for `asset` ("" when it has none).
- `void set(const std::string& asset, const std::string& material)`: Chooses what `asset` is made of; "" goes back to the guess.
- `bool add(const nlohmann::json& choices, std::string* error = nullptr)`: Choices from data ({ "Pack/Asset": "plastic" }); false with `error` when it is not that.
- `nlohmann::json toJson() const`: The choices as data, the format add() reads.
- `void clear()`: Forgets every choice.
- `MaterialTuning tuning(const std::string& asset) const`: How every copy of `asset` differs from its material (tougher, hollow, ...): default when it doesn't.
- `void setTuning(const std::string& asset, const MaterialTuning& tuning)`: Sets it; a default tuning removes it. Saved with the choices ({ "Pack/Asset": { "material": "wood", "pierce": 2 } }).
