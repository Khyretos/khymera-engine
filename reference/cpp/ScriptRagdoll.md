# khy/ScriptRagdoll.h

Credit: original (no outside source): the Lua binding of khy::PoweredRagdoll (its credits are in khy/PoweredRagdoll.h) and of the ragdoll physics interface; plain glue, no technique of its own. ScriptRagdoll: powered ragdolls for Lua, ragdoll.* (task 196, khy/PoweredRagdoll.h).

- `struct RagdollJointTuning`: One joint's tuning as a person reads it (degrees from straight / the cone's middle), the file's "joints" entries. Negative = keep the builder's value.
- `struct RagdollTuning`: How a ragdoll is tuned: its settings and the joint strengths.
- `[[nodiscard]] bool parseRagdollTuning(const nlohmann::json& j, RagdollTuning& out, std::string* error = nullptr)`: Reads / writes a tuning file (JSON or YAML, assets/ragdoll/*.ragdoll.json).
- `void ragdollTuningToJson(const RagdollTuning& t, nlohmann::json& out)`: Writes a tuning as the file's JSON.
- `[[nodiscard]] bool loadRagdollTuning(const std::filesystem::path& file, RagdollTuning& out, std::string* error = nullptr)`: Reads a tuning file (JSON or YAML).
- `[[nodiscard]] bool saveRagdollTuning(const std::filesystem::path& file, const RagdollTuning& t, std::string* error = nullptr)`: Writes a tuning file.
- `void applyRagdollTuning(RagdollDesc& desc, const RagdollTuning& t)`: The tuning laid onto a built ragdoll (hinge ranges relative to each joint's straight).
- `RagdollTuning ragdollTuningOf(const RagdollDesc& desc, const PoweredRagdollSettings& settings)`: What a desc has now, as tuning (every joint, for the editor's table).
- `class ScriptRagdoll`: Powered ragdolls for Lua (ragdoll.*).
- `void bind(ScriptVM& vm, std::function<ModelModule*()> models, std::function<IRagdollPhysics*()> physics)`: Adds the ragdoll.* functions to a script.
- `void setFolders(std::vector<std::filesystem::path> folders)`: Folders tuning files are read from, first match wins.
- `void update(float dt)`: Every frame after the scripts' Think.
- `void release(const std::string& source)`: Drops the bodies a script (`source`) added, ending their ragdolls.
- `size_t count() const`: How many bodies scripts have added.
- `std::vector<uint32_t> instances() const`: For the editor's Ragdoll panel (EditorRagdollUi.cpp): the bodies, their tuning (changed in place; retune() puts the muscles on a physical body at once, the limits with its next ragdoll) and saving it as the game's file (<game>/ragdoll/<name>.ragdoll.json, read first from then on).
- `RagdollTuning* bodyTuning(uint32_t instance)`: A body's tuning, changed in place; null for an unknown instance.
- `std::string tuningName(uint32_t instance) const`: The tuning file name a body uses ("humanoid" by default; "" for an unknown instance).
- `std::string stateName(uint32_t instance) const`: The body's state as text ("animated" while it has no ragdoll; "" for an unknown instance).
- `RagdollDesc joints(uint32_t instance)`: The joints as the next fall builds them (the built ragdoll's while physical).
- `void retune(uint32_t instance)`: Puts the edited tuning's muscles and hit rules on a physical body at once; the limits wait for its next ragdoll.
- `[[nodiscard]] bool saveTuning(uint32_t instance, std::filesystem::path* written, std::string* error)`: Writes the body's tuning to the first folder (the game's); every body using that name takes it.
- `bool knockDown(uint32_t instance)`: The editor's tests (task 196b): knock the body down (limp now, it gets up by itself) or hit its chest from the front with `push` m/s (the hit rules decide: flinch, stagger or fall). False when the game has no ragdoll physics or the body no humanoid skeleton.
- `bool testHit(uint32_t instance, float push)`: See knockDown().
