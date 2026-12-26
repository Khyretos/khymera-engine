# khy/Sidekick.h

Synty SIDEKICK characters: modular people and creatures (the Goblin Fighters, the Sidekick starter packs). A character is a list of parts, each its own skinned FBX on one shared skeleton (head, torso, arms, hands, legs, feet, ears, armour attachments...), plus one colour map. Synty's Unity tool writes that list as a small YAML file, `<Name>.sk`:

- `struct SidekickPart`: One part of a Sidekick character: its name, type and mesh.
- `struct SidekickCharacter`: A Sidekick character: its parts.
- `SidekickCharacter readSidekickCharacter(const std::string& skFile, const std::vector<std::string>& meshRoots = {})`: Reads a .sk file (YAML) and finds each part's FBX under `meshRoots` (searched recursively, by file name). No `meshRoots` = the pack's own `Resources/Meshes`, found by walking up from the .sk file. Throws std::runtime_error when the file can't be read or names no parts.
- `struct SidekickLoadOptions`: How to load one: which part types to leave out.
- `ModelData loadSidekickCharacter(const SidekickCharacter& character, const SidekickLoadOptions& options = {}, std::vector<std::string>* missing = nullptr)`: Loads and merges a character's parts into one skinned model: bones unified by name (the first part's skeleton, extended by any bone a later part adds), meshes appended with their joint indices remapped, every material given the colour map. Parts whose FBX is missing are skipped (listed in *missing). Throws when no part loads.
- `ModelData mergeSkinnedModels(const std::vector<ModelData>& models)`: Merges skinned models that share a skeleton by bone name (what loadSidekickCharacter does with the parts). Meshes whose materials match by name and texture are kept as separate mesh parts but share one material. Rest pose and inverse binds come from the first model that has each bone.
- `void joinMeshesByMaterial(ModelData& model)`: Joins mesh parts that share a material into one (fewer draws and one skinning loop per material). Vertices keep their order within a part.
