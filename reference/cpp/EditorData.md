# khy/EditorData.h

The editor's Game data panel (khy/GameData.h, docs/api/lua/data.yaml): any of a game's data/<name>.json files as Inspector rows (khy/EditorProps.h), edited in place. Plain logic, no ImGui: the Inspector draws the rows with its property grid (undo one step per drag, reset arrows), tests and text dumps read them.

- `class DataEditor`: One data file open in the panel.
- `bool open(GameData& store, const std::string& name, std::string* error = nullptr)`: Opens `name` from `store` (which must outlive this); false with `error` when it can't be read (it stays open, with no rows, and refresh() reads it once it can).
- `bool refresh()`: The file changed on disk since it was read (a text editor, the game's own data.save): read it again. True when it did.
- `const std::string& name() const`: The name open now ("" none).
- `std::vector<Prop> props(const std::string& under = std::string()) const`: The rows for the Inspector, in the file's order (objects A to Z, lists in order). `under`, a JSON pointer ("/town1"): only the values at it or inside it (the Terrain row's from = "data/land.json#/town1").
- `std::function<void(const std::filesystem::path& file)> beforeFirstWrite`: Called once before the first change to a file is written (the editor keeps the file's version for History).
- `std::string lastError() const`: The last write that failed, and why ("" none); cleared by the next good one.
- `static std::string schemaKey(const std::string& pointer)`: A JSON pointer with each list index as * ("/tools/2/price" -> "/tools/*/price"), as schema keys are written.
- `static const nlohmann::json* schemaFor(const nlohmann::json& schema, const std::string& pointer)`: A value's entry in a schema: the key schemaKey gives, else the most exact key whose * stand for any part, so "/vehicles/*/model" covers every named vehicle too; null for none.
