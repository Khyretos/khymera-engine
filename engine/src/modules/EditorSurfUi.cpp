// The editor's Surf spot view (G369): a game's surf spot (khy/SurfWave.h) edited live while the game runs, saved to
// <game>/surf/<name>.surf.json, with a side view and a top view of the breakers at a time you pick (or the game's
// shared clock).
#include "khy/Parse.h"
#include "khy/modules/EditorModule.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Isolation.h"
#include "khy/RuntimeFolder.h"
#include "khy/ScriptSurf.h"
#include "khy/SurfWave.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct SurfViewState {
    SurfSpot spot = SurfSpot::standard();
    std::string file;      // where it is saved
    bool fromGame = false; // taken from the running game's surf.load
    bool follow = true;    // preview at the game's clock
    bool play = true;      // the preview's own clock runs
    double time = 20.0;
    float side = 10.0f;    // m along the crest the side view cuts
    std::string note;
    int focusFrames = 0;
    // The surfboard (G371): every surfer's feel, its own file.
    SurfBoard board;
    std::string boardFile;
    bool boardFromGame = false;
    std::string boardNote;
};

namespace {

ScriptSurf* running() {
    auto& list = surfSpotsInUse();
    for (ScriptSurf* s : list)
        if (s && s->loaded()) return s;
    return list.empty() ? nullptr : list.front();
}

std::string projectFolderOrEmpty() {
    const std::filesystem::path p = khy::currentProjectFolder();
    return p.empty() ? std::string() : p.string();
}

// The side view: the water's height along the waves' travel through the peak (shifted `side` m along the crest),
// with the breaker's state under it; and the top view: where each crest is and which part of it has broken.
void drawPreview(const SurfWaves& w, double t, float side) {
    const float fs = gui::fontSize();
    const SurfBreak& b = w.spot().brk;
    const glm::vec2 dir(std::cos(b.direction), std::sin(b.direction)), across(-dir.y, dir.x);
    const float from = b.startDistance - 10.0f, to = b.endDistance + 10.0f;
    gui::DrawList dl = gui::windowDrawList();
    const float width = std::max(fs * 16.0f, gui::contentRegionAvail().x);
    // Side view.
    {
        const glm::vec2 at = gui::cursorScreenPos();
        const float h = fs * 9.0f;
        gui::dummy(glm::vec2(width, h));
        dl.addRectFilled(at, at + glm::vec2(width, h), ui::colour(ui::Colour::Night, 0.9f));
        const float maxH = std::max(1.0f, b.height * (1.0f + b.bigLast + b.heightSpread)) * 1.6f;
        const float sea = at.y + h * 0.62f;
        auto toScreen = [&](float d, float y) { return glm::vec2(at.x + (d - from) / (to - from) * width, sea - y / maxH * h * 0.55f); };
        dl.addLine(toScreen(b.breakDistance, -maxH), toScreen(b.breakDistance, maxH), ui::colour(ui::Colour::Warn, 0.6f), 1.0f);
        std::vector<glm::vec2> line;
        const int n = 220;
        line.reserve(n);
        for (int i = 0; i < n; ++i) {
            const float d = from + (to - from) * float(i) / float(n - 1);
            const glm::vec2 xz = b.origin + dir * d + across * (side * float(b.peelSide));
            line.push_back(toScreen(d, w.height(xz, t) - w.spot().seaLevel));
        }
        dl.addPolyline(line.data(), int(line.size()), ui::colour(ui::Colour::Cyan), 2.0f);
        for (int i = 0; i < n; i += 4) { // whitewater dots where it has broken
            const float d = from + (to - from) * float(i) / float(n - 1);
            const SurfFace f = w.face(b.origin + dir * d + across * (side * float(b.peelSide)), t);
            if (f.broken && f.waveHeight > 0.1f) dl.addCircleFilled(line[size_t(i)], 2.5f, ui::colour(ui::Colour::Mist));
            else if (f.lip > 0.3f) dl.addCircleFilled(line[size_t(i)], 2.5f, ui::colour(ui::Colour::Orange));
        }
        dl.addText(at + glm::vec2(4.0f, 2.0f), ui::colour(ui::Colour::Muted), "side: sea on the left, beach on the right; orange = the lip throwing, white = broken");
    }
    // Top view.
    {
        const glm::vec2 at = gui::cursorScreenPos();
        const float h = fs * 12.0f;
        gui::dummy(glm::vec2(width, h));
        dl.addRectFilled(at, at + glm::vec2(width, h), ui::colour(ui::Colour::Night, 0.9f));
        const float sideFrom = -0.5f * b.shoulder - 10.0f, sideTo = b.crestLength + 20.0f;
        auto toScreen = [&](float d, float x) { return glm::vec2(at.x + (d - from) / (to - from) * width, at.y + h - (x - sideFrom) / (sideTo - sideFrom) * h); };
        dl.addLine(toScreen(b.breakDistance, sideFrom), toScreen(b.breakDistance, sideTo), ui::colour(ui::Colour::Warn, 0.6f), 1.0f);
        dl.addLine(toScreen(from, side), toScreen(to, side), ui::colour(ui::Colour::Slate, 0.8f), 1.0f);
        std::vector<SurfCrest> crests;
        w.crests(t, crests);
        for (const SurfCrest& c : crests) {
            const float d = b.startDistance + c.travelled;
            for (int i = 0; i < 60; ++i) {
                const float x0 = sideFrom + (sideTo - sideFrom) * float(i) / 60.0f, x1 = sideFrom + (sideTo - sideFrom) * float(i + 1) / 60.0f;
                const glm::vec2 xz = b.origin + dir * (d + 0.1f * b.width) + across * (0.5f * (x0 + x1) * float(b.peelSide));
                const SurfFace f = w.face(xz, t);
                if (f.waveHeight < 0.05f) continue;
                const uint32_t col = f.broken ? ui::colour(ui::Colour::Mist) : f.lip > 0.3f ? ui::colour(ui::Colour::Orange) : ui::colour(ui::Colour::Cyan);
                dl.addLine(toScreen(d, x0), toScreen(d, x1), col, 1.0f + 3.0f * std::min(1.0f, f.waveHeight / std::max(0.1f, b.height)));
            }
        }
        dl.addText(at + glm::vec2(4.0f, 2.0f), ui::colour(ui::Colour::Muted), "top: each crest, thicker where taller; the grey line is the side view's cut");
    }
}

} // namespace

