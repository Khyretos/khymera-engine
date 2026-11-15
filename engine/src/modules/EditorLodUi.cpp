// The LOD panel (task 125, docs/EDITOR.md "Levels of detail"): how the
// engine's automatic levels of detail (docs/LOD.md) treat the scene right now.
// The switches that shape them (on/off, bias, cross-fade, impostors), changed
// live; what they saved last frame; how many models sit at each level; the
// picked model's level; and, in the scene view, each model's level written
// over it in its colour, so a far wall that drops too soon is plain to see.
//
// Editor side only: everything here goes through ModelModule's public LOD
// calls (setAutoLod, setLodBias, setLodFade, setImpostors, lodOf,
// lodInstancesLastFrame, lodTrianglesSavedLastFrame, lodFadingNow,
// impostorsLastFrame); the LOD and simplify code itself is not touched.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/EditorView.h"
#include "kke/EngineSettings.h"
#include "kke/modules/ModelModule.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using Kind = EditorModule::Item::Kind;

namespace {
// Most labels the scene view writes at once (a city has tens of thousands of copies).
constexpr size_t kMostLabels = 1500;

// A level's colour: full detail stays unmarked, coarser levels warm up, the card is violet.
// alpha < 1 for the bars, so the white count on them stays readable.
uint32_t levelColour(int level, int cardLevel, float alpha = 1.0f) {
    if (level >= cardLevel) return ui::colour(ui::Colour::Lilac, alpha);
    switch (level) {
    case 0: return ui::colour(ui::Colour::Slate, alpha);
    case 1: return ui::colour(ui::Colour::Good, alpha);
    case 2: return ui::colour(ui::Colour::Lime, alpha);
    case 3: return ui::colour(ui::Colour::Warn, alpha);
    default: return ui::colour(ui::Colour::Orange, alpha);
    }
}

std::string thousands(size_t n) {
    char b[32];
    if (n >= 1000000) std::snprintf(b, sizeof b, "%.1fM", double(n) / 1e6);
    else if (n >= 10000) std::snprintf(b, sizeof b, "%.0fk", double(n) / 1e3);
    else std::snprintf(b, sizeof b, "%zu", n);
    return b;
}

// How many copies sit at each level, counted twice a second (not every frame).
struct LodCounts {
    std::vector<size_t> perLevel; // [0] full ... [card]
    size_t total = 0;
    double at = -1.0;
};
} // namespace

std::string EditorModule::lodLevelName(int level, int cardLevel) {
    if (level <= 0) return "full";
    if (level >= cardLevel) return "card";
    return "L" + std::to_string(level);
}

std::vector<size_t> EditorModule::lodHistogram(const std::vector<int>& levels, int cardLevel) {
    std::vector<size_t> out(size_t(std::max(cardLevel, 1)) + 1, 0);
    for (int l : levels) ++out[size_t(std::clamp(l, 0, std::max(cardLevel, 1)))];
    return out;
}

bool EditorModule::showLod() {
    m_showLod = true;
    focusWindow(editor_windows::kLod);
    return true;
}

void EditorModule::lodDropSooner() {
    if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->setLodBias(0.25f);
    m_lodLabels = true;
    showLod();
}

