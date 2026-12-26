# khy/HotModule.h

C++ hot reload for game code (task 74b, docs/HOT_RELOAD.md): a game module built as a shared library is swapped for its new build while the game runs, keeping its state. Rebuild the library (`cmake --build build --target my_hot`) and the running game or editor picks it up within a second.

- `int hotModuleLinkToEngine(int version)`: Gives `version` back. KHY_HOT_MODULE calls it so every hot library uses at least one engine function from the game: on Windows the linker keeps an import of the game's stand-in name only when something is used from it, and a module that only uses inline engine code (no engine function) had none, so the host refused it as "not built with khy_add_hot_module".
- `class HotReloadable`: A hot module that keeps its state across a reload: hotSave() is asked just before the old build goes, hotLoad() gets the answer right after the new build's init(). Without it, a reload starts the module fresh.
- `virtual nlohmann::json hotSave() const = 0`: What the module needs to go on where it was (plain values: the new build's classes may differ).
- `virtual void hotLoad(const nlohmann::json& state) = 0`: Takes back what hotSave() gave (fields the old build didn't have are missing: keep their defaults).
- `\ KHY_HOT_EXPORT int khy_hot_api()`: The agreement version the library was built with.
- `\ \ KHY_HOT_EXPORT ::khy::Module* khy_hot_create()`: Makes the module.
- `\ \ KHY_HOT_EXPORT void khy_hot_destroy(::khy::Module* module)`: Destroys it, in the library that made it.
- `class HotLibrary`: One hot library and the module it makes. Each load opens a fresh copy of the file (so the build can overwrite it, and the old code stays mapped until its module is gone), checks it, then swaps the modules over with their state. No Application needed: HotModuleHost puts it in a game, tests use it as it is.
- `[[nodiscard]] bool load(std::string* error = nullptr, const std::function<void(Module&)>& retire = {}, const std::function<void(Module&)>& start = {})`: Loads the file, or the new build of it. The new library is opened and checked first: on any problem `error` says what and the old module keeps running. Then the old module's state is saved (HotReloadable), `retire` runs on it (Module::shutdown), it is destroyed, the new one made, `start` runs on it (init) and it gets the state.
- `bool changed(std::chrono::milliseconds settle = std::chrono::milliseconds(300))`: True when the file on disk is newer than the build loaded and has stayed the same for `settle` (the linker is done writing it). Checks the disk at most every 0.25 s.
- `Module* module() const`: The module the library made, or null before a load worked.
- `const std::filesystem::path& file() const`: The library's path.
- `int loads() const`: How many loads worked (1 after the first).
- `double lastLoadMs() const`: How long the last load took, in milliseconds.
- `class HotModuleHost final : public Module`: A module that runs a hot library's module inside the game: every call the engine makes (update, render, input, UI ...) goes on to it, and when the library is rebuilt the new build takes over at the start of the next frame.
- `Module* module() const`: The library's module, or null when it failed to load.
- `bool reload(std::string* error = nullptr)`: Loads the build on disk now (the frame start does it by itself when the file changes).
- `int reloads() const`: How many loads worked (1 after the first).
- `const std::string& lastError() const`: Why the last load failed (empty when it worked).
- `[[nodiscard]] bool fromEnvironment() const`: Added by the engine for KHY_HOT_MODULES, not by the game.
- `std::vector<std::string> hotModulesFromEnvironment()`: The libraries KHY_HOT_MODULES names (split by ';', or ':' outside Windows), in order; empty when it is not set.
