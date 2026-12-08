// The LOD panel (task 125, docs/EDITOR.md "Levels of detail"): how the
// engine's automatic levels of detail (docs/LOD.md) treat the scene right now.
// The switches that shape them (on/off, bias, cross-fade, impostors), changed
// live; what they saved last frame; how many models sit at each level; the
// picked model's level; and, in the scene view, each model's level written
// over it in its colour, so a far wall that drops too soon is plain to see.
//
// Editor side only: everything here goes through ModelModule's public LOD
// calls (setAutoLod, setLodBias, setLodFade, setImpostors, lodOf,
// lodCensus (every copy's level as the view drew it, GPU-culled ones too), lodFadingNow,
// impostorsLastFrame); the LOD and simplify code itself is not touched.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/EngineSettings.h"
#include "khy/Impostor.h"
#include "khy/Log.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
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

// How many copies sit at each level, counted every frame (not every frame).
struct LodCounts {
    std::vector<size_t> perLevel; // [0] full ... [card]
    size_t total = 0, simpler = 0, saved = 0, noLevels = 0;
    double at = -1.0;
};
LodCounts g_counts;
// Up to this many copies the counts are taken every frame; a bigger scene four times a second.
constexpr size_t kEveryFrameUpTo = 20000;
double g_historyAt = -1.0;

// The share of shown copies below full detail, a sample every quarter second (the last 20 s).
constexpr size_t kHistory = 80;
std::vector<float> g_belowFull;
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

float EditorModule::lodFlyDistance(float seconds) {
    const float t = std::clamp(seconds, 0.0f, 5.0f);
    return 2.0f * (std::exp(t) - 1.0f); // 3.4 m after 1 s, 107 m after 4 s, 295 m after 5 s
}

std::vector<size_t> EditorModule::lodLabelsThatFit(const std::vector<glm::vec2>& at, const std::vector<glm::vec2>& size, float pad) {
    // Kept boxes go into 64-pixel cells, so each new label looks only at the few near it (thousands a frame).
    constexpr float kCell = 64.0f;
    std::vector<size_t> kept;
    std::vector<glm::vec4> boxes; // x0, y0, x1, y1 of the kept ones
    std::unordered_map<int64_t, std::vector<uint32_t>> cells;
    auto cellOf = [](float v) { return int32_t(std::floor(v / kCell)); };
    auto key = [](int32_t x, int32_t y) { return (int64_t(x) << 32) ^ int64_t(uint32_t(y)); };
    for (size_t i = 0; i < at.size() && i < size.size(); ++i) {
        const glm::vec4 b(at[i].x - size[i].x * 0.5f - pad, at[i].y - size[i].y - pad, at[i].x + size[i].x * 0.5f + pad, at[i].y + pad);
        const int32_t x0 = cellOf(b.x), x1 = cellOf(b.z), y0 = cellOf(b.y), y1 = cellOf(b.w);
        bool clear = true;
        for (int32_t y = y0; y <= y1 && clear; ++y)
            for (int32_t x = x0; x <= x1 && clear; ++x) {
                const auto it = cells.find(key(x, y));
                if (it == cells.end()) continue;
                for (uint32_t k : it->second) {
                    const glm::vec4& o = boxes[k];
                    if (b.x < o.z && o.x < b.z && b.y < o.w && o.y < b.w) {
                        clear = false;
                        break;
                    }
                }
            }
        if (!clear) continue;
        const auto index = uint32_t(boxes.size());
        boxes.push_back(b);
        kept.push_back(i);
        for (int32_t y = y0; y <= y1; ++y)
            for (int32_t x = x0; x <= x1; ++x) cells[key(x, y)].push_back(index);
    }
    return kept;
}

void EditorModule::lodFlyAway() {
    if (!m_app) return;
    if (!m_freeCam) setFreeCamera(true);
    m_lodFlyFrom = m_fly.position;
    m_lodFlyAway = 0.0f;
    showLod();
}