void EditorModule::lodPanel() {
    if (!m_showLod) return;
    const std::string title = std::string(ui::utf8(nf::CodLayers).s) + "  Levels of detail" + editor_windows::kLod;
    if (!ImGui::Begin(title.c_str(), &m_showLod)) {
        ImGui::End();
        return;
    }
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) {
        ImGui::TextDisabled("This program draws no models: there are no levels of detail to show.");
        ImGui::End();
        return;
    }
    const int card = models->impostorLevel();

    // The switches (live: the game's settings put them back on the next settings change).
    ui::heading(nf::CodSettingsGear, "Switches");
    bool on = models->autoLod();
    if (ui::toggle(nf::CodLayers, "Levels of detail", &on, "Levels of detail",
                   "Far, small models are drawn with simpler meshes (fewer triangles), each level used only once its difference is under "
                   "a pixel. Off draws every model in full: slower, the same picture. Settings: graphics.autoLod."))
        models->setAutoLod(on);
    ImGui::SameLine();
    bool cards = models->impostors();
    if (ui::toggle(nf::CodPreview, "Impostors", &cards, "Impostors",
                   "A rigid model with a baked card (kke_impostor) is drawn as that one flat card once it is about 20 pixels tall. "
                   "Settings: graphics.impostors."))
        models->setImpostors(cards);
    ImGui::SameLine();
    ui::toggle(nf::CodEye, "Show levels in the scene", &m_lodLabels, "Show levels in the scene",
               "Writes each model's level over it in the scene view, in its colour: L1 green, L2 lime, L3 amber, card violet. Full detail "
               "is left unmarked. Only while this panel is open.");

    float bias = models->lodBias();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    if (ImGui::SliderFloat("Bias", &bias, 0.25f, 4.0f, "%.2f", ImGuiSliderFlags_Logarithmic)) models->setLodBias(bias);
    ui::explain("Bias", "Above 1 keeps detail to greater distances (sharper, more triangles); below 1 drops it sooner (faster). 1 is the "
                        "point where a level's change is about a pixel. Settings: graphics.lodBias.");
    ImGui::SameLine();
    float fade = models->lodFade();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
    if (ImGui::SliderFloat("Cross-fade", &fade, 0.0f, 1.0f, "%.2f s")) models->setLodFade(fade);
    ui::explain("Cross-fade", "How long a model that changes level is drawn at both, the new one dithered in, so nothing pops. 0 switches at "
                              "once. Settings: graphics.lodFade.");
    ImGui::SameLine();
    if (ui::button(nf::CodDiscard, "Defaults", "Puts the switches back to the engine's defaults: on, bias 1, cross-fade 0.25 s, impostors on.")) {
        const EngineSettings::Graphics d{};
        models->setAutoLod(d.autoLod);
        models->setLodBias(d.lodBias);
        models->setLodFade(d.lodFade);
        models->setImpostors(d.impostors);
    }
    ImGui::TextDisabled("Live only: not saved. The game's settings (graphics.autoLod, lodBias, lodFade, impostors) set them again when they change.");

    // What it did last frame.
    ImGui::Spacing();
    ui::heading(nf::CodPulse, "Last frame");
    const size_t simpler = models->lodInstancesLastFrame(), saved = models->lodTrianglesSavedLastFrame();
    const size_t fading = models->lodFadingNow(), cardsDrawn = models->impostorsLastFrame();
    ui::field("Drawn simpler", thousands(simpler).c_str(), "Model copies drawn below full detail last frame (cards included).");
    ImGui::SameLine(0.0f, ImGui::GetFontSize() * 2.0f);
    ui::field("Triangles saved", thousands(saved).c_str(), "Triangles the simpler levels left out last frame, against drawing everything in full.");
    ImGui::SameLine(0.0f, ImGui::GetFontSize() * 2.0f);
    ui::field("Fading", thousands(fading).c_str(), "Copies in the middle of a cross-fade between two levels now.");
    ImGui::SameLine(0.0f, ImGui::GetFontSize() * 2.0f);
    ui::field("Cards", thousands(cardsDrawn).c_str(), "Copies drawn as their impostor card last frame.");

    // How many copies sit at each level.
    static LodCounts counts;
    const double now = ImGui::GetTime();
    if (now - counts.at > 0.5) {
        counts = LodCounts{};
        counts.at = now;
        std::vector<int> levels;
        for (ModelModule::InstanceId id : models->instanceIds())
            if (models->instanceVisible(id)) levels.push_back(models->lodOf(id));
        counts.perLevel = lodHistogram(levels, card);
        counts.total = levels.size();
    }
    ImGui::Spacing();
    ui::heading(nf::CodGraph, "Copies at each level");
    if (counts.total == 0) {
        ImGui::TextDisabled("No model copies are shown.");
    } else {
        const float barW = std::max(ImGui::GetContentRegionAvail().x * 0.45f, ImGui::GetFontSize() * 12.0f);
        for (size_t l = 0; l < counts.perLevel.size(); ++l) {
            const size_t n = counts.perLevel[l];
            if (n == 0 && l != 0) continue;
            const std::string name = lodLevelName(int(l), card);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(l == 0 ? ui::colour(ui::Colour::Mist) : levelColour(int(l), card)), "%-5s", name.c_str());
            ImGui::SameLine(ImGui::GetFontSize() * 4.0f);
            const float f = float(n) / float(counts.total);
            char overlay[48];
            std::snprintf(overlay, sizeof overlay, "%zu (%.0f%%)", n, double(f) * 100.0);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, levelColour(int(l), card, 0.5f));
            ImGui::ProgressBar(f, ImVec2(barW, 0.0f), overlay);
            ImGui::PopStyleColor();
            if (l == 0) ui::tip("Copies drawn with every triangle: near ones, small models (under 400 triangles a part get no levels) and all "
                                "of them while Levels of detail is off.");
            else if (int(l) >= card) ui::tip("Copies drawn as one flat card (their impostor): only rigid models with a baked card.");
            else ui::itemTip("Copies drawn at level %zu: about %s of their triangles, used once its change is under a pixel.", l,
                             l == 1 ? "half" : l == 2 ? "a quarter" : "an eighth");
        }
    }

    // The picked model.
    ImGui::Spacing();
    ui::heading(nf::CodSymbolClass, "Picked model");
    if (!m_hasSelection || m_selected.kind != Kind::Model) {
        ImGui::TextDisabled("Pick a model (click it in the scene, or a row in the scene tree) to see its level.");
    } else {
        const auto id = static_cast<ModelModule::InstanceId>(m_selected.id);
        const int l = models->lodOf(id);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(l == 0 ? ui::colour(ui::Colour::Mist) : levelColour(l, card)), "%s", lodLevelName(l, card).c_str());
        ui::itemTip("The level this copy is drawn at now: full, L1 (about half the triangles), L2, L3, or card. Move the camera away to see it "
                    "drop.");
        ImGui::SameLine();
        ImGui::TextUnformatted(m_selected.label.c_str());
        ImGui::SameLine();
        const bool hasCard = models->hasImpostor(models->instanceModel(id));
        ImGui::TextDisabled(hasCard ? "(has a card)" : "(no card)");
        ui::tip(hasCard ? "A baked impostor card was found for its file: once very small it is drawn as that card."
                        : "No impostor card for its file: it stays a mesh at every distance (kke_impostor bakes one).");
    }
    ImGui::End();
}

