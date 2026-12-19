// The editor's Hair panel (phase 3, step 4b, docs/EDITOR.md "The Hair
// panel"): every hair of every physics world a game shows the editor
// (khy/LiveWatch.h), live. A table with what each one is and how it is
// doing (guides, points, asleep or moving), and on the right the picked
// one's stiffness, damping, wind and whole-head settings, tuned live
// (RigidWorld::retuneHair: the hair goes on from where it is). A wind test
// blows on the world while it is on. The scene view draws the picked hair's
// strands. Save writes the changes to editor_hair.json (khy/HairEdits.h),
// which the game lays over each hair by name from then on, editor open or not.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/HairEdits.h"
#include "khy/LiveWatch.h"
#include "khy/Log.h"
#include "khy/RigidWorld.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

namespace {

struct HairRow {
    std::string key;   // "<world>#<id>": stays while the hair does
    std::string label; // its name, or "hair <id>"
    std::string world;
    RigidWorld* in = nullptr;
    RigidWorld::HairId id = 0;
    bool named = false;
    std::string style;
    HairStats stats;
    size_t guides = 0;
};

std::vector<HairRow> hairRows() {
    std::vector<HairRow> rows;
    for (const watch::World& w : watch::worlds()) {
        if (!w.world) continue;
        for (const RigidWorld::HairId id : w.world->hairIds()) {
            const HairDesc* d = w.world->hairDesc(id);
            if (!d) continue;
            HairRow r;
            r.key = w.name + "#" + std::to_string(id);
            r.named = !d->name.empty();
            r.label = r.named ? d->name : "hair " + std::to_string(id);
            r.world = w.name;
            r.in = w.world;
            r.id = id;
            r.style = d->style.name;
            r.stats = w.world->hairStats(id);
            r.guides = d->roots.size();
            rows.push_back(std::move(r));
        }
    }
    return rows;
}

} // namespace

struct HairViewState {
    std::string picked; // HairRow::key
    bool visible = false;
    bool showStrands = true; // the picked hair's strands in the scene view
    // The tune each hair had when the panel first saw it (Revert), by key.
    std::map<std::string, HairTune> original;
    // The project's saved edits, and whether the panel changed any since.
    HairEdits edits;
    bool loaded = false, dirty = false;
    std::filesystem::path file;
    std::string note; // the last save's or copy's result
    float noteUntil = 0.0f;
    // A slider being dragged: its hair's tune before the drag (one undo step), and the last retune time.
    bool dragging = false;
    HairTune dragBefore;
    double lastRetune = 0.0;
    // G895 "Far away (all hair)": a slider being dragged there, and the app's settings before the drag (one undo step).
    bool lodDragging = false;
    HairDrawLod lodBefore;
    HairDrawLod lodWorking; // the sliders' values during that drag (the card width is only applied on release)
    // The wind test: a steady wind on the hair's world while it is on, the world's own wind put back after.
    bool windOn = false;
    float windSpeed = 6.0f;
    glm::vec3 windWas{0.0f};
    RigidWorld* windWorld = nullptr;
    std::string want; // KHY_EDITOR_HAIR: show this one (part of its name) once it exists
    int wantFrames = 0;
    // KHY_EDITOR_HAIR_STEP=soft,stiff,wind,calm,reset,revert,undo,save,marks: one every 90 frames once a hair is picked (screenshots).
    std::vector<std::string> steps;
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
    int focusFrames = 0; // frames left to bring the tab to the front (the window exists only once it has been drawn)
};

HairViewState& EditorModule::hairView() const {
    if (!m_hairView) m_hairView = std::make_shared<HairViewState>();
    return *m_hairView;
}

void EditorModule::showHair(const std::string& name) {
    openView(Workspace::Scene);
    m_showHair = true;
    hairView().want = name.empty() ? "*" : name;
    hairView().focusFrames = 30;
    focusWindow(kHair);
}

// The tune `t` on the hair `key` (if it is still there), live.
static bool retuneHair(const std::string& key, const HairTune& t) {
    for (const HairRow& r : hairRows())
        if (r.key == key) {
            const HairDesc* d = r.in->hairDesc(r.id);
            if (!d) return false;
            HairDesc next = *d;
            applyHairTune(next, t);
            return r.in->retuneHair(r.id, next);
        }
    return false;
}