SurfViewState& EditorModule::surfView() const {
    if (!m_surfView) m_surfView = std::make_shared<SurfViewState>();
    return *m_surfView;
}

void EditorModule::showSurf() {
    openView(Workspace::Scene);
    m_showSurf = true;
    surfView().focusFrames = 30;
    focusWindow(kSurf);
}

void EditorModule::surfPanel() {
    SurfViewState& v = surfView();
    if (v.focusFrames > 0 && m_showSurf) {
        --v.focusFrames;
        focusWindow(kSurf);
    }
    if (!m_showSurf) return;
    const std::string title = std::string(ui::utf8(tb::Ripple).s) + "  Surf spot" + kSurf;
    if (!gui::begin(title.c_str(), &m_showSurf)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    ScriptSurf* game = running();
    // Pictures and tests: KHY_EDITOR_SURF_TIME=<s> stops the preview at that time instead of the game's clock.
    static const char* fixedTime = dev::env("KHY_EDITOR_SURF_TIME");
    if (fixedTime && *fixedTime) {
        v.follow = v.play = false;
        v.time = khy::toDouble(fixedTime);
        fixedTime = nullptr;
    }
    // The game's spot when it loaded one and we have not picked another.
    if (game && game->loaded() && !v.fromGame && v.file.empty()) {
        v.spot = game->waves().spot();
        v.file = game->file();
        v.fromGame = true;
    }
    ui::hint("A surf spot: the open sea's swell and the breaking waves that come in sets, stand up and peel along their crest. "
             "Every player computes them from the session's shared clock (net.time), so nothing about them is sent. The game loads it with surf.load(\"name\").");
    // The file.
    static char name[64] = "";
    if (!name[0]) std::snprintf(name, sizeof name, "%s", v.spot.name.c_str());
    gui::setNextItemWidth(fs * 10.0f);
    gui::inputText("##surfName", name, sizeof name);
    ui::explain("Spot name", "Saved as surf/<name>.surf.json in the game's folder.");
    gui::sameLine();
    if (ui::button(tb::FolderOpen, "Open##surf", "Reads surf/<name>.surf.json from the game's folder.")) {
        SurfSpot s;
        std::string why;
        const std::string path = ScriptSurf::spotPath(projectFolderOrEmpty(), name);
        if (s.loadJson(path, &why)) {
            v.spot = s;
            v.file = path;
            v.note = "Opened " + path;
        } else {
            v.note = why;
        }
    }
    gui::sameLine();
    if (ui::button(tb::DeviceFloppy, "Save##surf", "Writes the spot to surf/<name>.surf.json in the game's folder; surf.load(\"<name>\") reads it.")) {
        const std::string folder = projectFolderOrEmpty();
        if (folder.empty()) {
            v.note = "No game folder open";
        } else {
            v.spot.name = name;
            const std::string path = ScriptSurf::spotPath(folder, name);
            std::error_code ec;
            khy::isolation::makeFolders(std::filesystem::path(path).parent_path(), ec);
            std::string why;
            if (khy::isolation::checkWrite(path, &why) && v.spot.saveJson(path, &why)) {
                v.file = path;
                v.note = "Saved " + path;
            } else {
                v.note = why;
            }
        }
    }
    if (!v.note.empty()) gui::textDisabled("%s", v.note.c_str());
    gui::textDisabled("%s", game && game->loaded() ? ("The game runs " + (game->file().empty() ? std::string("a spot made in Lua") : game->file()) + ": edits show at once.").c_str()
                                                   : "The game has no spot loaded: the preview below is this one alone.");

    bool edited = false;
    SurfBreak& b = v.spot.brk;
    if (gui::collapsingHeader("Breaking waves", gui::TreeNodeFlags::DefaultOpen)) {
        edited |= gui::dragFloat("Face height", &b.height, 0.02f, 0.1f, 15.0f, "%.2f m");
        ui::tip("A wave's face height where it breaks: waist high is about 1 m, overhead about 2 m.");
        edited |= gui::sliderFloat("Size spread", &b.heightSpread, 0.0f, 0.8f, "%.2f");
        ui::tip("Each wave up to this share bigger or smaller than the face height (the same on every machine: from the seed).");
        edited |= gui::sliderFloat("Set builds", &b.bigLast, 0.0f, 0.8f, "%.2f");
        ui::tip("The last wave of a set is this share bigger than the first.");
        edited |= gui::dragInt("Waves a set", &b.setSize, 0.05f, 1, 12);
        edited |= gui::dragFloat("Period", &b.period, 0.1f, 3.0f, 30.0f, "%.1f s");
        ui::tip("Seconds between the waves of a set.");
        edited |= gui::dragFloat("Lull", &b.lull, 0.5f, 0.0f, 300.0f, "%.0f s");
        ui::tip("Flat water between sets: time to paddle back out.");
        edited |= gui::dragFloat("Speed", &b.speed, 0.05f, 1.0f, 20.0f, "%.1f m/s");
        ui::tip("How fast the crest comes in. In shallow water about the square root of 9.8 x the depth (2 m deep: 4.4 m/s).");
        edited |= gui::dragFloat("Wave width", &b.width, 0.1f, 2.0f, 60.0f, "%.1f m");
        ui::tip("Front to back: the long back slope; the face is shorter and gets steeper as it stands up.");
        edited |= gui::sliderFloat("Stands up", &b.standUp, 0.0f, 1.0f, "%.2f");
        ui::tip("How much steeper than its back the face gets as it reaches the break: 0 a rolling hump, 1 a wall.");
        edited |= gui::sliderFloat("Peel angle", &b.peelAngle, 5.0f, 85.0f, "%.0f deg");
        ui::tip("The angle between the crest and the line it breaks along: small closes out (too fast to ride), 40-60 is a fun peeling wave, big is slow and mellow.");
        int side = b.peelSide > 0 ? 0 : 1;
        const char* sides[] = { "to the right (a left for the surfer)", "to the left (a right for the surfer)" };
        if (gui::combo("Peels", &side, sides, 2)) {
            b.peelSide = side == 0 ? 1 : -1;
            edited = true;
        }
        edited |= gui::dragFloat("Crest length", &b.crestLength, 0.5f, 5.0f, 400.0f, "%.0f m");
        ui::tip("How far along the crest it peels before the wave fades: the length of a ride.");
        edited |= gui::dragFloat("Shoulder", &b.shoulder, 0.2f, 2.0f, 100.0f, "%.0f m");
        ui::tip("How far ahead of the break the unbroken crest already stands steep: the face you ride.");
        edited |= gui::sliderFloat("Whitewater", &b.whitewater, 0.0f, 1.0f, "%.2f");
        ui::tip("The share of its height a broken wave keeps as a rolling bore of foam.");
        edited |= gui::dragFloat("Whitewater fades", &b.whitewaterFade, 0.5f, 2.0f, 200.0f, "%.0f m");
        ui::tip("The bore halves every this many metres it rolls on.");
        edited |= gui::sliderFloat("Lip curl", &b.lipCurl, 0.05f, 1.5f, "%.2f");
        ui::tip("How far the lip is thrown ahead of the top: 2 x this x the wave's height. Small is a tight lip that crumbles, big a round, open barrel.");
        edited |= gui::sliderFloat("Face wall", &b.faceWall, 0.0f, 1.0f, "%.2f");
        ui::tip("How much of the face under the thrown lip stands up into a wall: 0 keeps the open face, 1 is a vertical wall.");
        edited |= gui::sliderFloat("Spray", &b.spray, 0.0f, 3.0f, "%.2f");
        ui::tip("How much spray flies off the lip as it throws and where it lands: 0 none, 1 a normal day, 3 an offshore wind blowing the tops off.");
    }
    if (gui::collapsingHeader("Where", gui::TreeNodeFlags::DefaultOpen)) {
        edited |= gui::dragFloat2("Peak", &b.origin.x, 0.1f, -10000.0f, 10000.0f, "%.1f m");
        ui::tip("World x, z of the peak: where each wave starts to break.");
        float deg = b.direction * 57.29578f;
        if (gui::dragFloat("Towards the beach", &deg, 0.5f, -360.0f, 360.0f, "%.0f deg")) {
            b.direction = deg / 57.29578f;
            edited = true;
        }
        ui::tip("The way the waves travel, from +x towards +z.");
        edited |= gui::dragFloat("Rises at", &b.startDistance, 0.5f, -500.0f, -1.0f, "%.0f m");
        ui::tip("Where a wave rises out of the swell, seaward of the peak (negative).");
        edited |= gui::dragFloat("Runs out at", &b.endDistance, 0.5f, 1.0f, 500.0f, "%.0f m");
        ui::tip("Where the whitewater has run up the beach and is gone.");
        int seed = int(b.seed);
        if (gui::dragInt("Seed", &seed, 1.0f, 0, 1 << 30)) {
            b.seed = uint32_t(std::max(0, seed));
            edited = true;
        }
        ui::tip("The waves' sizes: the same seed gives the same waves on every machine.");
    }
    if (gui::collapsingHeader("Swell")) {
        gui::textDisabled("The open sea under the breakers (Gerstner waves, as water.sea's): up to %d.", OceanWaves::kMaxWaves);
        for (size_t i = 0; i < v.spot.swell.size(); ++i) {
            GerstnerWave& g = v.spot.swell[i];
            gui::pushId(int(i));
            float deg = std::atan2(g.direction.y, g.direction.x) * 57.29578f;
            if (gui::dragFloat("Direction", &deg, 0.5f, -360.0f, 360.0f, "%.0f deg")) {
                g.direction = glm::vec2(std::cos(deg / 57.29578f), std::sin(deg / 57.29578f));
                edited = true;
            }
            edited |= gui::dragFloat("Wavelength", &g.wavelength, 0.1f, 0.5f, 400.0f, "%.1f m");
            edited |= gui::dragFloat("Height", &g.amplitude, 0.01f, 0.0f, 5.0f, "%.2f m");
            edited |= gui::sliderFloat("Steepness", &g.steepness, 0.0f, 1.0f, "%.2f");
            if (ui::button(tb::Trash, "Remove##swell", "Takes this wave out of the swell.")) {
                v.spot.swell.erase(v.spot.swell.begin() + std::ptrdiff_t(i));
                edited = true;
                gui::popId();
                break;
            }
            gui::separator();
            gui::popId();
        }
        if (v.spot.swell.size() < size_t(OceanWaves::kMaxWaves) && ui::button(tb::Plus, "Add a wave##swell", "Adds a swell wave to change.")) {
            v.spot.swell.push_back(GerstnerWave{});
            edited = true;
        }
    }
    b.setSize = std::max(1, b.setSize);
    b.startDistance = std::min(b.startDistance, b.breakDistance - 1.0f);
    b.endDistance = std::max(b.endDistance, b.breakDistance + 1.0f);
    if (edited && game) game->setSpot(v.spot, v.file); // live in the running game

    // The surfboard (G371).
    if (game && !game->boardFile().empty() && !v.boardFromGame && v.boardFile.empty()) {
        v.board = game->board();
        v.boardFile = game->boardFile();
        v.boardFromGame = true;
    }
    if (gui::collapsingHeader("Surfboard", game ? gui::TreeNodeFlags::DefaultOpen : 0)) {
        ui::hint("How every surfer's board feels: paddling, catching a wave, popping up, carving and falling off. The game loads it with surf.board(\"name\").");
        SurfBoard& bd = v.board;
        static char boardName[64] = "";
        if (!boardName[0]) std::snprintf(boardName, sizeof boardName, "%s", bd.name.c_str());
        gui::setNextItemWidth(fs * 10.0f);
        gui::inputText("##boardName", boardName, sizeof boardName);
        ui::explain("Board name", "Saved as surf/<name>.board.json in the game's folder.");
        gui::sameLine();
        if (ui::button(tb::FolderOpen, "Open##board", "Reads surf/<name>.board.json from the game's folder.")) {
            SurfBoard s;
            std::string why;
            const std::string path = ScriptSurf::boardPath(projectFolderOrEmpty(), boardName);
            if (s.loadJson(path, &why)) {
                bd = s;
                v.boardFile = path;
                v.boardNote = "Opened " + path;
                if (game) game->setBoard(bd, path);
            } else {
                v.boardNote = why;
            }
        }
        gui::sameLine();
        if (ui::button(tb::DeviceFloppy, "Save##board", "Writes the board to surf/<name>.board.json in the game's folder; surf.board(\"<name>\") reads it.")) {
            const std::string folder = projectFolderOrEmpty();
            if (folder.empty()) {
                v.boardNote = "No game folder open";
            } else {
                bd.name = boardName;
                const std::string path = ScriptSurf::boardPath(folder, boardName);
                std::error_code ec;
                khy::isolation::makeFolders(std::filesystem::path(path).parent_path(), ec);
                std::string why;
                if (khy::isolation::checkWrite(path, &why) && bd.saveJson(path, &why)) {
                    v.boardFile = path;
                    v.boardNote = "Saved " + path;
                } else {
                    v.boardNote = why;
                }
            }
        }
        if (!v.boardNote.empty()) gui::textDisabled("%s", v.boardNote.c_str());
        bool boardEdited = false;
        gui::separatorText("Paddling");
        boardEdited |= gui::dragFloat("Paddle push", &bd.paddlePush, 0.02f, 0.1f, 10.0f, "%.2f m/s2");
        ui::tip("How hard the arms push the board forward at full paddle.");
        boardEdited |= gui::dragFloat("Paddle speed", &bd.paddleSpeed, 0.02f, 0.2f, 6.0f, "%.2f m/s");
        ui::tip("The arms can't push the board faster than this.");
        boardEdited |= gui::dragFloat("Paddle turn", &bd.paddleTurn, 0.02f, 0.1f, 6.0f, "%.2f rad/s");
        ui::tip("How fast the board turns lying down.");
        boardEdited |= gui::dragFloat("Paddle drag", &bd.paddleDrag, 0.01f, 0.0f, 10.0f, "%.2f /s");
        ui::tip("How fast the water slows a lying board going forward.");
        boardEdited |= gui::dragFloat("Paddle grip", &bd.paddleGrip, 0.02f, 0.0f, 20.0f, "%.2f /s");
        ui::tip("How fast the water stops a lying board sliding sideways.");
        gui::separatorText("Catching and popping up");
        boardEdited |= gui::sliderFloat("Catch steepness", &bd.catchSteepness, 0.0f, 0.6f, "%.2f");
        ui::tip("The face under the board must be at least this steep for the wave to take it (0 flat, 1 vertical).");
        boardEdited |= gui::sliderFloat("Catch speed", &bd.catchShare, 0.0f, 1.5f, "%.2f");
        ui::tip("And the board must move towards the beach at least this share of the wave's speed.");
        boardEdited |= gui::dragFloat("Pop-up time", &bd.popUpTime, 0.01f, 0.0f, 3.0f, "%.2f s");
        ui::tip("From pressing pop-up to standing: a wipeout in this time still knocks the surfer off.");
        gui::separatorText("Riding");
        boardEdited |= gui::sliderFloat("Slope pull", &bd.slopePull, 0.0f, 2.0f, "%.2f");
        ui::tip("The share of gravity down the face that drives the board: 1 slides freely, lower is a sticky board.");
        boardEdited |= gui::dragFloat("Ride drag", &bd.rideDrag, 0.01f, 0.0f, 5.0f, "%.2f /s");
        ui::tip("How fast the water slows a standing board going forward.");
        boardEdited |= gui::dragFloat("Rail grip", &bd.railGrip, 0.05f, 0.0f, 30.0f, "%.2f /s");
        ui::tip("How hard the rails hold a line: low skids out in a turn, high carves on rails.");
        boardEdited |= gui::dragFloat("Carve", &bd.carve, 0.02f, 0.1f, 8.0f, "%.2f rad/s");
        ui::tip("How fast the board turns at full lean once it has speed.");
        boardEdited |= gui::dragFloat("Carve speed", &bd.carveSpeed, 0.05f, 0.2f, 15.0f, "%.1f m/s");
        ui::tip("The speed at which the full carve is reached: slower, it turns less.");
        boardEdited |= gui::dragFloat("Carve drag", &bd.carveDrag, 0.01f, 0.0f, 5.0f, "%.2f /s");
        ui::tip("The speed a full carve costs.");
        boardEdited |= gui::dragFloat("Sink speed", &bd.sinkSpeed, 0.02f, 0.0f, 5.0f, "%.2f m/s");
        ui::tip("Off the wave and slower than this, the surfer drops back to lying on the board.");
        gui::separatorText("Falling off");
        boardEdited |= gui::sliderFloat("Too steep", &bd.maxSteepness, 0.1f, 1.0f, "%.2f");
        ui::tip("Riding straight down a face steeper than this is a nose-dive over the falls.");
        boardEdited |= gui::dragFloat("Lip time", &bd.lipTime, 0.01f, 0.0f, 3.0f, "%.2f s");
        ui::tip("For this long after the wave breaks at a spot, the lip lands on whoever is there.");
        boardEdited |= gui::dragFloat("Held down", &bd.holdDown, 0.05f, 0.0f, 15.0f, "%.1f s");
        ui::tip("Seconds under water after a wipeout on a wave of the spot's face height (bigger waves hold longer).");
        boardEdited |= gui::dragFloat("Leash", &bd.leash, 0.02f, 0.5f, 10.0f, "%.1f m");
        ui::tip("From the ankle to the board's tail: the farthest the board gets from the surfer in a wipeout.");
        boardEdited |= gui::dragFloat("Back on", &bd.recover, 0.02f, 0.0f, 10.0f, "%.1f s");
        ui::tip("From surfacing to lying on the board again.");
        boardEdited |= gui::dragFloat("Length", &bd.length, 0.01f, 0.5f, 6.0f, "%.2f m");
        ui::tip("The board's length (how it is drawn).");
        if (boardEdited && game) game->setBoard(bd, v.boardFile); // live for every surfer in the running game
        if (game && !game->riders().empty()) {
            gui::separatorText("Surfers in the game");
            for (const auto& [id, r] : game->riders())
                gui::text("#%d  %s  %.1f m/s%s", id, SurfRider::stateName(r.sim.state()), double(r.sim.speed()), r.sim.caught() ? "  (wave caught)" : "");
        }
    }

    // The preview.
    if (gui::collapsingHeader("Preview", gui::TreeNodeFlags::DefaultOpen)) {
        const bool canFollow = game != nullptr;
        if (canFollow) {
            gui::checkbox("The game's clock", &v.follow);
            ui::tip("Shows the waves as the game has them now (the session's shared clock).");
            gui::sameLine();
        }
        if (!(canFollow && v.follow)) {
            gui::checkbox("Play", &v.play);
            gui::sameLine();
            gui::setNextItemWidth(fs * 12.0f);
            float tt = float(v.time);
            if (gui::sliderFloat("##surfTime", &tt, 0.0f, std::max(60.0f, b.cycle() * 2.0f), "%.1f s")) v.time = double(tt);
            if (v.play) v.time += double(gui::deltaTime());
            if (v.time > double(b.cycle() * 2.0f)) v.time = 0.0;
        }
        gui::setNextItemWidth(fs * 12.0f);
        gui::sliderFloat("Side view at", &v.side, -0.5f * b.shoulder, b.crestLength, "%.0f m along the crest");
        const double t = canFollow && v.follow ? game->now() : v.time;
        const SurfWaves preview(v.spot);
        drawPreview(preview, t, v.side);
        std::vector<SurfCrest> crests;
        preview.crests(t, crests);
        gui::textDisabled("t = %.1f s, %d waves on their way in, peel %.1f m/s along the crest, one set and its lull %.0f s", t, int(crests.size()), double(b.peelSpeed()), double(b.cycle()));
    }
    gui::end();
}

} // namespace khy
