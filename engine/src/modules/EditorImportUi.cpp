// Import (task 66, docs/EDITOR.md "Import"): a model, texture or sound from anywhere on the computer, copied into the
// game's own assets/ folder with the files it needs (kke/AssetImport.h). The asset browser's Import button opens the
// system's file dialog; dropping files on the window works too. The Import window then lists each file with its new
// name and Replace, and Import copies them: the new models show in the asset browser at once, ready to drag in.
#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/AssetImport.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/Window.h"
#include "kke/modules/ScriptModule.h"

#include "kke/Gui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>

namespace kke {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

namespace {

const std::vector<Window::FileFilter> kFilters = {
    { "Models, textures, sounds", "fbx;glb;gltf;obj;dae;3ds;ply;png;jpg;jpeg;tga;bmp;hdr;ktx2;dds;wav;ogg;mp3;flac" },
    { "Models", "fbx;glb;gltf;obj;dae;3ds;ply" },
    { "Textures", "png;jpg;jpeg;tga;bmp;hdr;ktx2;dds" },
    { "Sounds", "wav;ogg;mp3;flac" },
};

} // namespace

std::string EditorModule::importFolder() {
    // Opened as a project (the Projects page, ./kke open): its folder, as Files shows; else the game's scripts' folder.
    if (const char* project = dev::env("KKE_PROJECT_DIR"); project && *project) return project;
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
    std::snprintf(text, sizeof text, "Imported %s as %s%s%s%s", fs::path(path).filename().string().c_str(), where.c_str(),
                  p.copies.size() > 1 ? (" with " + std::to_string(p.copies.size() - 1) + " file(s) it needs").c_str() : "", p.replaces ? " (replaced)" : "",
                  idText.c_str());
    if (message) *message = text;
    if (whereOut) *whereOut = where;
    if (model) *model = p.kind == assetimport::Kind::Model;
    ++m_projectFilesSerial;
    log::get(this->name())->info("{}", text);
    if (p.kind == assetimport::Kind::Model && scripts) {
        scripts->rescanCatalog(); // the asset browser lists it now
        m_assetPicked = "game/" + p.target.stem().string();
    }
    return true;
}

void EditorModule::importButton() {
    gui::beginDisabled(importFolder().empty());
    if (ui::button(tb::Download, "Import",
                   "Copy a model, texture or sound from anywhere on this computer into the game's assets/ folder, with the files it needs "
                   "(an .obj's materials, a .gltf's buffers, the images), so the game keeps working if the original file moves. Or drop files on the window."))
        m_app->window().openFileDialog(kFilters, true, [this](const std::vector<std::string>& files) { // answers on another thread: the inbox is locked
            for (const std::string& f : files) queueImport(f);
        });
    gui::endDisabled();
}

void EditorModule::importWindow() {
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
                    revealFile((fs::path(importFolder()) / where).string());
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
    gui::textDisabled("Into %s/assets/ (models, textures, sounds): every copy of the game carries its own.", game.empty() ? "(no game folder)" : fs::path(game).filename().string().c_str());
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
        ui::icon(p.kind == assetimport::Kind::Model     ? tb::Package
                 : p.kind == assetimport::Kind::Texture ? tb::Photo
                 : p.kind == assetimport::Kind::Sound   ? tb::Volume
                                                        : tb::File,
                 ui::colour(p.problem.empty() ? ui::Colour::Good : ui::Colour::Warn));
        gui::sameLine();
        gui::textWrapped("%s  (%s)", r.source.c_str(), assetimport::kindName(p.kind));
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

} // namespace kke

namespace kke {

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

} // namespace kke
