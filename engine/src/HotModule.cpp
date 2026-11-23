// C++ hot reload (kke/HotModule.h, task 74b): a game module in a shared library, swapped for its new build with its
// state. The library is opened from a fresh copy each time (the build may overwrite the file at any moment, and two
// loads of one path would hand back the old code), checked before anything is torn down, and only then swapped in.
// The idea (copy, load, swap, hand the state over) is the usual one of live-coding hosts such as cr.h (Danny Angelo
// Carminati Grein, MIT, github.com/fungos/cr) and Live++; this is our own code.
#include "kke/HotModule.h"

#include "kke/Application.h"
#include "kke/Log.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdlib>
#include <system_error>

#if defined(_WIN32)
#define KKE_HOT_SUPPORTED 0
#else
#define KKE_HOT_SUPPORTED 1
#include <dlfcn.h>
#include <unistd.h>
#endif

namespace kke {

namespace {

using ApiFn = int (*)();
using CreateFn = Module* (*)();
using DestroyFn = void (*)(Module*);

std::atomic<int> g_copies{ 0 };

} // namespace

// An open copy of the library: closed and its file deleted when the last module made from it is gone.
struct HotLibrary::Handle {
    void* lib = nullptr;
    std::filesystem::path copy;
    CreateFn create = nullptr;
    DestroyFn destroy = nullptr;
    ~Handle() {
#if KKE_HOT_SUPPORTED
        if (lib) dlclose(lib);
#endif
        std::error_code ec;
        if (!copy.empty()) std::filesystem::remove(copy, ec);
    }
};

HotLibrary::HotLibrary(std::filesystem::path file) : m_file(std::move(file)) {}

HotLibrary::~HotLibrary() { destroyModule(); }

void HotLibrary::destroyModule() {
    if (m_module && m_lib && m_lib->destroy) m_lib->destroy(m_module);
    m_module = nullptr;
    m_lib.reset();
}

bool HotLibrary::load(std::string* error, const std::function<void(Module&)>& retire, const std::function<void(Module&)>& start) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
#if !KKE_HOT_SUPPORTED
    (void)retire;
    (void)start;
    return fail("C++ hot reload is not on Windows yet (docs/HOT_RELOAD.md)");
#else
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(m_file, ec);
    if (ec) return fail(m_file.string() + ": " + ec.message());
    // A copy with its own name: the loader then really opens the new code, and the build can write the file again.
    auto handle = std::make_shared<Handle>();
    handle->copy = std::filesystem::temp_directory_path(ec) /
                   ("kke-hot-" + std::to_string(::getpid()) + "-" + std::to_string(g_copies++) + "-" + m_file.filename().string());
    std::filesystem::copy_file(m_file, handle->copy, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) return fail("can't copy " + m_file.string() + ": " + ec.message());
    handle->lib = dlopen(handle->copy.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle->lib) {
        const char* why = dlerror();
        return fail(m_file.string() + " did not load: " + (why ? why : "unknown") + " (an engine function the game never uses is not there to call)");
    }
    const auto api = reinterpret_cast<ApiFn>(dlsym(handle->lib, "kke_hot_api"));
    handle->create = reinterpret_cast<CreateFn>(dlsym(handle->lib, "kke_hot_create"));
    handle->destroy = reinterpret_cast<DestroyFn>(dlsym(handle->lib, "kke_hot_destroy"));
    if (!api || !handle->create || !handle->destroy) return fail(m_file.string() + " is not a hot module (no KKE_HOT_MODULE(...) in it)");
    if (api() != kHotModuleApi) return fail(m_file.string() + " was built for hot module version " + std::to_string(api()) + ", this engine has " + std::to_string(kHotModuleApi));
    Module* next = handle->create();
    if (!next) return fail(m_file.string() + " made no module");
    // The new build is good: hand over.
    nlohmann::json state;
    bool hasState = false;
    if (m_module) {
        if (const auto* keep = dynamic_cast<const HotReloadable*>(m_module)) {
            state = keep->hotSave();
            hasState = true;
        }
        if (retire) retire(*m_module);
        destroyModule();
    }
    m_lib = std::move(handle);
    m_module = next;
    if (start) start(*m_module);
    if (hasState)
        if (auto* keep = dynamic_cast<HotReloadable*>(m_module)) keep->hotLoad(state);
    m_loadedTime = m_seenTime = stamp;
    ++m_loads;
    m_lastMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return true;
#endif
}

bool HotLibrary::changed(std::chrono::milliseconds settle) {
    const auto now = std::chrono::steady_clock::now();
    if (now - m_checkedAt < std::chrono::milliseconds(250)) return false;
    m_checkedAt = now;
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(m_file, ec);
    if (ec || stamp == m_loadedTime) return false;
    if (stamp != m_seenTime) { // still being written, or just written: wait until it stays put
        m_seenTime = stamp;
        m_seenAt = now;
        return false;
    }
    return now - m_seenAt >= settle;
}

