// C++ hot reload (khy/HotModule.h, task 74b): a game module in a shared library, swapped for its new build with its
// state. The library is opened from a fresh copy each time (the build may overwrite the file at any moment, and two
// loads of one path would hand back the old code), checked before anything is torn down, and only then swapped in.
// The idea (copy, load, swap, hand the state over) is the usual one of live-coding hosts such as cr.h (Danny Angelo
// Carminati Grein, MIT, github.com/fungos/cr) and Live++; this is our own code.
#include "khy/HotModule.h"

#include "khy/Application.h"
#include "khy/HotPe.h"
#include "khy/Log.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#endif

namespace khy {

int hotModuleLinkToEngine(int version) { return version; }

namespace {

using ApiFn = int (*)();
using CreateFn = Module* (*)();
using DestroyFn = void (*)(Module*);

std::atomic<int> g_copies{ 0 };

unsigned long processId() {
#if defined(_WIN32)
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(::getpid());
#endif
}

#if defined(_WIN32)
std::string lastWindowsError() {
    char text[512] = {};
    const DWORD code = GetLastError();
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, text, sizeof(text), nullptr);
    std::string out = text;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    return out + " (error " + std::to_string(code) + ")";
}

// The copy Windows loads: the program's real name in place of the stand-in import, and the .pdb name pointing at
// the copied .pdb (khy/HotPe.h). The original .dll and .pdb stay free for the linker.
bool writeWindowsCopy(const std::filesystem::path& from, const std::filesystem::path& to, std::filesystem::path& pdbCopy, std::string& why) {
    std::ifstream in(from, std::ios::binary);
    std::vector<uint8_t> image((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (image.empty()) return why = "can't read " + from.string(), false;
    wchar_t program[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, program, MAX_PATH);
    const std::string host = std::filesystem::path(program).filename().string();
    std::error_code ec;
    std::string pdbName;
    const auto pdb = std::filesystem::path(from).replace_extension(".pdb");
    if (std::filesystem::exists(pdb, ec)) {
        pdbCopy = std::filesystem::path(to).replace_extension(".pdb");
        std::filesystem::copy_file(pdb, pdbCopy, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) pdbCopy.clear();
        else pdbName = pdbCopy.string();
    }
    HotPeFix fix;
    if (!fixHotModuleCopy(image, host, pdbName, &fix, &why)) {
        // A long temp path may not fit where the linker wrote a short one: the bare file name is found next to the copy.
        if (pdbName.empty() || !fixHotModuleCopy(image, host, pdbCopy.filename().string(), &fix, &why)) return false;
    }
    if (!fix.hostImport) return why = from.string() + " does not import the engine from the game (build it with khy_add_hot_module)", false;
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(image.data()), std::streamsize(image.size()));
    if (!out) return why = "can't write " + to.string(), false;
    return true;
}
#endif

// When the library file was last written, for "is there a new build". Windows asks the file system for its 100 ns
// time: MinGW's std::filesystem::last_write_time has whole seconds there, so a build copied over another one made in the
// same second (both banner builds come out of one ninja run) looked unchanged and was never reloaded (Windows PC, b19).
std::filesystem::file_time_type fileStamp(const std::filesystem::path& file, std::error_code& ec) {
#if defined(_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &data)) {
        ec = std::error_code(int(GetLastError()), std::system_category());
        return {};
    }
    ec.clear();
    const uint64_t ticks = (uint64_t(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
    const uint64_t since1970 = ticks > 116444736000000000ull ? ticks - 116444736000000000ull : 0; // 100 ns steps from 1601
    return std::filesystem::file_time_type(
        std::chrono::duration_cast<std::filesystem::file_time_type::duration>(std::chrono::duration<int64_t, std::ratio<1, 10000000>>(int64_t(since1970))));
#else
    return std::filesystem::last_write_time(file, ec);
#endif
}

void* openLibrary(const std::filesystem::path& file, std::string& why) {
#if defined(_WIN32)
    HMODULE lib = LoadLibraryW(file.c_str());
    if (!lib) why = lastWindowsError();
    return reinterpret_cast<void*>(lib);
#else
    void* lib = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        const char* text = dlerror();
        why = text ? text : "unknown";
    }
    return lib;
#endif
}

void* findSymbol(void* lib, const char* name) {
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(lib), name));
#else
    return dlsym(lib, name);
#endif
}

} // namespace

// An open copy of the library: closed and its file deleted when the last module made from it is gone.
struct HotLibrary::Handle {
    void* lib = nullptr;
    std::filesystem::path copy;
    std::filesystem::path pdbCopy; // Windows: the copied .pdb the copy's debug record names
    CreateFn create = nullptr;
    DestroyFn destroy = nullptr;
    ~Handle() {
#if defined(_WIN32)
        if (lib) FreeLibrary(reinterpret_cast<HMODULE>(lib));
#else
        if (lib) dlclose(lib);
#endif
        std::error_code ec;
        if (!copy.empty()) std::filesystem::remove(copy, ec);
        if (!pdbCopy.empty()) std::filesystem::remove(pdbCopy, ec);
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
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    const auto stamp = fileStamp(m_file, ec);
    if (ec) return fail(m_file.string() + ": " + ec.message());
    // A copy with its own name: the loader then really opens the new code, and the build can write the file again.
    auto handle = std::make_shared<Handle>();
    handle->copy = std::filesystem::temp_directory_path(ec) /
                   ("khy-hot-" + std::to_string(processId()) + "-" + std::to_string(g_copies++) + "-" + m_file.filename().string());
#if defined(_WIN32)
    std::string why;
    if (!writeWindowsCopy(m_file, handle->copy, handle->pdbCopy, why)) return fail(m_file.string() + " did not load: " + why);
#else
    std::filesystem::copy_file(m_file, handle->copy, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) return fail("can't copy " + m_file.string() + ": " + ec.message());
    std::string why;
#endif
    handle->lib = openLibrary(handle->copy, why);
    if (!handle->lib) return fail(m_file.string() + " did not load: " + why + " (an engine function the game never uses is not there to call)");
    const auto api = reinterpret_cast<ApiFn>(findSymbol(handle->lib, "khy_hot_api"));
    handle->create = reinterpret_cast<CreateFn>(findSymbol(handle->lib, "khy_hot_create"));
    handle->destroy = reinterpret_cast<DestroyFn>(findSymbol(handle->lib, "khy_hot_destroy"));
    if (!api || !handle->create || !handle->destroy) return fail(m_file.string() + " is not a hot module (no KHY_HOT_MODULE(...) in it)");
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
}

bool HotLibrary::changed(std::chrono::milliseconds settle) {
    const auto now = std::chrono::steady_clock::now();
    if (now - m_checkedAt < std::chrono::milliseconds(250)) return false;
    m_checkedAt = now;
    std::error_code ec;
    const auto stamp = fileStamp(m_file, ec);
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
const char* HotModuleHost::glTierLoss() const { return module() ? module()->glTierLoss() : ""; }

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
    const char* list = std::getenv("KHY_HOT_MODULES");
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

} // namespace khy
