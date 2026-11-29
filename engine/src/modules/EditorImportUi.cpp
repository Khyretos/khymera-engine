// Import (task 66, docs/EDITOR.md "Import"): any file from anywhere on the computer, copied into the game's own folder
// (khy/AssetImport.h: models, pictures, sounds, text, shaders, fonts, videos; a .zip unpacked; anything else kept as a
// file the engine does not read, never refused). The asset browser's Import button opens the
// system's file dialog; dropping files on the window works too. The Import window then lists each file with its new
// name and Replace, and Import copies them: the new models show in the asset browser at once, ready to drag in.
#include "khy/modules/EditorModule.h"
#include "khy/Video.h"

#include "khy/Application.h"
#include "khy/AssetImport.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Window.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <thread>
#include <cstdio>
#include <filesystem>
#include <string>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

namespace {

const std::vector<Window::FileFilter> kFilters = {
    { "All files", "*" },
    { "Models", "fbx;glb;gltf;obj;dae;3ds;ply;blend;usd;usdz;stl" },
    { "Pictures", "png;jpg;jpeg;tga;bmp;hdr;ktx2;dds;webp;gif;psd;pnm;ppm;pgm;pic;tif;tiff;exr;svg" },
    { "Sounds", "wav;ogg;mp3;flac;opus;aif;aiff" },
    { "Videos", "mp4;webm;mkv;mov;avi;ogv;m4v" },
    { "Text and code", "md;txt;lua;json;yaml;yml;cpp;h;hpp;c;py;gd;cs;js;ts;xml;csv;toml;ini;rml;rcss" },
    { "Zip archives", "zip" },
};

ui::Icon kindIcon(assetimport::Kind k) {
    switch (k) {
    case assetimport::Kind::Model: return tb::Package;
    case assetimport::Kind::Texture: return tb::Photo;
    case assetimport::Kind::Sound: return tb::Volume;
    case assetimport::Kind::Video: return tb::Movie;
    case assetimport::Kind::Text: return tb::FileText;
    case assetimport::Kind::Shader: return tb::FileCode;
    case assetimport::Kind::Material: return tb::Palette;
    case assetimport::Kind::Font: return tb::Typography;
    case assetimport::Kind::Archive: return tb::FileZip;
    case assetimport::Kind::Other: break;
    }
    return tb::File;
}

// A zip unpacking, or a video FFmpeg is making into AV1 WebM, on its own thread (a big one takes minutes; the editor
// keeps drawing and the status bar counts).
struct UnzipJob {
    std::thread thread;
    std::atomic<uint64_t> done{ 0 }, total{ 0 }; // bytes of a zip; milliseconds of a video
    std::atomic<bool> finished{ false };
    bool ok = false;
    bool video = false;
    std::string why, name, folder, source;
};
std::shared_ptr<UnzipJob> g_unzip; // the thread holds it too, so quitting mid-unzip frees nothing it still uses
struct UnzipAtExit { // quitting while a zip unpacks: let the thread go (the process ends it), never std::terminate
    ~UnzipAtExit() {
        if (g_unzip && g_unzip->thread.joinable()) g_unzip->thread.detach();
    }
} g_unzipAtExit;
std::vector<std::pair<assetimport::Plan, std::string>> g_unzipQueue; // waiting their turn: the plan and the zip's name

} // namespace

std::string EditorModule::importFolder() {
    // Opened as a project (the Projects page, ./khy open): its folder, as Files shows; else the game's scripts' folder.
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) return project;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->projectFolder() : std::string();
}

void EditorModule::queueImport(const std::string& path, bool dropped, glm::vec2 at) {
    if (path.empty()) return; // a cancelled file window: nothing to import, no window
    std::lock_guard<std::mutex> lock(m_importMutex);
    if (!dropped) {
        m_importInbox.push_back(path);
        return;
    }
    m_dropInbox.push_back(path);
    m_dropAt.push_back(at);
}