bool EditorModule::showLod() {
    openView(Workspace::Scene);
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
    if (!m_showLod) {
        m_lodFlyAway = -1.0f;
        return;
    }
    auto* lodModels = m_app ? m_app->getModule<ModelModule>() : nullptr;
    // lod.flyAway: back along the view (and a little up), faster and faster, for five seconds.
    if (m_lodFlyAway >= 0.0f) {
        m_lodFlyAway += gui::deltaTime();
        const float d = lodFlyDistance(m_lodFlyAway);
        m_fly.position = m_lodFlyFrom - m_fly.forward() * d + glm::vec3(0.0f, d * 0.25f, 0.0f);
        m_fly.focus = std::clamp(m_fly.focus + d * 0.01f, 0.5f, editor::FlyCamera::kMaxFocus);
        if (m_lodFlyAway >= 5.0f) m_lodFlyAway = -1.0f;
    }
    // The counts and their history go on behind another tab too.
    const double now = gui::time();
    // Every frame (task 158-14: the bars follow the camera as it moves), from the levels as the view drew them:
    // ModelModule::lodCensus works out the GPU-culled copies' levels the way the shader picked them.
    if (lodModels && (lodModels->instanceCount() <= kEveryFrameUpTo || now - g_counts.at > 0.25)) {
        const ModelModule::LodCensus census = lodModels->lodCensus();
        g_counts = LodCounts{};
        g_counts.at = now;
        g_counts.perLevel = census.perLevel;
        g_counts.total = census.shown;
        g_counts.simpler = census.simpler;
        g_counts.saved = census.trianglesSaved;
        g_counts.noLevels = census.noLevels;
    }
    if (lodModels && now - g_historyAt > 0.25) {
        g_historyAt = now;
        if (g_belowFull.size() >= kHistory) g_belowFull.erase(g_belowFull.begin());
        g_belowFull.push_back((g_counts.total > g_counts.noLevels) ? 100.0f * float(g_counts.simpler) / float(g_counts.total - g_counts.noLevels) : 0.0f);
    }
    const std::string title = std::string(ui::utf8(tb::Stack2).s) + "  Levels of detail" + editor_windows::kLod;
    if (!gui::begin(title.c_str(), &m_showLod)) {
        gui::end();
        return;
    }
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) {
        gui::textDisabled("This program draws no models: there are no levels of detail to show.");
        gui::end();
        return;
    }
    const int card = models->impostorLevel();

    // The switches (live: the game's settings put them back on the next settings change).
    ui::heading(tb::Settings, "Switches");
    bool on = models->autoLod();
    if (ui::toggle(tb::Stack2, "Levels of detail", &on, "Levels of detail",
                   "Far, small models are drawn with simpler meshes (fewer triangles), each level used only once its difference is under "
                   "a pixel. Off draws every model in full: slower, the same picture. Settings: graphics.autoLod."))
        models->setAutoLod(on);
    gui::sameLine();
    bool cards = models->impostors();
    if (ui::toggle(tb::EyeCheck, "Impostors", &cards, "Impostors",
                   "A rigid model with a baked card (khy_impostor) is drawn as that one flat card once it is about 20 pixels tall. "
                   "Settings: graphics.impostors."))
        models->setImpostors(cards);
    gui::sameLine();
    ui::toggle(tb::Eye, "Show levels in the scene", &m_lodLabels, "Show levels in the scene",
               "Writes each model's level over it in the scene view, in its colour: L1 green, L2 lime, L3 amber, card violet. Full detail "
               "is left unmarked. Only while this panel is open.");

    float bias = models->lodBias();
    ui::fieldLabel("Bias");
    gui::setNextItemWidth(gui::fontSize() * 14.0f);
    if (gui::sliderFloat("##Bias", &bias, 0.25f, 4.0f, "%.2f", gui::SliderFlags::Logarithmic)) models->setLodBias(bias);
    ui::explain("Bias", "Above 1 keeps detail to greater distances (sharper, more triangles); below 1 drops it sooner (faster). 1 is the "
                        "point where a level's change is about a pixel; the engine's default is 2. Settings: graphics.lodBias.");
    gui::sameLine();
    int busy = models->lodBusyCopies();
    ui::fieldLabel("Busy above");
    gui::setNextItemWidth(gui::fontSize() * 9.0f);
    if (gui::dragInt("##Busy above", &busy, 100.0f, 0, 200000, busy == 0 ? "off" : "%d copies")) models->setLodBusyCopies(std::max(0, busy));
    ui::explain("Busy above", "In a scene with more model copies than this, the bias in use shrinks (with the square root of the count, down to "
                              "1 at most) so a whole town keeps its frame rate. 0 is off. Settings: graphics.lodBusyCopies.");
    gui::sameLine();
    gui::textDisabled("bias in use %.2f", double(models->lodBiasNow()));
    ui::tip("The bias levels are picked with this frame: Bias, less in a busy scene (Busy above).");
    gui::sameLine();
    float fade = models->lodFade();
    ui::fieldLabel("Cross-fade");
    gui::setNextItemWidth(gui::fontSize() * 10.0f);
    if (gui::sliderFloat("##Cross-fade", &fade, 0.0f, 1.0f, "%.2f s")) models->setLodFade(fade);
    ui::explain("Cross-fade", "How long a model that changes level is drawn at both, the new one dithered in. 0, the default, switches at "
                              "once. Settings: graphics.lodFade.");
    gui::sameLine();
    if (ui::button(tb::ArrowBackUp, "Defaults", "Puts the switches back to the engine's defaults: on, bias 2, busy above 10000 copies, cross-fade 0.25 s, impostors on.")) {
        const EngineSettings::Graphics d{};
        models->setLodBusyCopies(d.lodBusyCopies);
        models->setAutoLod(d.autoLod);
        models->setLodBias(d.lodBias);
        models->setLodFade(d.lodFade);
        models->setImpostors(d.impostors);
    }
    ui::hintf("Live only: not saved. The game's settings (graphics.autoLod, lodBias, lodBusyCopies, lodFade, impostors) set them again when they change.");

    // What it did last frame.
    gui::spacing();
    ui::heading(tb::ActivityHeartbeat, "Now");
    const size_t simpler = g_counts.simpler, saved = g_counts.saved;
    const size_t fading = models->lodFadingNow(), cardsDrawn = models->impostorsLastFrame();
    ui::field("Drawn simpler", thousands(simpler).c_str(), "Shown model copies below full detail now (cards included), as the view that drew last picked them, "
                                                         "on the CPU or on the GPU.");
    gui::sameLine(0.0f, gui::fontSize() * 2.0f);
    ui::field("Triangles saved", thousands(saved).c_str(), "Triangles the simpler levels leave out now, against drawing every shown copy in full.");
    gui::sameLine(0.0f, gui::fontSize() * 2.0f);
    ui::field("Fading", thousands(fading).c_str(), "Copies in the middle of a cross-fade between two levels now.");
    gui::sameLine(0.0f, gui::fontSize() * 2.0f);
    ui::field("Cards", thousands(cardsDrawn).c_str(), "Copies drawn as their impostor card last frame.");

    const LodCounts& counts = g_counts;
    gui::spacing();
    ui::heading(tb::ChartBar, "Copies at each level");
    if (counts.total == 0) {
        gui::textDisabled("No model copies are shown.");
    } else {
        const float barW = std::max(gui::contentRegionAvail().x * 0.45f, gui::fontSize() * 12.0f);
        for (size_t l = 0; l < counts.perLevel.size(); ++l) {
            const size_t n = l == 0 ? counts.perLevel[0] - std::min(counts.perLevel[0], counts.noLevels) : counts.perLevel[l]; // the full bar: only copies that could drop a level
            if (n == 0 && l != 0) continue;
            const std::string name = lodLevelName(int(l), card);
            gui::textColored(gui::toVec4(l == 0 ? ui::colour(ui::Colour::Mist) : levelColour(int(l), card)), "%-5s", name.c_str());
            gui::sameLine(gui::fontSize() * 4.0f);
            const float f = float(n) / float(counts.total);
            char overlay[48];
            std::snprintf(overlay, sizeof overlay, "%zu (%.0f%%)", n, double(f) * 100.0);
            gui::pushStyleColor(gui::StyleColor::PlotHistogram, levelColour(int(l), card, 0.5f));
            gui::progressBar(f, glm::vec2(barW, 0.0f), overlay);
            gui::popStyleColor();
            if (l == 0) ui::tip("Copies drawn with every triangle that could drop a level: near ones, and all of them while Levels of detail is "
                                "off. Copies whose model has no levels have their own bar below.");
            else if (int(l) >= card) ui::tip("Copies drawn as one flat card (their impostor): only rigid models with a baked card.");
            else ui::itemTip("Copies drawn at level %zu: about %s of their triangles, used once its change is under a pixel.", l,
                             l == 1 ? "half" : l == 2 ? "a quarter" : "an eighth");
        }
        if (counts.noLevels > 0) {
            gui::textColored(gui::toVec4(ui::colour(ui::Colour::Muted)), "%-5s", "none");
            gui::sameLine(gui::fontSize() * 4.0f);
            const float f = float(counts.noLevels) / float(counts.total);
            char overlay[48];
            std::snprintf(overlay, sizeof overlay, "%zu (%.0f%%)", counts.noLevels, double(f) * 100.0);
            gui::pushStyleColor(gui::StyleColor::PlotHistogram, ui::colour(ui::Colour::Slate, 0.6f));
            gui::progressBar(f, glm::vec2(barW, 0.0f), overlay);
            gui::popStyleColor();
            ui::tip("Copies whose model has no levels (small models, under 400 triangles a part, or ones the simplifier could not shrink) and no card: "
                    "they stay at full detail at every distance, so they are counted apart and the full bar only holds copies that could drop a level.");
        }
    }

    // The share below full over the last 20 s: rises as the camera flies away.
    if (!g_belowFull.empty()) {
        char over[48];
        std::snprintf(over, sizeof over, "%.0f%% below full now", double(g_belowFull.back()));
        gui::plotLines("##belowFull", g_belowFull.data(), int(g_belowFull.size()), 0, over, 0.0f, 100.0f,
                         glm::vec2(std::max(gui::contentRegionAvail().x * 0.45f, gui::fontSize() * 12.0f), gui::fontSize() * 3.0f));
        ui::tip("The share of shown copies drawn below full detail, over the last 20 seconds (newest on the right). Fly away from "
                "the scene (Fly away, or palette \"Levels of Detail: Fly Away\") and it climbs; come back and it falls.");
        gui::sameLine();
        if (ui::button(tb::Rocket, m_lodFlyAway >= 0.0f ? "Flying..." : "Fly away",
                       "The scene camera flies back from where it is for five seconds, faster and faster: watch the bars and this line "
                       "as copies drop to simpler levels. Fly back with the mouse, or F on a picked model."))
            lodFlyAway();
    }

    // The picked model.
    gui::spacing();
    ui::heading(tb::Box, "Picked model");
    if (!m_hasSelection || m_selected.kind != Kind::Model) {
        ui::hintf("Pick a model (click it in the scene, or a row in the scene tree) to see its level.");
    } else {
        const auto id = static_cast<ModelModule::InstanceId>(m_selected.id);
        const int l = models->lodOf(id);
        gui::textColored(gui::toVec4(l == 0 ? ui::colour(ui::Colour::Mist) : levelColour(l, card)), "%s", lodLevelName(l, card).c_str());
        ui::itemTip("The level this copy is drawn at now: full, L1 (about half the triangles), L2, L3, or card. Move the camera away to see it "
                    "drop.");
        gui::sameLine();
        gui::textUnformatted(m_selected.label.c_str());
        gui::sameLine();
        const bool hasCard = models->hasImpostor(models->instanceModel(id));
        gui::textDisabled(hasCard ? "(has a card)" : "(no card)");
        ui::tip(hasCard ? "A baked impostor card was found for its file: once very small it is drawn as that card."
                        : "No impostor card for its file: it stays a mesh at every distance (Bake its card, or ./khy bake <project>).");
        // Its levels (task 125): triangles and the distance each starts at.
        const ModelModule::ModelId mid = models->instanceModel(id);
        const ModelModule::ModelLods lods = models->modelLods(mid);
        if (!lods.built) {
            gui::textDisabled("Its levels are made the first time a copy is small enough on screen.");
            if (ui::button(tb::Stack2, "Build its levels", "Makes them now (./khy bake <project> makes every model's ahead, so the game never does it mid-frame)."))
                lodBuildPicked();
        } else if (gui::beginTable("##modelLods", 3, gui::TableFlags::SizingFixedFit | gui::TableFlags::RowBg)) {
            gui::tableSetupColumn("Level");
            gui::tableSetupColumn("Triangles");
            gui::tableSetupColumn("From");
            gui::tableHeadersRow();
            auto row = [&](int level, const std::string& tris, float from) {
                gui::tableNextRow();
                gui::tableNextColumn();
                gui::textColored(gui::toVec4(level == 0 ? ui::colour(ui::Colour::Mist) : levelColour(level, card)), "%s",
                                   lodLevelName(level, card).c_str());
                gui::tableNextColumn();
                gui::textUnformatted(tris.c_str());
                gui::tableNextColumn();
                if (from > 0.0f) gui::text("%.1f m", double(from));
                else gui::textDisabled("near");
            };
            row(0, thousands(lods.full), 0.0f);
            for (size_t i = 0; i < lods.levels.size(); ++i) {
                const float from = i < lods.fromMetres.size() ? lods.fromMetres[i] : 0.0f;
                const std::string tris = lods.levels[i] == lods.full ? thousands(lods.full) + " (full)" : thousands(lods.levels[i]);
                row(int(i) + 1, tris, from);
            }
            if (lods.card && lods.fromMetres.size() > lods.levels.size()) row(card, "2", lods.fromMetres.back());
            gui::endTable();
            ui::itemTip("Triangles at each level (a part with nothing simpler stays full), and how far away a copy at the model's own size "
                        "switches to it, with this view and the bias in use. Bias above 1 moves them further away.");
        }
        const ModelData* data = models->model(mid);
        if (data && data->bones.empty() && ui::button(tb::Photo, hasCard ? "Bake its card again" : "Bake its card",
                                                      "Bakes an impostor card (8 x 8 views) into the game's impostors/ folder, as khy_impostor does, and uses it at "
                                                      "once. A card baked again shows after a restart."))
            lodBakePickedCard();
        if (!m_lodNote.empty()) gui::textDisabled("%s", m_lodNote.c_str());
    }
    gui::end();
}

