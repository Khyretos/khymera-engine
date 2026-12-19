#pragma once
// C++ hot reload for game code (task 74b, docs/HOT_RELOAD.md): a game module built as a shared library is swapped for
// its new build while the game runs, keeping its state. Rebuild the library (`cmake --build build --target my_hot`)
// and the running game or editor picks it up within a second.
//
// In the library (khy_add_hot_module in CMake):
//   class Spinner : public khy::Module, public khy::HotReloadable {
//       const char* name() const override { return "Spinner"; }
//       void update(const khy::UpdateContext& c) override { m_angle += 90.0f * c.dt; }
//       nlohmann::json hotSave() const override { return { { "angle", m_angle } }; }
//       void hotLoad(const nlohmann::json& s) override { m_angle = s.value("angle", 0.0f); }
//       float m_angle = 0.0f;
//   };
//   KHY_HOT_MODULE(Spinner)
// In the game: app.addModule<khy::HotModuleHost>("hot/libspinner.so"), or run it with KHY_HOT_MODULES=hot/libspinner.so
// (a list split by ';' or ':'), which adds one host per library without touching main.cpp.
//
// Linux and macOS: the executable exports the engine's names (ENABLE_EXPORTS). Windows (MinGW, task 74c): the game
// exports the engine's own names from a list and the library imports them under a stand-in name that each copy swaps
// for the game's file name (khy/HotPe.h); the copy also names its own copied .pdb. Only functions the game itself already uses are there for the library to call: a call to an engine
// function nothing else in the game uses fails to load, and the log names the missing function.
#include "khy/Module.h"

#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// The version of the agreement between host and library; a library built against another one is refused.
inline constexpr int kHotModuleApi = 1;
// Gives `version` back. KHY_HOT_MODULE calls it so every hot library uses at least one engine function from the game:
// on Windows the linker keeps an import of the game's stand-in name only when something is used from it, and a module
// that only uses inline engine code (no engine function) had none, so the host refused it as "not built with
// khy_add_hot_module".
int hotModuleLinkToEngine(int version);

// A hot module that keeps its state across a reload: hotSave() is asked just before the old build goes, hotLoad() gets
// the answer right after the new build's init(). Without it, a reload starts the module fresh.
class HotReloadable {
public:
    virtual ~HotReloadable() = default;
    // What the module needs to go on where it was (plain values: the new build's classes may differ).
    virtual nlohmann::json hotSave() const = 0;
    // Takes back what hotSave() gave (fields the old build didn't have are missing: keep their defaults).
    virtual void hotLoad(const nlohmann::json& state) = 0;
};

#if defined(_WIN32)
#define KHY_HOT_EXPORT extern "C" __declspec(dllexport)
#else
#define KHY_HOT_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// Makes a library of Type (a khy::Module): the three functions the host looks for.
#define KHY_HOT_MODULE(Type)                                                       \
    /* The agreement version the library was built with. */                        \
    KHY_HOT_EXPORT int khy_hot_api() { return ::khy::hotModuleLinkToEngine(::khy::kHotModuleApi); } \
    /* Makes the module. */                                                        \
    KHY_HOT_EXPORT ::khy::Module* khy_hot_create() { return new Type(); }          \
    /* Destroys it, in the library that made it. */                                \
    KHY_HOT_EXPORT void khy_hot_destroy(::khy::Module* module) { delete module; }

// One hot library and the module it makes. Each load opens a fresh copy of the file (so the build can overwrite it,
// and the old code stays mapped until its module is gone), checks it, then swaps the modules over with their state.
// No Application needed: HotModuleHost puts it in a game, tests use it as it is.
class HotLibrary {
public:
    // The library at `file` (nothing is opened until load()).
    explicit HotLibrary(std::filesystem::path file);
    ~HotLibrary();
    HotLibrary(const HotLibrary&) = delete;
    HotLibrary& operator=(const HotLibrary&) = delete;

