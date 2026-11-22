// Sound preview and the table view (docs/EDITOR.md "Sounds and tables"): double-clicking a sound in the Files list plays it and
// opens a small player (Play, Stop, length); double-clicking a .csv opens it as a table of cells you can edit, add rows and
// columns to, and save (kke/Csv.h).
#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/Csv.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/modules/AudioModule.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace kke {

namespace nf = ui::icons::nf;
namespace fs = std::filesystem;

struct MediaState {
    // sound
    std::string soundPath;
    uint32_t voice = 0;
    bool soundOpen = false;
    // table
    std::string tablePath;
    csv::Table table;
    char separator = ',';
    bool tableOpen = false, tableDirty = false;
    std::string tableNote;
    int editRow = -1, editCol = -1;
    std::string editText;
};

MediaState& EditorModule::media() const {
    if (!m_media) m_media = std::make_shared<MediaState>();
    return *m_media;
}

bool EditorModule::previewSound(const std::string& path, std::string* error) {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    m.soundPath = path;
    m.soundOpen = true;
    if (!audio) {
        if (error) *error = "this game has no audio module";
        return false;
    }
    if (m.voice) audio->mixer().stop(m.voice);
    VoiceDesc d;
    d.sound = audio->cachedSound(path);
    if (!d.sound) {
        if (error) *error = "can't decode " + path;
        m.voice = 0;
        return false;
    }
    d.spatial = false;
    d.category = SoundCategory::Ui;
    m.voice = audio->mixer().play(d);
    return true;
}

bool EditorModule::openTable(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "can't read " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    MediaState& m = media();
    m.tablePath = path;
    m.separator = fs::path(path).extension() == ".tsv" ? '\t' : csv::detectSeparator(ss.str());
    m.table = csv::parse(ss.str(), m.separator);
    m.tableOpen = true;
    m.tableDirty = false;
    m.tableNote.clear();
    m.editRow = m.editCol = -1;
    return true;
}

void EditorModule::mediaWindows() {
    MediaState& m = media();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    const float fs = ImGui::GetFontSize();
    if (m.soundOpen) {
        static const std::string title = ui::title(nf::SetiAudio, "Sound");
        ImGui::SetNextWindowSize(ImVec2(fs * 24.0f, fs * 6.0f), ImGuiCond_Appearing);
        if (ImGui::Begin(title.c_str(), &m.soundOpen, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
            ImGui::TextUnformatted(fs::path(m.soundPath).filename().string().c_str());
            const bool playing = audio && m.voice && audio->mixer().isPlaying(m.voice);
            if (audio && m.voice) ImGui::TextDisabled("%.2f s%s", audio->mixer().voiceLength(m.voice), playing ? ", playing" : "");
            if (ui::button(nf::CodDebugStart, "Play##sound", "Play it from the start.")) previewSound(m.soundPath);
            ImGui::SameLine();
            if (ui::button(nf::CodDebugStop, "Stop##sound", "Stop it.") && audio && m.voice) audio->mixer().stop(m.voice);
        }
        ImGui::End();
        if (!m.soundOpen && audio && m.voice) audio->mixer().stop(m.voice);
    }
    if (!m.tableOpen) return;
    static const std::string title = ui::title(nf::CodTable, "Table");
    ImGui::SetNextWindowSize(ImVec2(fs * 40.0f, fs * 24.0f), ImGuiCond_Appearing);
    if (ImGui::Begin((title + "###table").c_str(), &m.tableOpen, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextUnformatted(fs::path(m.tablePath).filename().string().c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%zu rows, %zu columns%s", m.table.size(), csv::columns(m.table), m.tableDirty ? ", not saved" : "");
        const size_t cols = std::max<size_t>(csv::columns(m.table), 1);
        if (ui::button(nf::CodSave, "Save##table", "Write the table back to the file.")) {
            std::ofstream out(m.tablePath, std::ios::binary | std::ios::trunc);
            out << csv::write(m.table, m.separator);
            m.tableDirty = !out.good();
            m.tableNote = out.good() ? "Saved " + m.tablePath : "Not saved: can't write " + m.tablePath;
            log::get(name())->info("{}", m.tableNote);
        }
        ImGui::SameLine();
        if (ui::button(nf::CodAdd, "Row##table", "Add an empty row at the end.")) {
            m.table.emplace_back(cols);
            m.tableDirty = true;
        }
        ImGui::SameLine();
        if (ui::button(nf::CodAdd, "Column##table", "Add an empty column at the end.")) {
            for (auto& r : m.table) r.resize(cols + 1);
            if (m.table.empty()) m.table.emplace_back(cols + 1);
            m.tableDirty = true;
        }
        if (!m.tableNote.empty()) ImGui::TextDisabled("%s", m.tableNote.c_str());
        if (ImGui::BeginTable("##cells", int(cols), ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) {
            ImGuiListClipper clip;
            clip.Begin(int(m.table.size()));
            while (clip.Step())
                for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                    ImGui::TableNextRow();
                    for (size_t c = 0; c < cols; ++c) {
                        ImGui::TableSetColumnIndex(int(c));
                        std::string& cell = m.table[size_t(r)].size() > c ? m.table[size_t(r)][c] : m.table[size_t(r)].emplace_back();
                        char buf[512];
                        std::snprintf(buf, sizeof buf, "%s", cell.c_str());
                        ImGui::PushID(r * 4096 + int(c));
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        if (r == 0) ImGui::PushStyleColor(ImGuiCol_Text, ui::colour(ui::Colour::Orange));
                        if (ImGui::InputText("##c", buf, sizeof buf)) {
                            cell = buf;
                            m.tableDirty = true;
                        }
                        if (r == 0) ImGui::PopStyleColor();
                        ImGui::PopID();
                    }
                }
            ImGui::EndTable();
        }
    }
    ImGui::End();
}

} // namespace kke