static std::filesystem::path hairFileFor(Application* app) {
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    if (scripts && !scripts->scriptsDir().empty()) return HairEdits::fileIn(scripts->scriptsDir());
    // A game with no scripts (the cloth demo): its project folder, not the runtime folder it runs in.
    const std::filesystem::path project = currentProjectFolder();
    return HairEdits::fileIn(project.empty() ? std::filesystem::path(".") : project);
}

// The wind test off: the world's own wind back.
static void windOff(HairViewState& c) {
    if (!c.windOn) return;
    c.windOn = false;
    for (const watch::World& w : watch::worlds())
        if (w.world == c.windWorld) w.world->setWind(c.windWas);
    c.windWorld = nullptr;
}

static void windOn(HairViewState& c, RigidWorld& world) {
    if (c.windOn) return;
    c.windOn = true;
    c.windWorld = &world;
    c.windWas = world.wind();
}

bool EditorModule::hairEditsDirty() const { return m_hairView && m_hairView->dirty; }

bool EditorModule::saveHairEdits(std::string* message) {
    HairViewState& c = hairView();
    if (!c.loaded) {
        c.file = hairFileFor(m_app);
        std::string why;
        if (!c.edits.load(c.file, &why)) log::get(name())->warn("hair edits: {}", why);
        c.loaded = true;
    }
    // Every named hair whose tune differs from the one it was made with goes in; one put back drops out.
    size_t unnamed = 0;
    for (const HairRow& r : hairRows()) {
        const HairDesc* d = r.in->hairDesc(r.id);
        auto o = c.original.find(r.key);
        if (!d || o == c.original.end()) continue;
        const HairTune now = hairTuneOf(*d);
        if (!r.named) {
            unnamed += now != o->second ? 1 : 0;
            continue;
        }
        if (now != o->second)
            c.edits.hairs[r.label] = now;
        else if (auto e = c.edits.hairs.find(r.label); e != c.edits.hairs.end() && e->second == now)
            c.edits.hairs.erase(e); // back to how the game makes it: nothing to lay over it
    }
    std::string why;
    const bool ok = c.edits.save(c.file, &why);
    std::string msg = ok ? "Saved " + std::to_string(c.edits.hairs.size()) + " hair edit(s) to " + c.file.string() : "Hair edits not saved: " + why;
    if (ok && unnamed > 0) msg += " (" + std::to_string(unnamed) + " changed hair(s) have no name and can't be saved)";
    if (ok) {
        c.dirty = false;
        watch::setHairEdits(std::make_shared<HairEdits>(c.edits)); // hair added from now on gets them too
    }
    log::get(name())->info("{}", msg);
    c.note = msg;
    c.noteUntil = float(gui::time()) + 5.0f;
    if (message) *message = msg;
    return ok;
}

// KHY_EDITOR_HAIR_STEP: the panel's actions one after another (soft, stiff, wind, calm, reset, revert, undo, save, marks), for the PC job's screenshots.
void EditorModule::hairStep(HairViewState& c, const std::string& key, const std::string& label, RigidWorld& world, uint32_t id) {
    if (!c.stepsRead) {
        c.stepsRead = true;
        if (const char* e = dev::env("KHY_EDITOR_HAIR_STEP")) {
            const std::string all = e;
            for (size_t a = 0, b; a < all.size(); a = b + 1) {
                b = all.find(',', a);
                if (b == std::string::npos) b = all.size();
                if (b > a) c.steps.push_back(all.substr(a, b - a));
            }
        }
    }
    if (c.stepNext >= c.steps.size() || m_openFrames < 3 || ++c.stepWait < 90) return;
    c.stepWait = 0;
    const std::string what = c.steps[c.stepNext++];
    const HairDesc* d = world.hairDesc(id);
    if (!d) return;
    const HairTune now = hairTuneOf(*d);
    auto tune = [&](HairTune next, const char* what2) {
        retuneHair(key, next);
        m_undo.push({ label + ": " + what2, [key, now] { retuneHair(key, now); }, [key, next] { retuneHair(key, next); } });
        c.dirty = true;
    };
    HairTune next = now;
    if (what == "soft") {
        next.bend = std::min(100.0f, std::max(next.bend, 1.0f) * 6.0f);
        next.damping = std::max(0.0f, next.damping * 0.4f);
        tune(next, "softer");
    } else if (what == "stiff") {
        next.bend = next.bend * 0.1f;
        next.hold = std::max(next.hold, 0.6f);
        tune(next, "stiffer");
    } else if (what == "wind") {
        windOn(c, world);
        world.setWind(glm::vec3(c.windSpeed, 0.0f, 0.0f));
    } else if (what == "calm") {
        windOff(c);
    } else if (what == "reset") {
        world.resetHair(id);
    } else if (what == "revert") {
        if (c.original.count(key)) tune(c.original.at(key), "revert");
    } else if (what == "undo") {
        m_undo.undo();
    } else if (what == "save") {
        saveHairEdits();
    } else if (what == "marks") {
        c.showStrands = true;
    } else {
        log::get(name())->warn("KHY_EDITOR_HAIR_STEP: unknown step '{}' (soft, stiff, wind, calm, reset, revert, undo, save, marks)", what);
    }
}