    // Loads the file, or the new build of it. The new library is opened and checked first: on any problem `error`
    // says what and the old module keeps running. Then the old module's state is saved (HotReloadable), `retire` runs
    // on it (Module::shutdown), it is destroyed, the new one made, `start` runs on it (init) and it gets the state.
    [[nodiscard]] bool load(std::string* error = nullptr, const std::function<void(Module&)>& retire = {}, const std::function<void(Module&)>& start = {});
    // True when the file on disk is newer than the build loaded and has stayed the same for `settle` (the linker is
    // done writing it). Checks the disk at most every 0.25 s.
    bool changed(std::chrono::milliseconds settle = std::chrono::milliseconds(300));
    // The module the library made, or null before a load worked.
    Module* module() const { return m_module; }
    // The library's path.
    const std::filesystem::path& file() const { return m_file; }
    // How many loads worked (1 after the first).
    int loads() const { return m_loads; }
    // How long the last load took, in milliseconds.
    double lastLoadMs() const { return m_lastMs; }

private:
    struct Handle;
    // Destroys the module through the library that made it.
    void destroyModule();
    std::filesystem::path m_file;
    std::shared_ptr<Handle> m_lib; // the open copy the module came from
    Module* m_module = nullptr;
    int m_loads = 0;
    double m_lastMs = 0.0;
    std::filesystem::file_time_type m_loadedTime{}, m_seenTime{};
    std::chrono::steady_clock::time_point m_seenAt{}, m_checkedAt{};
};

// A module that runs a hot library's module inside the game: every call the engine makes (update, render, input,
// UI ...) goes on to it, and when the library is rebuilt the new build takes over at the start of the next frame.
class HotModuleHost final : public Module {
public:
    // `file` is the library (a relative path is from the folder the game runs in); it is opened now, so
    // dependencies() can ask the module inside.
    explicit HotModuleHost(std::filesystem::path file, bool fromEnvironment = false);
    ~HotModuleHost() override;
    // The module's name in logs.
    const char* name() const override { return "HotModule"; }
    // The library's module, or null when it failed to load.
    Module* module() const { return m_lib.module(); }
    // Loads the build on disk now (the frame start does it by itself when the file changes).
    bool reload(std::string* error = nullptr);
    // How many loads worked (1 after the first).
    int reloads() const { return m_lib.loads(); }
    // Why the last load failed (empty when it worked).
    const std::string& lastError() const { return m_error; }
    // Added by the engine for KHY_HOT_MODULES, not by the game.
    [[nodiscard]] bool fromEnvironment() const { return m_fromEnvironment; }

    // The module inside's dependencies (none when it did not load).
    std::vector<ModuleDependency> dependencies() const override;
    // Whether the module inside draws on the GL tier (false when it did not load).
    bool drawsOnGlTier() const override;
    // What the module inside takes with it when it is left out on the GL tier ("" when it did not load).
    const char* glTierLoss() const override;
    // Starts the module inside.
    void init(Application& app) override;
    void afterInit(Application& app) override; // passed on to the module inside
    // Loads a new build when the file changed, then passes the frame start on.
    void frameStart(const UpdateContext& ctx) override;
    void frameEnd() override; // passed on to the module inside
    void fixedUpdate(const FixedUpdateContext& ctx) override; // passed on to the module inside
    // The module inside's state hash (0 when it did not load).
    uint64_t stateHash() const override;
    void update(const UpdateContext& ctx) override; // passed on to the module inside
    void onCompute(const ComputeContext& ctx) override; // passed on to the module inside
    void computeEveryFrame(const ComputeContext& ctx) override; // passed on to the module inside
    void onInput(const InputEvent& event) override; // passed on to the module inside
    void prepass(const PrepassContext& ctx) override; // passed on to the module inside
    void render(const RenderContext& ctx) override; // passed on to the module inside
    void renderTranslucent(const RenderContext& ctx) override; // passed on to the module inside
    void renderOverlay(const RenderContext& ctx) override; // passed on to the module inside
    void renderOverDisplay(const RenderContext& ctx) override; // passed on to the module inside
    void renderShadow(const ShadowRenderContext& ctx) override; // passed on to the module inside
    void renderUi() override; // passed on to the module inside
    // Whether the module inside draws player UI.
    bool playerUi() const override;
    void renderUiOverlay() override; // passed on to the module inside
    // Shuts the module inside down (when it was started).
    void shutdown() override;

private:
    HotLibrary m_lib;
    Application* m_app = nullptr;
    bool m_started = false; // init() ran on the module inside
    bool m_fromEnvironment = false;
    std::string m_error;
};

// The libraries KHY_HOT_MODULES names (split by ';', or ':' outside Windows), in order; empty when it is not set.
std::vector<std::string> hotModulesFromEnvironment();

} // namespace khy
