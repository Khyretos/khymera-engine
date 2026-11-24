// The 2D panel's tools for starting from nothing (docs/EDITOR.md "The 2D panel", task LESSONS, gaps G1 and G2):
//   Tile picture: pick a picture in the project (a Kenney sheet), say how many pixels one tile is, see it cut into tiles, Add.
//   New tilemap: a name, a tile picture, a size, Make.
// Both go through ScriptTwoD's project calls (ScriptTwoDProject.cpp), so a game with no script at all can have tilemaps: they are kept
// in twod_project.json by the panel's Save and made again by every run. Each Add and Make is one undo step.
// Credit: original.
#include "kke/modules/EditorModule.h"

#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/RuntimeFolder.h"
#include "kke/ScriptTwoD.h"

#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace kke {

namespace fs = std::filesystem;
namespace nf = ui::icons::nf;

namespace {

struct ToolsState {
    char atlasName[48] = "tiles";
    int imagePick = -1;
    int tilePx = 64;
    std::string atlasMsg;
    bool atlasBad = false;
    char mapName[48] = "level";
    int atlasPick = 0;
    int width = 32, height = 24;
    float cell = 1.0f;
    std::string mapMsg;
    bool mapBad = false;
    std::vector<std::string> images; // pictures under the project's assets/, relative to the project folder
    fs::path scannedFor;
};

ToolsState& state() {
    static ToolsState s;
    return s;
}

void scan(ToolsState& s, const fs::path& project) {
    s.images.clear();
    s.scannedFor = project;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project / "assets", fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (s.images.size() >= 600) break;
        if (!it->is_regular_file(ec)) continue;
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga") s.images.push_back(fs::relative(it->path(), project, ec).generic_string());
    }
    std::sort(s.images.begin(), s.images.end());
}

} // namespace

