// Import (task 66, docs/EDITOR.md "Import"): a model, texture or sound from anywhere on the computer, copied into the
// game's own assets/ folder with the files it needs (kke/AssetImport.h). The asset browser's Import button opens the
// system's file dialog; dropping files on the window works too. The Import window then lists each file with its new
// name and Replace, and Import copies them: the new models show in the asset browser at once, ready to drag in.
#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/AssetImport.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/Window.h"
#include "kke/modules/ScriptModule.h"

#include <SDL3/SDL_dialog.h>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>

namespace kke {

namespace nf = ui::icons::nf;
namespace fs = std::filesystem;

namespace {

// The file dialog answers on its own thread, maybe after the frame: the paths go into the editor's inbox.
void SDLCALL dialogDone(void* user, const char* const* files, int /*filter*/) {
    if (!files) return; // an error (SDL_GetError says) or no dialog on this system
    auto* editor = static_cast<EditorModule*>(user);
    for (const char* const* f = files; *f; ++f) editor->queueImport(*f);
}

constexpr SDL_DialogFileFilter kFilters[] = {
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
    return scripts ? scripts->gameFolder() : std::string();
}

void EditorModule::queueImport(const std::string& path) {
    std::lock_guard<std::mutex> lock(m_importMutex);
    m_importInbox.push_back(path);
}

bool EditorModule::importNow(const std::string& path, const std::string& name, bool overwrite, std::string* message) {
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
    char text[512];
    std::snprintf(text, sizeof text, "Imported %s as %s%s%s", fs::path(path).filename().string().c_str(), where.c_str(),
                  p.copies.size() > 1 ? (" with " + std::to_string(p.copies.size() - 1) + " file(s) it needs").c_str() : "", p.replaces ? " (replaced)" : "");
    if (message) *message = text;
    log::get(this->name())->info("{}", text);
    if (p.kind == assetimport::Kind::Model && scripts) {
        scripts->rescanCatalog(); // the asset browser lists it now
        m_assetPicked = "game/" + p.target.stem().string();
    }
    return true;
}

void EditorModule::importButton() {
    ImGui::BeginDisabled(importFolder().empty());
    if (ui::button(nf::CodCloudDownload, "Import",
                   "Copy a model, texture or sound from anywhere on this computer into the game's assets/ folder, with the files it needs "
                   "(an .obj's materials, a .gltf's buffers, the images). Or drop files on the window."))
        SDL_ShowOpenFileDialog(dialogDone, this, m_app->window().handle(), kFilters, int(std::size(kFilters)), nullptr, true);
    ImGui::EndDisabled();
}

void EditorModule::importWindow() {
    {
        std::lock_guard<std::mutex> lock(m_importMutex);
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
    const float fs = ImGui::GetFontSize();
    // Tall enough for the files (up to five, then it scrolls), set again whenever one comes or goes.
    const bool grew = m_importRows.size() != m_importRowsSized;
    m_importRowsSized = m_importRows.size();
    ImGui::SetNextWindowSize(ImVec2(fs * 40.0f, fs * (8.0f + 4.8f * float(std::min<size_t>(m_importRows.size(), 5)))), grew ? ImGuiCond_Always : ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    static const std::string title = ui::title(nf::CodCloudDownload, "Import");
    if (!ImGui::Begin(title.c_str(), &m_importOpen, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("Into %s/assets/ (models, textures, sounds): every copy of the game carries its own.", game.empty() ? "(no game folder)" : fs::path(game).filename().string().c_str());
    ImGui::PopTextWrapPos();
    ImGui::Separator();
    bool anyBlocked = false;
    for (size_t i = 0; i < m_importRows.size(); ++i) {
        ImportRow& r = m_importRows[i];
        ImGui::PushID(int(i));
        assetimport::Options o;
        o.name = r.name;
        o.overwrite = r.overwrite;
        const assetimport::Plan p = assetimport::plan(r.source, game, o);
        ui::icon(p.kind == assetimport::Kind::Model     ? nf::CodPackage
                 : p.kind == assetimport::Kind::Texture ? nf::CodFileMedia
                 : p.kind == assetimport::Kind::Sound   ? nf::CodUnmute
                                                        : nf::CodFile,
                 ui::colour(p.problem.empty() ? ui::Colour::Good : ui::Colour::Warn));
        ImGui::SameLine();
        ImGui::TextWrapped("%s  (%s)", r.source.c_str(), assetimport::kindName(p.kind));
        ImGui::SetNextItemWidth(fs * 14.0f);
        ImGui::InputText("Name", r.name, sizeof r.name);
        ui::explain("Name", "The file's name in the game, without its extension. Scripts load it by this name: models.load(\"game/<name>\").");
        ImGui::SameLine();
        ImGui::Checkbox("Replace", &r.overwrite);
        ui::explain("Replace", "Write over a file of this name already in the game. Off: a file that is there stops the import, so nothing is lost by accident.");
        ImGui::SameLine();
        if (ui::button(nf::CodClose, "Skip", "Leave this file out.")) {
            m_importRows.erase(m_importRows.begin() + std::ptrdiff_t(i));
            ImGui::PopID();
            break;
        }
        if (!p.problem.empty()) {
            anyBlocked = true;
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Warn)), "%s", p.problem.c_str());
        } else {
            std::error_code ec;
            ImGui::TextDisabled("-> %s%s", fs::relative(p.target, game, ec).generic_string().c_str(),
                                p.copies.size() > 1 ? ("  + " + std::to_string(p.copies.size() - 1) + " file(s) it needs").c_str() : "");
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (ui::button(nf::CodCheck, anyBlocked ? "Import the rest" : "Import", "Copy them into the game now. A file with a problem above stays in the list.")) {
        std::string last;
        for (size_t i = 0; i < m_importRows.size();) {
            const ImportRow& r = m_importRows[i];
            std::string msg;
            if (importNow(r.source, r.name, r.overwrite, &msg)) m_importRows.erase(m_importRows.begin() + std::ptrdiff_t(i));
            else ++i;
            last = msg;
        }
        m_status = last;
        m_statusUntil = float(ImGui::GetTime()) + 6.0f;
    }
    ImGui::SameLine();
    if (ui::button(nf::CodClose, "Cancel", "Import nothing.")) m_importRows.clear();
    ImGui::End();
    if (!m_importOpen) m_importRows.clear(); // closed with its x
    if (m_importRows.empty()) m_importRowsSized = 0;
}

} // namespace kke