void EditorModule::lodOverlay(ImDrawList* dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_showLod || !m_lodLabels || !m_app) return;
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    const int card = models->impostorLevel();
    size_t drawn = 0;
    for (ModelModule::InstanceId id : models->instanceIds()) {
        if (drawn >= kMostLabels) break;
        const int l = models->lodOf(id);
        if (l <= 0 || !models->instanceVisible(id)) continue;
        glm::vec3 lo(0.0f), hi(0.0f);
        models->instanceBounds(id, lo, hi);
        glm::vec2 at;
        if (!editor::projectPoint(viewProj, rect, glm::vec3((lo.x + hi.x) * 0.5f, hi.y, (lo.z + hi.z) * 0.5f), at)) continue;
        if (at.x < rect.x || at.y < rect.y || at.x > rect.x + rect.z || at.y > rect.y + rect.w) continue;
        const std::string name = lodLevelName(l, card);
        const ImVec2 size = ImGui::CalcTextSize(name.c_str());
        const ImVec2 p(at.x - size.x * 0.5f, at.y - size.y);
        dl->AddRectFilled(ImVec2(p.x - 2.0f, p.y - 1.0f), ImVec2(p.x + size.x + 2.0f, p.y + size.y + 1.0f), ui::colour(ui::Colour::Night, 0.7f), 3.0f);
        dl->AddText(p, levelColour(l, card), name.c_str());
        ++drawn;
    }
}

} // namespace kke