bool EditorModule::importNow(const std::string& path, const std::string& name, bool overwrite, std::string* message, std::string* whereOut,
                             bool* model) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string game = importFolder();
    assetimport::Options o;
    o.name = name;
    o.overwrite = overwrite;
    const assetimport::Plan p = assetimport::plan(path, game, o);
    std::string why;
    if (p.kind == assetimport::Kind::Archive && p.problem.empty()) {
        // Unpacked on a thread of its own, one at a time (importWindow starts the next and says when each is done).
        g_unzipQueue.emplace_back(p, fs::path(path).filename().string());
        std::error_code zec;
        if (message) *message = "Unpacking " + fs::path(path).filename().string() + " into " + fs::relative(p.target, game, zec).generic_string() + " (" + p.note + ")";
        if (whereOut) whereOut->clear();
        return true;
    }
    if (!assetimport::run(p, &why)) {
        if (message) *message = fs::path(path).filename().string() + ": " + why;
        log::get(this->name())->warn("import: {}: {}", path, why);
        return false;
    }
    std::error_code ec;
    const std::string where = fs::relative(p.target, game, ec).generic_string();
    // Its id at once (task 234): the registry gives every new file in the project its .meta beside it.
    std::string idText;
    if (scripts) {
        AssetRegistry& ids = scripts->assetIds();
        ids.scan(game, true);
        if (const AssetRecord* rec = ids.findPath(where)) idText = ", id " + rec->id.str().substr(0, 8);
    }
    char text[512];
    std::snprintf(text, sizeof text, "Imported %s as %s%s%s%s%s%s", fs::path(path).filename().string().c_str(), where.c_str(),
                  p.copies.size() > 1 ? (" with " + std::to_string(p.copies.size() - 1) + " file(s) it needs").c_str() : "", p.replaces ? " (replaced)" : "",
                  idText.c_str(), p.note.empty() ? "" : ": ", p.note.c_str());
    if (message) *message = text;
    if (whereOut) *whereOut = where;
    if (model) *model = p.kind == assetimport::Kind::Model && assetimport::engineReads(path);
    ++m_projectFilesSerial;
    log::get(this->name())->info("{}", text);
    if (p.kind == assetimport::Kind::Model && assetimport::engineReads(path) && scripts) {
        scripts->rescanCatalog(); // the asset browser lists it now
        m_assetPicked = "game/" + p.target.stem().string();
    }
    return true;
}

bool EditorModule::encodeVideo(const std::string& path, std::string* message) {
    // Only when asked (the Inspector's Encode to AV1; Kees 2026-11-26: nothing is re-encoded on its own). A copy beside
    // the original, which stays as it is.
    const fs::path src(path);
    fs::path out = src.parent_path() / (src.stem().string() + ".webm");
    std::error_code ec;
    if (fs::equivalent(out, src, ec) || fs::exists(out, ec)) out = src.parent_path() / (src.stem().string() + "-av1.webm");
    for (int n = 2; fs::exists(out, ec); ++n) out = src.parent_path() / (src.stem().string() + "-av1-" + std::to_string(n) + ".webm");
    if (video::ffmpegProgram().empty()) {
        if (message) *message = "Encoding needs FFmpeg: put ffmpeg in the editor's tools/ffmpeg folder or on PATH (or name it in KHY_FFMPEG)";
        return false;
    }
    assetimport::Plan p;
    p.source = src;
    p.kind = assetimport::Kind::Video;
    p.webm = out;
    p.target = out;
    g_unzipQueue.emplace_back(p, src.filename().string());
    if (message) *message = "Encoding " + src.filename().string() + " to " + out.filename().string() + " (AV1, which the game plays)";
    return true;
}

float EditorModule::encodeProgress(const std::string& path) const {
    if (g_unzip && g_unzip->video && g_unzip->source == path)
        return g_unzip->total > 0 ? std::min(1.0f, float(double(g_unzip->done) / double(g_unzip->total))) : 0.0f;
    for (const auto& [plan, name] : g_unzipQueue)
        if (!plan.webm.empty() && plan.source.string() == path) return 0.0f; // waiting its turn
    return -1.0f;
}

void EditorModule::importButton() {
    gui::beginDisabled(importFolder().empty());
    if (ui::button(tb::Download, "Import",
                   "Copy any file from this computer into the game's folder: models with the files they need (an .obj's materials, a .gltf's "
                   "buffers, the images), pictures, sounds, videos, text and code, shaders, fonts. A .zip is unpacked. A file the engine doesn't "
                   "read is still copied and marked so. The game keeps working if the original moves. Or drop files on the window."))
        m_app->window().openFileDialog(kFilters, true, [this](const std::vector<std::string>& files) { // answers on another thread: the inbox is locked
            for (const std::string& f : files) queueImport(f);
        });
    gui::endDisabled();
}

