# khy/BreakableBake.h

Credit: original (written here for G331; no outside source: the file keeps the engine's own breakable state). BreakableBake: a baked wreck, breakables kept in a file as they lie and rebuilt from it (G331, Kees's KD house: the meteorite's aftermath was simulated at every start; now the editor's "Bake wreck" or Lua breakable.save writes it once and breakable.load puts it back, asleep, piece for piece).

- `struct BakedBreakable`: One breakable in a baked file: its physics as it lies (RigidBreakables::Snapshot) and how ScriptBreakables draws it.
- `std::string bakedBreakablesJson(const std::vector<BakedBreakable>& items, const std::string& name = {})`: The file's text. `name` is written into it (what the editor shows).
- `bool readBakedBreakables(const std::string& text, std::vector<BakedBreakable>& out, std::string* why = nullptr)`: Reads the file's text; false with `why` when it isn't one.
- `std::string bakeBase64(const void* data, size_t size)`: Bytes <-> base64 (RFC 4648, with padding): how the file keeps its long lists of numbers small.
- `bool bakeUnbase64(const std::string& text, std::vector<uint8_t>& out)`: false when it is not whole base64
- `size_t saveWreckFile(const ScriptBreakables& breakables, const std::vector<uint32_t>& ids, const std::string& file, std::string* why = nullptr)`: Writes the breakables `ids` (and their crumbs: ScriptBreakables::bake) as they lie into `file`, its folder made if need be. How many breakables were written; 0 with `why` when none could be.
- `std::vector<uint32_t> loadWreckFile(ScriptBreakables& breakables, const std::string& file, const glm::vec3* pos, const std::string& source, std::string* why = nullptr)`: Puts the wreck in `file` back for `source` (ScriptBreakables::unbake), asleep; with `pos` its first breakable goes there and the rest keep their places round it. The new ids in the file's order (empty with `why` when none came).
- `std::string wreckFilePath(const std::string& folder, const std::string& name)`: Where a name or path given to breakable.save / breakable.load lands: a bare name is <folder>/levels/<name>.json, a relative path is under `folder`, an absolute one stays as it is.
- `void bindBreakableBake(ScriptVM& vm, ScriptBreakables& breakables)`: Lua's breakable.save(ids, file) and breakable.load(file, pos) (docs/api/lua/breakable.yaml).