void EditorModule::lodBuildPicked() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !m_hasSelection || m_selected.kind != Kind::Model) return;
    showLod();
    models->buildLods(models->instanceModel(static_cast<ModelModule::InstanceId>(m_selected.id)));
}

bool EditorModule::lodBakePickedCard() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !m_hasSelection || m_selected.kind != Kind::Model) return false;
    showLod();
    const ModelModule::ModelId mid = models->instanceModel(static_cast<ModelModule::InstanceId>(m_selected.id));
    const ModelData* data = models->model(mid);
    const std::string file = models->modelPath(mid);
    if (!data || !data->bones.empty() || file.empty()) {
        m_lodNote = "A card needs a model file without bones.";
        return false;
    }
    const auto t0 = std::chrono::steady_clock::now();
    const std::filesystem::path folder = std::filesystem::path(scripts->projectFolder()) / "impostors";
    std::error_code ec;
    khy::isolation::makeFolders(folder, ec);
    std::string error;
    if (!saveImpostor(bakeImpostor(*data), folder / impostorName(std::filesystem::path(file)), &error)) {
        m_lodNote = "Not baked: " + error;
        return false;
    }
    const bool found = models->findImpostorAgain(mid);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    m_lodNote = std::string(found ? "Baked and in use: " : "Baked, but impostors are off: ") + (folder / impostorName(std::filesystem::path(file))).string() +
                ".impostor.* (" + std::to_string(int(ms)) + " ms)";
    log::get("Editor")->info("lod.bakeCard: {}", m_lodNote);
    return found;
}