void EditorModule::twodTools() {
    ScriptTwoD* t = scriptTwoD();
    if (!t) return;
    ToolsState& s = state();
    const float fs = gui::fontSize();
    const fs::path project = t->projectFolder();
    if (s.scannedFor != project) scan(s, project);

    // ---- Tile picture: a picture cut into equal tiles.
    if (ui::section(nf::CodFileMedia, "Tile picture", true, "A picture made of equal squares (a Kenney tile sheet). Say how many pixels one tile is and the editor cuts it up.",
                    (std::to_string(t->projectAtlases().size()) + (t->projectAtlases().size() == 1 ? " picture" : " pictures")).c_str())) {
        if (ui::beginProps("##tileAtlas")) {
            ui::prop("Name", "What this tile picture is called, for example dungeon.");
            gui::inputText("##atlasName", s.atlasName, sizeof s.atlasName);
            ui::prop("Picture", "A picture file inside this game's assets folder. Put new ones there with Assets > Import.");
            const std::string current = s.imagePick >= 0 && size_t(s.imagePick) < s.images.size() ? s.images[size_t(s.imagePick)] : std::string("Pick a picture");
            if (gui::beginCombo("##atlasImage", current.c_str())) {
                if (s.images.empty()) gui::textDisabled("No pictures in assets/ yet");
                for (size_t i = 0; i < s.images.size(); ++i)
                    if (gui::selectable(s.images[i].c_str(), int(i) == s.imagePick)) s.imagePick = int(i);
                gui::endCombo();
            }
            ui::prop("Tile size", "How many pixels wide and tall one tile is in the picture. Kenney's sheets say it in their name (64px).");
            gui::inputInt("##tilePx", &s.tilePx, 1, 16);
            s.tilePx = std::clamp(s.tilePx, 1, 1024);
            ui::endProps();
        }
        gui::beginDisabled(s.imagePick < 0 || size_t(s.imagePick) >= s.images.size());
        if (ui::button(nf::CodAdd, "Add tile picture", "Cut the picture into tiles and add it to this game. One undo step.")) {
            std::string err;
            const std::string name = s.atlasName, image = s.images[size_t(s.imagePick)];
            const int px = s.tilePx;
            const std::vector<ScriptTwoD::ProjectAtlas> before = t->projectAtlases();
            const auto old = std::find_if(before.begin(), before.end(), [&](const ScriptTwoD::ProjectAtlas& a) { return a.name == name; });
            const ScriptTwoD::ProjectAtlas previous = old == before.end() ? ScriptTwoD::ProjectAtlas{} : *old;
            if (t->addProjectAtlas(name, image, px, &err)) {
                s.atlasBad = false;
                s.atlasMsg = "Added the tile picture " + name + ".";
                m_undo.push({ "2D: add tile picture " + name,
                              [this, name, previous] {
                                  if (ScriptTwoD* tw = scriptTwoD()) {
                                      if (previous.name.empty()) tw->removeProjectAtlas(name);
                                      else tw->addProjectAtlas(previous.name, previous.image, previous.tile);
                                  }
                              },
                              [this, name, image, px] {
                                  if (ScriptTwoD* tw = scriptTwoD()) tw->addProjectAtlas(name, image, px);
                              } });
            } else {
                s.atlasBad = true;
                s.atlasMsg = err;
            }
        }
        gui::endDisabled();
        if (!s.atlasMsg.empty()) ui::message(s.atlasBad ? ui::Colour::Warn : ui::Colour::Good, s.atlasMsg.c_str());
        // What the cutting gives, and the picture with its grid.
        if (s.imagePick >= 0 && size_t(s.imagePick) < s.images.size()) {
            const fs::path image = project / s.images[size_t(s.imagePick)];
            int w = 0, h = 0, n = 0;
            if (stbi_info(image.string().c_str(), &w, &h, &n) && w >= s.tilePx && h >= s.tilePx) {
                const int cols = w / s.tilePx, rows = h / s.tilePx;
                ui::hintf("%d x %d pixels: %d tiles across and %d down, %d tiles in all.", w, h, cols, rows, cols * rows);
                const gui::TextureId tex = gui::imageFile(image.string());
                const float width = std::min(gui::contentRegionAvail().x, fs * 24.0f), height = width * float(h) / float(w);
                if (tex) {
                    gui::image(tex, glm::vec2(width, height));
                    const glm::vec2 lo = gui::itemRectMin();
                    const uint32_t line = ui::rgba(255, 255, 255, 70);
                    for (int c = 1; c < cols; ++c) gui::windowDrawList().addLineV(lo.x + width * float(c * s.tilePx) / float(w), lo.y, lo.y + height, line, 1.0f);
                    for (int r = 1; r < rows; ++r) gui::windowDrawList().addLineH(lo.x, lo.x + width, lo.y + height * float(r * s.tilePx) / float(h), line, 1.0f);
                } else {
                    ui::hint("The picture shows here once the game window can draw it.");
                }
            } else {
                ui::message(ui::Colour::Warn, "That picture is smaller than one tile, or the engine cannot read it. Pick another picture or a smaller tile size.");
            }
        }
        ui::endSection();
    }

    // ---- New tilemap.
    if (ui::section(nf::CodNewFile, "New tilemap", true, "An empty map of squares to paint with a tile picture. Needs a tile picture first.")) {
        const std::vector<ScriptTwoD::ProjectAtlas>& atlases = t->projectAtlases();
        if (atlases.empty()) {
            ui::hint("Add a tile picture above first: a tilemap is painted with its tiles.");
        } else {
            if (s.atlasPick < 0 || size_t(s.atlasPick) >= atlases.size()) s.atlasPick = 0;
            if (ui::beginProps("##newMap")) {
                ui::prop("Name", "What this tilemap is called, for example level or rooms.");
                gui::inputText("##mapName", s.mapName, sizeof s.mapName);
                ui::prop("Tile picture", "Which tile picture its tiles come from.");
                if (gui::beginCombo("##mapAtlas", atlases[size_t(s.atlasPick)].name.c_str())) {
                    for (size_t i = 0; i < atlases.size(); ++i)
                        if (gui::selectable(atlases[i].name.c_str(), int(i) == s.atlasPick)) s.atlasPick = int(i);
                    gui::endCombo();
                }
                ui::prop("Width", "How many tiles across (1 to 512).");
                gui::inputInt("##mapW", &s.width, 1, 8);
                ui::prop("Height", "How many tiles down (1 to 512).");
                gui::inputInt("##mapH", &s.height, 1, 8);
                ui::prop("Tile size", "How big one tile is in the game world. 1 means one world unit.");
                gui::dragFloat("##mapCell", &s.cell, 0.05f, 0.05f, 100.0f, "%.2f");
                ui::endProps();
            }
            if (ui::button(nf::CodNewFolder, "Make tilemap", "Make the empty tilemap and pick it. One undo step. Save keeps it in the project.")) {
                std::string err;
                const std::string name = s.mapName, atlas = atlases[size_t(s.atlasPick)].name;
                const int w = s.width, h = s.height;
                const float cell = s.cell;
                const int id = t->addProjectMap(name, atlas, w, h, cell, &err);
                if (id >= 0) {
                    s.mapBad = false;
                    s.mapMsg = "Made the tilemap " + name + ". Paint with the tools above; Save keeps it.";
                    m_twodMap = id;
                    m_twodFitted = false;
                    auto current = std::make_shared<int>(id);
                    m_undo.push({ "2D: new tilemap " + name,
                                  [this, current] {
                                      if (ScriptTwoD* tw = scriptTwoD()) tw->removeProjectMap(*current);
                                  },
                                  [this, current, name, atlas, w, h, cell] {
                                      if (ScriptTwoD* tw = scriptTwoD()) {
                                          *current = tw->addProjectMap(name, atlas, w, h, cell);
                                          m_twodMap = *current;
                                          m_twodFitted = false;
                                      }
                                  } });
                } else {
                    s.mapBad = true;
                    s.mapMsg = err;
                }
            }
            if (!s.mapMsg.empty()) ui::message(s.mapBad ? ui::Colour::Warn : ui::Colour::Good, s.mapMsg.c_str());
        }
        ui::endSection();
    }
}

} // namespace kke