void EditorModule::importWindow() {
    // The zip being unpacked: the status bar counts; when it is done the Project panel shows its folder.
    if (g_unzip && g_unzip->finished) {
        g_unzip->thread.join();
        ++m_projectFilesSerial;
        if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) {
            scripts->assetIds().scan(importFolder(), true);
            scripts->rescanCatalog();
        }
        if (g_unzip->video)
            m_status = g_unzip->ok ? "Encoded " + g_unzip->name + " to " + g_unzip->folder + ", an AV1 WebM video the game plays"
                                   : "Encoding " + g_unzip->name + " stopped: " + g_unzip->why;
        else
            m_status = g_unzip->ok ? "Unpacked " + g_unzip->name + " into " + g_unzip->folder + " (the Project panel shows it)"
                                   : "Unpacking " + g_unzip->name + " stopped: " + g_unzip->why;
        m_statusUntil = float(gui::time()) + 10.0f;
        log::get(name())->info("{}", m_status);
        if (g_unzip->ok) revealFile((fs::path(importFolder()) / g_unzip->folder).string());
        g_unzip.reset();
    }
    if (!g_unzip && !g_unzipQueue.empty()) {
        auto [plan, zipName] = g_unzipQueue.front();
        g_unzipQueue.erase(g_unzipQueue.begin());
        g_unzip = std::make_shared<UnzipJob>();
        g_unzip->name = zipName;
        g_unzip->video = !plan.webm.empty();
        g_unzip->source = plan.source.string();
        std::error_code ec;
        g_unzip->folder = fs::relative(plan.target, importFolder(), ec).generic_string();
        g_unzip->total = plan.zipBytes;
        std::shared_ptr<UnzipJob> job = g_unzip;
        job->thread = std::thread([job, plan] {
            job->ok = assetimport::run(plan, &job->why, [j = job.get()](uint64_t done, uint64_t total) {
                j->done = done;
                j->total = total;
                return true;
            });
            job->finished = true;
        });
    }
    if (g_unzip && g_unzip->video) {
        const double total = double(g_unzip->total) / 1000.0, done = double(g_unzip->done) / 1000.0;
        char text[256];
        std::snprintf(text, sizeof text, "Encoding %s to %s with FFmpeg: %.0f%% (%.1f of %.1f s)%s", g_unzip->name.c_str(), g_unzip->folder.c_str(),
                      total > 0.0 ? 100.0 * done / total : 0.0, done, total,
                      g_unzipQueue.empty() ? "" : (", " + std::to_string(g_unzipQueue.size()) + " more waiting").c_str());
        m_status = text;
        m_statusUntil = float(gui::time()) + 1.0f;
    } else if (g_unzip) {
        const double total = double(std::max<uint64_t>(g_unzip->total, 1));
        char text[256];
        std::snprintf(text, sizeof text, "Unpacking %s into %s: %.0f%% (%.1f of %.1f MB)%s", g_unzip->name.c_str(), g_unzip->folder.c_str(),
                      100.0 * double(g_unzip->done) / total, double(g_unzip->done) / 1048576.0, total / 1048576.0,
                      g_unzipQueue.empty() ? "" : (", " + std::to_string(g_unzipQueue.size()) + " more waiting").c_str());
        m_status = text;
        m_statusUntil = float(gui::time()) + 1.0f;
    }
    {
        std::lock_guard<std::mutex> lock(m_importMutex);
        // Dropped from the file manager: copied into assets/ now, with its id, and the status bar says where (Kees
        // 2026-11-25: drop a file, it is in the project). Only one with a problem (its name taken, a kind the engine
        // can't read) waits in the Import window, where it can be renamed or replaced.
        if (!m_dropInbox.empty()) {
            int done = 0;
            std::string last;
            for (size_t i = 0; i < m_dropInbox.size(); ++i) {
                const std::string& path = m_dropInbox[i];
                const glm::vec2 at = i < m_dropAt.size() ? m_dropAt[i] : glm::vec2(-1.0f);
                std::string msg, where;
                bool model = false;
                if (importNow(path, fs::path(path).stem().string(), false, &msg, &where, &model)) {
                    ++done;
                    last = msg;
                    // Seen at once (Kees 2026-11-25: drop a file, it is in the project): the Project panel opens to it and the
                    // Inspector shows it. A model let go over the scene view lands there, as one dragged from the Project panel.
                    if (!where.empty()) revealFile((fs::path(importFolder()) / where).string());
                    glm::vec3 spot;
                    if (model && at.x >= 0.0f && groundUnder(m_overlayRect, at, spot) && placeAsset(where, spot))
                        last += ", and placed it where you let go";
                } else {
                    m_importInbox.push_back(path);
                }
            }
            m_dropInbox.clear();
            m_dropAt.clear();
            if (done) {
                m_status = done > 1 ? "Imported " + std::to_string(done) + " files into assets/ (the Project panel shows them). Last: " + last : last;
                m_statusUntil = float(gui::time()) + 8.0f;
            }
        }
        for (const std::string& path : m_importInbox) {
            ImportRow row;
            row.source = path;
            std::snprintf(row.name, sizeof row.name, "%s", fs::path(path).stem().string().c_str());
            m_importRows.push_back(row);
            m_importOpen = true;
        }
        m_importInbox.clear();
    }
    if (!m_importOpen) return;
    if (m_importRows.empty()) {
        m_importOpen = false;
        return;
    }
    const std::string game = importFolder();
    const float fs = gui::fontSize();
    // Tall enough for the files (up to five, then it scrolls), set again whenever one comes or goes.
    const bool grew = m_importRows.size() != m_importRowsSized;
    m_importRowsSized = m_importRows.size();
    gui::setNextWindowSize(glm::vec2(fs * 40.0f, fs * (8.0f + 4.8f * float(std::min<size_t>(m_importRows.size(), 5)))), grew ? gui::Cond::Always : gui::Cond::Appearing);
    gui::setNextWindowPos(gui::mainViewport()->center(), gui::Cond::Appearing, glm::vec2(0.5f, 0.5f));
    static const std::string title = ui::title(tb::Download, "Import");
    if (!gui::begin(title.c_str(), &m_importOpen, gui::WindowFlags::NoDocking | gui::WindowFlags::NoCollapse)) {
        gui::end();
        return;
    }
    gui::pushTextWrapPos(0.0f);
    gui::textDisabled("Into %s/ (assets/, docs/, scripts/, src/: each kind where the project keeps it): every copy of the game carries its own. "
                      "Every file can come in; one the engine doesn't read is copied and marked so.", game.empty() ? "(no game folder)" : fs::path(game).filename().string().c_str());
    gui::popTextWrapPos();
    gui::separator();
    bool anyBlocked = false;
    for (size_t i = 0; i < m_importRows.size(); ++i) {
        ImportRow& r = m_importRows[i];
        gui::pushId(int(i));
        assetimport::Options o;
        o.name = r.name;
        o.overwrite = r.overwrite;
        const assetimport::Plan p = assetimport::plan(r.source, game, o);
        const bool reads = assetimport::engineReads(r.source);
        ui::icon(kindIcon(p.kind), ui::colour(!p.problem.empty() ? ui::Colour::Warn : reads ? ui::Colour::Good : ui::Colour::Slate));
        gui::sameLine();
        gui::textWrapped("%s  (%s%s)", r.source.c_str(), assetimport::kindName(p.kind), reads || p.kind == assetimport::Kind::Text ? "" : ", not read by the engine");
        ui::fieldLabel("Name");
        gui::setNextItemWidth(fs * 14.0f);
        gui::inputText("##Name", r.name, sizeof r.name);
        ui::explain("Name", "The file's name in the game, without its extension. Scripts load it by this name: models.load(\"game/<name>\").");
        gui::sameLine();
        gui::checkbox("Replace", &r.overwrite);
        ui::explain("Replace", "Write over a file of this name already in the game. Off: a file that is there stops the import, so nothing is lost by accident.");
        gui::sameLine();
        if (ui::button(tb::X, "Skip", "Leave this file out.")) {
            m_importRows.erase(m_importRows.begin() + std::ptrdiff_t(i));
            gui::popId();
            break;
        }
        if (!p.problem.empty()) {
            anyBlocked = true;
            ui::message(ui::Colour::Warn, p.problem.c_str());
        } else {
            std::error_code ec;
            gui::textDisabled("-> %s%s", fs::relative(p.target, game, ec).generic_string().c_str(),
                                p.copies.size() > 1 ? ("  + " + std::to_string(p.copies.size() - 1) + " file(s) it needs").c_str() : "");
            if (!p.note.empty()) ui::message(reads || p.kind == assetimport::Kind::Text ? ui::Colour::Info : ui::Colour::Slate, p.note.c_str());
        }
        gui::separator();
        gui::popId();
    }
    if (ui::button(tb::Check, anyBlocked ? "Import the rest" : "Import", "Copy them into the game now. A file with a problem above stays in the list.")) {
        std::string last;
        int done = 0;
        for (size_t i = 0; i < m_importRows.size();) {
            const ImportRow& r = m_importRows[i];
            std::string msg;
            if (importNow(r.source, r.name, r.overwrite, &msg)) {
                m_importRows.erase(m_importRows.begin() + std::ptrdiff_t(i));
                ++done;
            } else {
                ++i;
            }
            last = msg;
        }
        m_status = done > 1 ? "Imported " + std::to_string(done) + " files into assets/ (the Project panel shows them). Last: " + last : last;
        m_statusUntil = float(gui::time()) + 6.0f;
    }
    gui::sameLine();
    if (ui::button(tb::X, "Cancel", "Import nothing.")) m_importRows.clear();
    gui::end();
    if (!m_importOpen) m_importRows.clear(); // closed with its x
    if (m_importRows.empty()) m_importRowsSized = 0;
}

} // namespace khy

namespace khy {

void EditorModule::revealFile(const std::string& path) {
    fs::path dir = fs::path(path).parent_path();
    const fs::path root = fileProjectRoot();
    for (int guard = 0; guard < 16 && !dir.empty() && dir != root && dir != dir.parent_path(); ++guard, dir = dir.parent_path())
        m_openFileFolders.insert(dir.string());
    m_fileSelected = path;
    m_fileFolder = fs::path(path).parent_path().string();
    m_fileScrollDir = 1; // brought into view
    inspectFile(path);
}

} // namespace khy