void EditorModule::hairPanel() {
    HairViewState& c = hairView();
    if (c.focusFrames > 0 && m_showHair) {
        --c.focusFrames;
        focusWindow(kHair);
    }
    const std::vector<HairRow> rows = hairRows();
    // Remember each hair's tune as first seen (what Revert goes back to).
    for (const HairRow& r : rows)
        if (!c.original.count(r.key))
            if (const HairDesc* d = r.in->hairDesc(r.id)) c.original[r.key] = hairTuneOf(*d);
    // KHY_EDITOR_HAIR: pick it once it exists.
    if (!c.want.empty() && m_openFrames >= 3) {
        for (const HairRow& r : rows)
            if (c.want == "*" || r.label.find(c.want) != std::string::npos) {
                c.picked = r.key;
                c.want.clear();
                break;
            }
        if (!c.want.empty() && ++c.wantFrames > 600) {
            // "*" is the panel opened from the menu: a project with none is calm (the panel says so), not a warning.
            if (c.want != "*") log::get(name())->warn("Hair panel: no hair named like '{}' turned up", c.want);
            c.want.clear();
        }
    }
    const HairRow* picked = nullptr;
    for (const HairRow& r : rows)
        if (r.key == c.picked) picked = &r;
    if (!picked && !rows.empty()) {
        picked = &rows.front();
        c.picked = picked->key;
    }
    if (picked && m_showHair) hairStep(c, picked->key, picked->label, *picked->in, picked->id);

    if (!m_showHair) {
        c.visible = false;
        windOff(c); // closing the panel ends the wind test
        return;
    }
    const std::string title = std::string(ui::utf8(tb::Feather).s) + "  Hair" + kHair;
    c.visible = gui::begin(title.c_str(), &m_showHair);
    if (!c.visible) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    if (rows.empty()) {
        ui::emptyState(tb::Feather, "No hair yet",
                       "Hair here is strands the physics moves, so they swing when a head turns. This game has none.");
        demoNote("cloth");
        gui::end();
        return;
    }

    const float side = std::max(fs * 22.0f, gui::contentRegionAvail().x * 0.36f);
    const float listW = gui::contentRegionAvail().x - side - gui::style().itemSpacing.x;
    // ---- the list
    gui::beginChild("##hairlist", glm::vec2(listW, 0.0f));
    const int flags = gui::TableFlags::RowBg | gui::TableFlags::BordersInnerV | gui::TableFlags::ScrollY | gui::TableFlags::Resizable |
                                  gui::TableFlags::SizingStretchProp;
    if (gui::beginTable("##hairs", 5, flags, glm::vec2(0.0f, gui::contentRegionAvail().y))) {
        gui::tableSetupScrollFreeze(0, 1);
        gui::tableSetupColumn("Hair", gui::TableColumnFlags::WidthStretch, 2.4f);
        gui::tableSetupColumn("Style", gui::TableColumnFlags::WidthStretch, 1.1f);
        gui::tableSetupColumn("Guides", gui::TableColumnFlags::WidthStretch, 0.8f);
        gui::tableSetupColumn("Points", gui::TableColumnFlags::WidthStretch, 0.8f);
        gui::tableSetupColumn("State", gui::TableColumnFlags::WidthStretch, 0.9f);
        gui::tableNextRow(gui::TableRowFlags::Headers);
        const char* heads[] = { "Hair", "Style", "Guides", "Points", "State" };
        const char* tips[] = {
            "Its name (HairDesc::name; edits are saved by it).",
            "The hair type or style it started from (HairStyle::name).",
            "Guide strands simulated: the drawn hairs follow them, many to each.",
            "Points simulated: the follicle, the root and one per segment, for every guide.",
            "Moving, or asleep: settled, so it costs nothing until the head moves or the wind changes.",
        };
        for (int i = 0; i < 5; ++i) {
            gui::tableSetColumnIndex(i);
            gui::tableHeader(heads[i]);
            ui::tip(tips[i]);
        }
        bool manyWorlds = false;
        for (const HairRow& r : rows) manyWorlds = manyWorlds || r.world != rows.front().world;
        for (const HairRow& r : rows) {
            gui::tableNextRow();
            gui::pushId(r.key.c_str());
            gui::tableSetColumnIndex(0);
            const bool sel = r.key == c.picked;
            const HairTune* was = c.original.count(r.key) ? &c.original.at(r.key) : nullptr;
            const HairDesc* d = r.in->hairDesc(r.id);
            const bool changed = was && d && hairTuneOf(*d) != *was;
            ui::pushIconTint(ui::colour(ui::Colour::Teal));
            const std::string label = r.label + (manyWorlds ? "  (" + r.world + ")" : std::string()) + (changed ? "  *" : "") + "##row";
            if (ui::selectable(tb::Category, label.c_str(), sel, "A hair: guide strands on a head, tuned as one."))
                c.picked = r.key;
            ui::popIconTint();
            gui::tableSetColumnIndex(1);
            gui::textUnformatted(r.style.c_str());
            gui::tableSetColumnIndex(2);
            gui::text("%zu", r.guides);
            gui::tableSetColumnIndex(3);
            gui::text("%u", r.stats.vertices);
            gui::tableSetColumnIndex(4);
            if (r.stats.sleeping)
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Muted)), "%s asleep", ui::utf8(tb::EyeOff).s);
            else
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Info)), "%s moving", ui::utf8(tb::ActivityHeartbeat).s);
            gui::popId();
        }
        gui::endTable();
    }
    gui::endChild();
    gui::sameLine();

    // ---- the picked hair
    gui::beginChild("##hairside", glm::vec2(0.0f, 0.0f));
    const HairDesc* d = picked ? picked->in->hairDesc(picked->id) : nullptr;
    if (!picked || !d) {
        gui::textDisabled("Pick a hair in the list.");
        gui::endChild();
        gui::end();
        return;
    }
    const std::string key = picked->key;
    RigidWorld& world = *picked->in;
    const RigidWorld::HairId id = picked->id;
    ui::heading(tb::Category, picked->label.c_str());
    if (!picked->named) {
        gui::sameLine();
        ui::icon(tb::AlertTriangle, ui::colour(ui::Colour::Warn));
        ui::explain("No name", "This hair has no HairDesc::name, so its changes work live but can't be saved: the saved edits find a hair by its "
                               "name. Give it one where the game makes it.");
    }
    ui::hintf("%zu guides, %u points, %d segments a strand, style %s", picked->guides, picked->stats.vertices, d->style.segments, d->style.name.c_str());

    // Buttons: reset, revert, save, copy.
    if (ui::button(tb::RotateClockwise, "Settle", "Back to its rest pose, at rest (its tune stays): watch it fall and settle with the new numbers."))
        world.resetHair(id);
    gui::sameLine();
    const HairTune now = hairTuneOf(*d);
    const HairTune first = c.original.count(key) ? c.original.at(key) : now;
    gui::beginDisabled(now == first);
    if (ui::button(tb::ArrowBackUp, "Revert", "Every number back to how the panel first saw this hair (one undo step).")) {
        retuneHair(key, first);
        m_undo.push({ picked->label + ": revert", [key, now] { retuneHair(key, now); }, [key, first] { retuneHair(key, first); } });
        c.dirty = true;
    }
    gui::endDisabled();
    gui::sameLine();
    ui::pushIconTint(ui::colour(c.dirty ? ui::Colour::Warn : ui::Colour::Orange));
    if (ui::button(tb::DeviceFloppy, "Save", "Writes every changed, named hair's tune to editor_hair.json next to the game's scripts (or the folder the game "
                                        "runs in): the game lays it over that hair from then on, editor open or not. Ctrl+S saves it too."))
        saveHairEdits();
    ui::popIconTint();
    gui::sameLine();
    if (ui::button(tb::Copy, "Copy as C++", "The changes as C++ for where the game makes this hair (only what differs from HairStyle's defaults), to "
                                               "build them in instead of keeping them in editor_hair.json.")) {
        const std::string cpp = hairTuneCpp(now);
        gui::setClipboardText(cpp.c_str());
        c.note = "Copied " + std::to_string(std::count(cpp.begin(), cpp.end(), '\n')) + " line(s) of C++";
        c.noteUntil = float(gui::time()) + 4.0f;
    }
    if (!c.note.empty() && float(gui::time()) < c.noteUntil) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("%s", c.note.c_str());
        gui::popTextWrapPos();
    }

    // The scene view's strands, and the wind test.
    ui::pushIconTint(ui::colour(ui::Colour::Teal));
    ui::toggle(tb::ChartLine, "Strands##marks", &c.showStrands, "Strands", "Draws the picked hair's guide strands in the scene view (teal).");
    ui::popIconTint();
    bool wind = c.windOn;
    if (ui::toggle(tb::ActivityHeartbeat, "Wind test##wind", &wind, "Wind test", "Blows a steady wind along +X on this hair's world while it is on, to see how the strands "
                                                                       "move and settle. The world's own wind is put back when it goes off (or the panel closes).")) {
        if (wind) windOn(c, world);
        else windOff(c);
    }
    if (c.windOn) {
        world.setWind(glm::vec3(c.windSpeed, 0.0f, 0.0f));
        gui::sameLine();
        gui::setNextItemWidth(-fs * 7.5f);
        gui::sliderFloat("##windspeed", &c.windSpeed, 0.0f, 20.0f, "%.1f m/s");
    }

    // The tune, as sliders. Every change retunes the hair (at most 10 times a second while dragging) and is one undo step.
    HairTune t = now;
    bool changed = false, released = false, activated = false;
    auto track = [&](bool edited) {
        changed = changed || edited;
        activated = activated || gui::isItemActivated();
        released = released || gui::isItemDeactivatedAfterEdit();
    };
    auto slider = [&](const char* label, float* v, float lo, float hi, const char* format, const char* what, const char* why, bool log = false) {
        gui::setNextItemWidth(-fs * 7.5f);
        track(gui::sliderFloat(label, v, lo, hi, format, log ? gui::SliderFlags::Logarithmic : 0));
        ui::explain(what, why);
    };
    gui::separatorText("How the strands move");
    slider("Stretch", &t.stretch, 0.0f, 100.0f, "%.2f", "Stretch (softness)", "Softness along each strand: 0 as stiff as the solver makes it. Hair hardly "
           "stretches: keep it near 0.", true);
    slider("Bend", &t.bend, 0.0f, 100.0f, "%.2f", "Bend (softness)", "How easily a strand bends: low is stiff (it springs back, curls hold), high is limp "
           "(it falls and swings).", true);
    slider("Root stiffness", &t.stiffRoot, 0.0f, 1.0f, "%.2f", "Root stiffness", "The bend softness at the root as a share of Bend: roots are stiffer than tips.");
    slider("Density", &t.density, 0.0005f, 0.02f, "%.4f kg/m", "Density", "Mass per metre of the clump a guide stands for: heavier hair swings slower.", true);
    slider("Damping", &t.damping, 0.0f, 2.0f, "%.2f", "Damping", "How quickly motion dies down: higher settles sooner, too high looks underwater.");
    slider("Air drag", &t.airDrag, 0.0f, 4.0f, "%.2f", "Air drag", "How much the air holds it back and the wind pushes it: fine hair floats. 0: none.");
    slider("Friction", &t.friction, 0.0f, 1.5f, "%.2f", "Friction", "Against the head, neck, shoulders and cloth: low slides, high stays put.");
    slider("Thickness", &t.thickness, 0.001f, 0.02f, "%.4f m", "Thickness (collision radius)", "Every guide point is a ball this wide: the gap it keeps from the "
           "head and from cloth. Too big and the hair floats off the scalp.", true);
    slider("Hold", &t.hold, 0.0f, 1.0f, "%.2f", "Hold", "0 hangs free, 1 keeps the styled shape exactly (gel).");
    slider("Max stretch", &t.maxStretch, 1.0f, 1.5f, "x%.3f", "Max stretch (tethers)", "The farthest a point may get from its root, as a share of its "
           "rest distance: keeps strands from being yanked long or through the head.");
    ui::fieldLabel("Iterations");
    gui::setNextItemWidth(-fs * 7.5f);
    track(gui::sliderInt("##Iterations", &t.iterations, 1, 16));
    ui::explain("Iterations", "Solver sub-steps a physics step: more is stiffer and steadier, and costs about that much more.");
    gui::separatorText("Where it is");
    slider("Gravity", &t.gravity, 0.0f, 2.0f, "x%.2f", "Gravity", "How much of the world's gravity pulls on it (1: all).");
    slider("Wind", &t.wind, 0.0f, 2.0f, "x%.2f", "Wind", "How much of the world's wind reaches it: 0 indoors or sheltered, 1 in the open.");
    gui::separatorText("The hair as a whole");
    slider("Volume", &t.volume, 0.0f, 1.0f, "%.2f", "Volume", "Where guides crowd together they are pushed apart, so the hair keeps its body (0: off).");
    slider("Cohesion", &t.cohesion, 0.0f, 1.0f, "%.2f", "Cohesion", "Guides near each other move together, as hair rubs against hair (0: off).");
    // Every hair's sun shadow (PF6, HairRenderer::shadowLod): the graphics setting, switched here for now.
    gui::separatorText("Shadows (all hair)");
    {
        const char* details[] = { "Full", "Balanced", "Fast" };
        int detail = m_app->hairShadowDetail();
        ui::fieldLabel("Shadow detail");
        gui::setNextItemWidth(-fs * 7.5f);
        if (gui::combo("##hair shadow detail", &detail, details, 3) && detail != m_app->hairShadowDetail()) {
            const int before = m_app->hairShadowDetail();
            Application* app = m_app;
            app->setHairShadowDetail(detail);
            m_undo.push({ "Hair shadow detail", [app, before] { app->setHairShadowDetail(before); }, [app, detail] { app->setHairShadowDetail(detail); } });
        }
        ui::explain("Shadow detail", "How much of the hair casts the sun's shadow, in each shadow cascade. Full: every strand and point. Balanced: strands "
                    "thinner than a shadow texel cast as fewer, wider ones (the same shade), hair more than 4 layers deep thins out, and segments "
                    "shorter than a texel join. Fast (the default): half that depth, segments two texels long. The player's Graphics setting (Hair shadow detail) "
                    "decides when the game starts.");
        const Application::HairShadowCount& n = m_app->hairShadowLastFrame();
        gui::pushTextWrapPos(0.0f); // the panel's width: the line wraps
        if (n.fullSegments > 0)
            gui::textColored(gui::toVec4(ui::colour(ui::Colour::Muted)), "Last frame: %llu strands, %.2f M of %.2f M segments (%.0f%%)",
                             static_cast<unsigned long long>(n.strands), double(n.segments) * 1e-6, double(n.fullSegments) * 1e-6,
                             100.0 * double(n.segments) / double(n.fullSegments));
        else
            gui::textColored(gui::toVec4(ui::colour(ui::Colour::Muted)), "No hair drawn into the sun's shadow last frame.");
        gui::popTextWrapPos();
    }
    // G895: every hair's chain past the strands (Application::hairDrawLod; a head given its own by HairRenderer::setDrawLod
    // keeps that). Changes show at once; a drag is one undo step.
    gui::separatorText("Far away (all hair)");
    {
        const HairDrawLod was = m_app->hairDrawLod();
        Application* app = m_app;
        auto same = [](const HairDrawLod& x, const HairDrawLod& y) {
            return x.enabled == y.enabled && x.cardsBelow == y.cardsBelow && x.shellBelow == y.shellBelow && x.fade == y.fade &&
                   x.cardWidth == y.cardWidth && x.cardCut == y.cardCut;
        };
        // A drag that ended without an edit (a click on a slider) or an undo mid-drag: start again from the app's.
        if (c.lodDragging && !gui::isAnyItemActive()) c.lodDragging = false;
        HairDrawLod lod = c.lodDragging ? c.lodWorking : was;
        bool onOff = lod.enabled;
        if (gui::checkbox("Cards and shell far away", &onOff) && onOff != was.enabled) {
            HairDrawLod next = was;
            next.enabled = onOff;
            app->setHairDrawLod(next);
            m_undo.push({ "Hair far away", [app, was] { app->setHairDrawLod(was); }, [app, next] { app->setHairDrawLod(next); } });
            lod.enabled = onOff;
        }
        ui::explain("Cards and shell far away", "Off: every hair is drawn as strands at any size. On: once the hair is small on screen, one textured "
                    "card along each simulated guide stands in for its strands (baked from this groom, so it looks like it and still moves), "
                    "and further away the cards become a solid shell. Plaits keep their strands.");
        bool edited = false, started = false, ended = false;
        auto lodSlider = [&](const char* label, float* v, float lo, float hi, const char* format, const char* what, const char* why) {
            gui::setNextItemWidth(-fs * 7.5f);
            edited = gui::sliderFloat(label, v, lo, hi, format, 0) || edited;
            started = started || gui::isItemActivated();
            ended = ended || gui::isItemDeactivatedAfterEdit();
            ui::explain(what, why);
        };
        lodSlider("Cards below", &lod.cardsBelow, 10.0f, 600.0f, "%.0f px", "Cards below",
                  "Once the hair is shorter than this on screen, the cards fade in and then the strands thin out. Higher: cards sooner (cheaper).");
        lodSlider("Shell below", &lod.shellBelow, 0.0f, 200.0f, "%.0f px", "Shell below",
                  "Once the hair is shorter than this on screen, the cards close into a solid shell (no gaps). 0: never.");
        lodSlider("Cross-fade", &lod.fade, 0.0f, 1.0f, "%.2f", "Cross-fade",
                  "The share of each height over which two levels blend: the cards grow in, then the strands get thinner. 0 swaps at once.");
        lodSlider("Card width", &lod.cardWidth, 0.25f, 8.0f, "x%.2f", "Card width",
                  "A card's width as a share of the guides' spacing on the scalp. 2 (the default): each card overlaps its neighbours. "
                  "Bakes every hair's cards again when you let go.");
        lodSlider("Card cut", &lod.cardCut, 0.02f, 0.98f, "%.2f", "Card cut",
                  "The coverage a card's texel needs to be drawn: lower is fuller, higher shows more gaps between the hairs.");
        lod.shellBelow = std::min(lod.shellBelow, lod.cardsBelow);
        if (started && !c.lodDragging) {
            c.lodDragging = true;
            c.lodBefore = was;
        }
        if (c.lodDragging) c.lodWorking = lod;
        if (edited || ended) {
            // Live while dragging, except the card width: it bakes again, so it waits for the release.
            HairDrawLod live = lod;
            if (c.lodDragging && !ended) live.cardWidth = was.cardWidth;
            if (!same(live, was)) app->setHairDrawLod(live);
        }
        if (ended || (edited && !c.lodDragging)) {
            const HairDrawLod before = c.lodDragging ? c.lodBefore : was;
            if (!same(before, lod)) m_undo.push({ "Hair far away", [app, before] { app->setHairDrawLod(before); }, [app, lod] { app->setHairDrawLod(lod); } });
            c.lodDragging = false;
        }
    }

    if (activated && !c.dragging) {
        c.dragging = true;
        c.dragBefore = now;
    }
    const double clock = gui::time();
    if (changed && t != now && (released || clock - c.lastRetune > 0.1)) {
        retuneHair(key, t);
        c.lastRetune = clock;
        c.dirty = true;
    }
    if (released || (changed && !c.dragging)) {
        // The drag (or a click) is over: whatever it ended at is one undo step.
        const HairTune before = c.dragging ? c.dragBefore : now;
        if (t != now) retuneHair(key, t);
        if (t != before) m_undo.push({ picked->label + ": tune", [key, before] { retuneHair(key, before); }, [key, t] { retuneHair(key, t); } });
        c.dragging = false;
    }
    gui::endChild();
    gui::end();
}

// The picked hair's strands in the scene view.
void EditorModule::hairOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_hairView || !m_showHair || !m_hairView->visible || !m_hairView->showStrands) return;
    HairViewState& c = *m_hairView;
    for (const HairRow& r : hairRows()) {
        if (r.key != c.picked) continue;
        const HairDesc* d = r.in->hairDesc(r.id);
        std::vector<glm::vec3> pos;
        if (!d || !r.in->hairPositions(r.id, pos)) return;
        const size_t per = size_t(hairStrandVertices(d->style));
        glm::vec2 a, b;
        for (size_t g = 0; (g + 1) * per <= pos.size(); ++g)
            for (size_t k = 1; k + 1 < per; ++k)
                if (editor::projectSegment(viewProj, rect, pos[g * per + k], pos[g * per + k + 1], a, b))
                    dl.addLine(glm::vec2(a.x, a.y), glm::vec2(b.x, b.y), ui::colour(ui::Colour::Teal, 0.8f), 1.0f);
        return;
    }
}

} // namespace khy