HotModuleHost::HotModuleHost(std::filesystem::path file, bool fromEnvironment) : m_lib(std::move(file)), m_fromEnvironment(fromEnvironment) {
    if (!m_lib.load(&m_error)) log::get("HotModule")->error("{}", m_error);
}

HotModuleHost::~HotModuleHost() = default;

bool HotModuleHost::reload(std::string* error) {
    if (m_app && m_started) m_app->gpu().waitIdle(); // the old build's GPU work is done before its code goes
    const bool wasStarted = m_started;
    std::string why;
    const bool ok = m_lib.load(
        &why, [](Module& old) { old.shutdown(); },
        [this, wasStarted](Module& fresh) {
            if (!m_app || !wasStarted) return;
            fresh.init(*m_app);
            fresh.afterInit(*m_app);
        });
    if (ok) {
        m_error.clear();
        m_started = m_app && wasStarted;
        log::get("HotModule")->info("reloaded {} in {:.1f} ms (load {})", m_lib.file().string(), m_lib.lastLoadMs(), m_lib.loads());
    } else {
        m_error = why;
        log::get("HotModule")->error("{} (the old build keeps running)", why);
    }
    if (error) *error = why;
    return ok;
}

std::vector<ModuleDependency> HotModuleHost::dependencies() const { return module() ? module()->dependencies() : std::vector<ModuleDependency>{}; }
bool HotModuleHost::drawsOnGlTier() const { return module() && module()->drawsOnGlTier(); }

void HotModuleHost::init(Application& app) {
    m_app = &app;
    if (Module* m = module()) {
        m->init(app);
        m_started = true;
    }
}

void HotModuleHost::afterInit(Application& app) {
    if (Module* m = module()) m->afterInit(app);
}

void HotModuleHost::frameStart(const UpdateContext& ctx) {
    if (m_lib.changed()) reload();
    if (Module* m = module()) m->frameStart(ctx);
}

void HotModuleHost::frameEnd() {
    if (Module* m = module()) m->frameEnd();
}
void HotModuleHost::fixedUpdate(const FixedUpdateContext& ctx) {
    if (Module* m = module()) m->fixedUpdate(ctx);
}
uint64_t HotModuleHost::stateHash() const { return module() ? module()->stateHash() : 0; }
void HotModuleHost::update(const UpdateContext& ctx) {
    if (Module* m = module()) m->update(ctx);
}
void HotModuleHost::onCompute(const ComputeContext& ctx) {
    if (Module* m = module()) m->onCompute(ctx);
}
void HotModuleHost::computeEveryFrame(const ComputeContext& ctx) {
    if (Module* m = module()) m->computeEveryFrame(ctx);
}
void HotModuleHost::onInput(const InputEvent& event) {
    if (Module* m = module()) m->onInput(event);
}
void HotModuleHost::prepass(const PrepassContext& ctx) {
    if (Module* m = module()) m->prepass(ctx);
}
void HotModuleHost::render(const RenderContext& ctx) {
    if (Module* m = module()) m->render(ctx);
}
void HotModuleHost::renderTranslucent(const RenderContext& ctx) {
    if (Module* m = module()) m->renderTranslucent(ctx);
}
void HotModuleHost::renderOverlay(const RenderContext& ctx) {
    if (Module* m = module()) m->renderOverlay(ctx);
}
void HotModuleHost::renderOverDisplay(const RenderContext& ctx) {
    if (Module* m = module()) m->renderOverDisplay(ctx);
}
void HotModuleHost::renderShadow(const ShadowRenderContext& ctx) {
    if (Module* m = module()) m->renderShadow(ctx);
}
void HotModuleHost::renderUi() {
    if (Module* m = module()) m->renderUi();
}
bool HotModuleHost::playerUi() const { return module() && module()->playerUi(); }
void HotModuleHost::renderUiOverlay() {
    if (Module* m = module()) m->renderUiOverlay();
}
void HotModuleHost::shutdown() {
    if (Module* m = module(); m && m_started) m->shutdown();
    m_started = false;
}

std::vector<std::string> hotModulesFromEnvironment() {
    std::vector<std::string> out;
    const char* list = std::getenv("KKE_HOT_MODULES");
    if (!list) return out;
    const std::string all = list;
#if defined(_WIN32)
    const std::string seps = ";";
#else
    const std::string seps = ";:";
#endif
    for (size_t a = 0, b; a < all.size(); a = b + 1) {
        b = all.find_first_of(seps, a);
        if (b == std::string::npos) b = all.size();
        if (b > a) out.push_back(all.substr(a, b - a));
    }
    return out;
}

} // namespace kke