void EditorModule::lodOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_showLod || !m_lodLabels || !m_app) return;
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    const int card = models->impostorLevel();
    // Every copy below full detail that is on screen, nearest first (the near ones win a crowded spot).
    struct Label {
        glm::vec2 at;
        float depth;
        int level;
    };
    std::vector<Label> labels;
    const glm::vec3 eye = m_app->camera().position;
    for (ModelModule::InstanceId id : models->instanceIds()) {
        const int l = models->lodOf(id);
        if (l <= 0 || !models->instanceVisible(id)) continue;
        glm::vec3 lo(0.0f), hi(0.0f);
        models->instanceBounds(id, lo, hi);
        const glm::vec3 top((lo.x + hi.x) * 0.5f, hi.y, (lo.z + hi.z) * 0.5f);
        glm::vec2 at;
        if (!editor::projectPoint(viewProj, rect, top, at)) continue;
        if (at.x < rect.x || at.y < rect.y || at.x > rect.x + rect.z || at.y > rect.y + rect.w) continue;
        labels.push_back({ at, glm::length(top - eye), l });
    }
    std::sort(labels.begin(), labels.end(), [](const Label& a, const Label& b) { return a.depth < b.depth; });
    if (labels.size() > kMostLabels * 4) labels.resize(kMostLabels * 4);
    // Larger than the panel's text, on a dark plate, and never on top of each other: readable from above too.
    gui::Font* font = gui::font();
    const float fontSize = gui::fontSize() * 1.25f;
    std::vector<glm::vec2> at, size;
    at.reserve(labels.size());
    size.reserve(labels.size());
    for (const Label& l : labels) {
        const glm::vec2 sz = gui::fontTextSize(font, fontSize, lodLevelName(l.level, card).c_str());
        at.push_back(l.at);
        size.emplace_back(sz.x, sz.y);
    }
    size_t drawn = 0;
    for (size_t i : lodLabelsThatFit(at, size, 3.0f)) {
        if (drawn++ >= kMostLabels) break;
        const std::string name = lodLevelName(labels[i].level, card);
        const glm::vec2 p(at[i].x - size[i].x * 0.5f, at[i].y - size[i].y);
        dl.addRectFilled(glm::vec2(p.x - 3.0f, p.y - 1.0f), glm::vec2(p.x + size[i].x + 3.0f, p.y + size[i].y + 1.0f), ui::colour(ui::Colour::Night, 0.82f), 4.0f);
        dl.addRect(glm::vec2(p.x - 3.0f, p.y - 1.0f), glm::vec2(p.x + size[i].x + 3.0f, p.y + size[i].y + 1.0f), levelColour(labels[i].level, card, 0.9f), 4.0f, 1.5f);
        dl.addText(font, fontSize, p, levelColour(labels[i].level, card), name.c_str());
    }
}

} // namespace khy
