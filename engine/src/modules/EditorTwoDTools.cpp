// The 2D panel's tools for starting from nothing (docs/EDITOR.md "The 2D panel", task LESSONS, gaps G1 and G2):
//   Tile picture: pick a picture in the project (a Kenney sheet), say how many pixels one tile is, see it cut into tiles, Add.
//   New tilemap: a name, a tile picture, a size, Make.
//   Dungeon: the engine's dungeon maker drawn into a tilemap, with enemies in every room, coins, a start and an exit (gap G5).
// Both go through ScriptTwoD's project calls (ScriptTwoDProject.cpp), so a game with no script at all can have tilemaps: they are kept
// in twod_project.json by the panel's Save and made again by every run. Each Add and Make is one undo step.
// Credit: original.
#include "khy/modules/EditorModule.h"

#include "khy/EditorIcons.h"
#include "khy/ColourSafe.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/RuntimeFolder.h"
#include "khy/ScriptTwoD.h"

#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace fs = std::filesystem;
namespace tb = ui::icons::tb;

namespace {

struct ToolsState {
    char atlasName[48] = "tiles";
    int tilePx = 64;
    int filterPick = 0; // 0 smooth, 1 pixel
    std::string atlasMsg;
    bool atlasBad = false;
    char mapName[48] = "level";
    int atlasPick = 0;
    ScriptTwoD::ProjectDungeon dungeon;
    int viewPick = 0; // 0 top-down, 1 isometric, 2 side-scroller
    char dungeonName[48] = "dungeon";
    std::string dungeonMsg;
    bool dungeonBad = false;
    int width = 32, height = 24;
    float cell = 1.0f;
    std::string mapMsg;
    bool mapBad = false;
    EditorModule::ProjectPictures pics; // the pictures under the project's assets/ (G78: read again when files change)
    bool pictureListOpen = false;       // the Picture list was open last frame: opening it reads the folder again
};

ToolsState& state() {
    static ToolsState s;
    return s;
}

} // namespace

// A picture's size in pixels, read from its header only (the Project panel's tiles and previews keep its shape).
bool editorImageSize(const std::string& path, int& width, int& height) {
    int n = 0;
    return stbi_info(path.c_str(), &width, &height, &n) != 0 && width > 0 && height > 0;
}

bool EditorModule::ProjectPictures::refresh(const fs::path& project, uint32_t filesSerial, bool again) {
    if (!again && project == folder && filesSerial == serial) return false;
    const std::string picked = pick >= 0 && size_t(pick) < files.size() ? files[size_t(pick)] : std::string();
    folder = project;
    serial = filesSerial;
    files.clear();
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project / "assets", fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        if (files.size() >= 600) break;
        if (!it->is_regular_file(ec)) continue;
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga") files.push_back(fs::relative(it->path(), project, ec).generic_string());
    }
    std::sort(files.begin(), files.end());
    // The picked one stays picked (by its name: a new file can come before it); one picture alone is picked already (a 2D
    // kit's tile sheet).
    pick = -1;
    for (size_t i = 0; i < files.size(); ++i)
        if (files[i] == picked) pick = int(i);
    if (pick < 0 && files.size() == 1) pick = 0;
    return true;
}

bool EditorModule::twodTools() {
    ScriptTwoD* t = scriptTwoD();
    if (!t) return false;
    bool changed = false; // a tilemap was made, added or taken away: the caller must not use pointers it took before
    ToolsState& s = state();
    const float fs = gui::fontSize();
    const fs::path project = t->projectFolder();
    // Another game, or files the editor wrote (Assets > Import, a file dropped on the window, + Add, Refresh in the Project
    // panel): the list is read again, so a picture imported after the tab first showed is there (G78).
    s.pics.refresh(project, m_projectFilesSerial);
    std::vector<std::string>& images = s.pics.files;
    int& imagePick = s.pics.pick;

    // ---- Tile picture: a picture cut into equal tiles.
    if (ui::section(tb::Photo, "Tile picture", true, "A picture made of equal squares (a Kenney tile sheet). Say how many pixels one tile is and the editor cuts it up.",
                    (std::to_string(t->projectAtlases().size()) + (t->projectAtlases().size() == 1 ? " picture" : " pictures")).c_str())) {
        if (ui::beginProps("##tileAtlas")) {
            ui::prop("Name", "What this tile picture is called, for example dungeon.");
            gui::inputText("##atlasName", s.atlasName, sizeof s.atlasName);
            ui::prop("Picture", "A picture file inside this game's assets folder. Put new ones there with Assets > Import.");
            const std::string current = imagePick >= 0 && size_t(imagePick) < images.size() ? images[size_t(imagePick)] : std::string("Pick a picture");
            const bool listOpen = gui::beginCombo("##atlasImage", current.c_str());
            if (listOpen && !s.pictureListOpen) s.pics.refresh(project, m_projectFilesSerial, true); // a file copied in by hand shows too
            s.pictureListOpen = listOpen;
            if (listOpen) {
                if (images.empty()) gui::textDisabled("No pictures in assets/ yet");
                for (size_t i = 0; i < images.size(); ++i)
                    if (gui::selectable(images[i].c_str(), int(i) == imagePick)) imagePick = int(i);
                gui::endCombo();
            }
            ui::prop("Tile size", "How many pixels wide and tall one tile is in the picture. Kenney's sheets say it in their name (64px).");
            gui::inputInt("##tilePx", &s.tilePx, 1, 16);
            s.tilePx = std::clamp(s.tilePx, 1, 1024);
            ui::prop("Filter", "Smooth blends neighbouring pixels (and uses smaller copies when the picture is drawn small): right for hand-drawn art like Kenney's. Pixel keeps every pixel sharp: right for pixel art.");
            gui::radioButton("Smooth", &s.filterPick, 0);
            gui::sameLine();
            gui::radioButton("Pixel", &s.filterPick, 1);
            ui::endProps();
        }
        gui::beginDisabled(imagePick < 0 || size_t(imagePick) >= images.size());
        if (ui::button(tb::Plus, "Add tile picture", "Cut the picture into tiles and add it to this game. One undo step.")) {
            std::string err;
            const std::string name = s.atlasName, image = images[size_t(imagePick)];
            const int px = s.tilePx;
            const bool smooth = s.filterPick == 0;
            const std::vector<ScriptTwoD::ProjectAtlas> before = t->projectAtlases();
            const auto old = std::find_if(before.begin(), before.end(), [&](const ScriptTwoD::ProjectAtlas& a) { return a.name == name; });
            const ScriptTwoD::ProjectAtlas previous = old == before.end() ? ScriptTwoD::ProjectAtlas{} : *old;
            if (t->addProjectAtlas(name, image, px, &err, smooth)) {
                changed = true;
                s.atlasBad = false;
                s.atlasMsg = "Added the tile picture " + name + ".";
                pushUnsaved({ "2D: add tile picture " + name,
                              [this, name, previous] {
                                  if (ScriptTwoD* tw = scriptTwoD()) {
                                      if (previous.name.empty()) tw->removeProjectAtlas(name);
                                      else tw->addProjectAtlas(previous.name, previous.image, previous.tile, nullptr, previous.smooth);
                                  }
                              },
                              [this, name, image, px, smooth] {
                                  if (ScriptTwoD* tw = scriptTwoD()) tw->addProjectAtlas(name, image, px, nullptr, smooth);
                              } }, &m_twodUnsaved);
            } else {
                s.atlasBad = true;
                s.atlasMsg = err;
            }
        }
        gui::endDisabled();
        if (!s.atlasMsg.empty()) ui::message(s.atlasBad ? ui::Colour::Warn : ui::Colour::Good, s.atlasMsg.c_str());
        // What the cutting gives, and the picture with its grid.
        if (imagePick >= 0 && size_t(imagePick) < images.size()) {
            const fs::path image = project / images[size_t(imagePick)];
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
    if (ui::section(tb::FilePlus, "New tilemap", true, "An empty map of squares to paint with a tile picture. Needs a tile picture first.")) {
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
            if (ui::button(tb::FolderPlus, "Make tilemap", "Make the empty tilemap and pick it. One undo step. Save keeps it in the project.")) {
                std::string err;
                const std::string name = s.mapName, atlas = atlases[size_t(s.atlasPick)].name;
                const int w = s.width, h = s.height;
                const float cell = s.cell;
                const int id = t->addProjectMap(name, atlas, w, h, cell, &err);
                if (id >= 0) {
                    changed = true;
                    s.mapBad = false;
                    s.mapMsg = "Made the tilemap " + name + ". Paint with the tools above; Save keeps it.";
                    m_twodMap = id;
                    m_twodFitted = false;
                    auto current = std::make_shared<int>(id);
                    pushUnsaved({ "2D: new tilemap " + name,
                                  [this, current] {
                                      if (ScriptTwoD* tw = scriptTwoD()) tw->removeProjectMap(*current);
                                  },
                                  [this, current, name, atlas, w, h, cell] {
                                      if (ScriptTwoD* tw = scriptTwoD()) {
                                          *current = tw->addProjectMap(name, atlas, w, h, cell);
                                          m_twodMap = *current;
                                          m_twodFitted = false;
                                      }
                                  } }, &m_twodUnsaved);
                } else {
                    s.mapBad = true;
                    s.mapMsg = err;
                }
            }
            if (!s.mapMsg.empty()) ui::message(s.mapBad ? ui::Colour::Warn : ui::Colour::Good, s.mapMsg.c_str());
        }
        ui::endSection();
    }

    // ---- Dungeon.
    char summary[48] = "";
    if (!t->projectDungeons().empty()) std::snprintf(summary, sizeof summary, "%zu made", t->projectDungeons().size());
    if (ui::section(tb::Category, "Dungeon", true, "Make a whole dungeon: rooms and corridors drawn into a tilemap, with enemies in every room, coins, a start and an exit. The same seed always makes the same dungeon.", summary)) {
        if (t->projectAtlases().empty()) {
            ui::hint("Add a tile picture first: the dungeon is drawn with its tiles.");
        } else {
            ScriptTwoD::ProjectDungeon& d = s.dungeon;
            if (ui::beginProps("##dungeon")) {
                ui::prop("Name", "What this dungeon is called. A game asks for it by this name: twod.dungeon(\"dungeon\").");
                gui::inputText("##dungeonName", s.dungeonName, sizeof s.dungeonName);
                ui::prop("Seed", "A number that decides the dungeon. The same number always gives the same dungeon.");
                gui::inputInt("##dungeonSeed", &d.seed, 1, 10);
                ui::prop("View", "How the game looks at the dungeon: from above, isometric (a diamond picture over a flat grid that walls stop bodies on), or from the side (a row of rooms with gravity).");
                gui::radioButton("Top-down", &s.viewPick, 0);
                gui::sameLine();
                gui::radioButton("Isometric", &s.viewPick, 1);
                gui::sameLine();
                gui::radioButton("Side-scroller", &s.viewPick, 2);
                ui::prop("Rooms", "How many rooms you want (2 to 80). Fewer when they do not fit.");
                gui::inputInt("##dungeonRooms", &d.rooms, 1, 5);
                ui::prop("Width", "How many tiles across the dungeon is (16 to 256).");
                gui::inputInt("##dungeonWidth", &d.width, 1, 8);
                ui::prop("Height", "How many tiles down the dungeon is (16 to 256).");
                gui::inputInt("##dungeonHeight", &d.height, 1, 8);
                ui::prop("Enemies per room", "How many enemies stand in each room. The room you start in has none.");
                gui::inputInt("##dungeonEnemies", &d.enemiesPerRoom, 1, 2);
                ui::prop("Coins", "How many coins to scatter, each in a different room.");
                gui::inputInt("##dungeonCoins", &d.coins, 1, 5);
                ui::prop("Floor tile", "The tile number drawn where you can walk. Click a tile in the palette above, then press Floor = picked tile.");
                gui::inputInt("##dungeonFloor", &d.floorTile, 1, 10);
                ui::prop("Wall tile", "The tile number drawn for rock and walls (solid). Click a tile in the palette above, then press Wall = picked tile.");
                gui::inputInt("##dungeonWall", &d.wallTile, 1, 10);
                ui::prop("Pixels per tile", "How many screen pixels one tile is drawn as. 0 fits the whole dungeon in the view. A tile picture of 64 pixels at 64 here is drawn exactly 1 to 1 (32 or 128 are exact halves and doubles): lines stay clean.");
                int ppu = int(t->pixelsPerUnit());
                if (gui::inputInt("##dungeonPpu", &ppu, 8, 32)) t->setPixelsPerUnit(float(std::clamp(ppu, 0, 512)));
                ui::prop("Floor colour", "The colour the floor tile is drawn in. A light colour, so you can tell walls from floor at a glance. Press Make dungeon to apply.");
                ui::colourEdit3("##dungeonFloorColour", &d.floorColour.x);
                ui::prop("Wall colour", "The colour the wall tile is drawn in. A dark colour: walls and floor differ in colour and in brightness, so they can be told apart even without colour. Press Make dungeon to apply.");
                ui::colourEdit3("##dungeonWallColour", &d.wallColour.x);
                if (const float apart = colour::worstContrast(d.floorColour, d.wallColour); apart < 3.0f)
                    ui::hintf("Floor and wall look alike to some people (contrast %.1f, 3 or more is safe, with red-green and blue-yellow colour blindness counted). Make one lighter or one darker.", double(apart));
                ui::endProps();
            }
            if (ui::button(tb::Refresh, "New seed", "Pick another seed at random.")) d.seed = int((uint32_t(d.seed) * 1664525u + 1013904223u) % 100000u) + 1;
            ui::sameLineIfFits(fs * 14.0f);
            if (ui::button(tb::Check, "Floor = picked tile", "Use the tile you clicked in the palette for the floor.")) d.floorTile = m_twodTile;
            ui::sameLineIfFits(fs * 14.0f);
            if (ui::button(tb::Check, "Wall = picked tile", "Use the tile you clicked in the palette for the walls.")) d.wallTile = m_twodTile;
            if (ui::button(tb::FolderPlus, "Make dungeon", "Make the dungeon in a tilemap of this name (a new one, or the old one replaced). One undo step. Save keeps it in the project.")) {
                std::string err;
                d.name = s.dungeonName;
                d.view = s.viewPick == 1 ? "isometric" : s.viewPick == 2 ? "side-scroller" : "top-down";
                const std::string name = d.name;
                const ScriptTwoD::DungeonSnapshot before = t->snapshotProjectDungeon(name);
                ScriptTwoD::ProjectDungeon made = d;
                if (t->makeProjectDungeon(made, &err)) {
                    changed = true;
                    s.dungeonBad = false;
                    char text[200];
                    std::snprintf(text, sizeof text, "Made %s: %zu rooms, %zu enemies, %zu coins. You start at %d, %d and the exit is at %d, %d. Paint on it, then Save.", name.c_str(), made.roomList.size(),
                                  made.enemies.size(), made.coinCells.size(), made.start.x, made.start.y, made.exit.x, made.exit.y);
                    s.dungeonMsg = text;
                    for (const ScriptTwoD::MapInfo& m : t->mapInfos())
                        if (t->projectMapName(m.id) == name) {
                            m_twodMap = m.id;
                            m_twodFitted = false;
                        }
                    auto after = std::make_shared<ScriptTwoD::DungeonSnapshot>(t->snapshotProjectDungeon(name));
                    pushUnsaved({ "2D: make dungeon " + name,
                                  [this, name, before] {
                                      if (ScriptTwoD* tw = scriptTwoD()) tw->restoreProjectDungeon(name, before);
                                  },
                                  [this, name, after] {
                                      if (ScriptTwoD* tw = scriptTwoD()) tw->restoreProjectDungeon(name, *after);
                                  } }, &m_twodUnsaved);
                } else {
                    s.dungeonBad = true;
                    s.dungeonMsg = err;
                }
            }
            if (!s.dungeonMsg.empty()) ui::message(s.dungeonBad ? ui::Colour::Warn : ui::Colour::Good, s.dungeonMsg.c_str());
        }
        ui::endSection();
    }
    return changed;
}

} // namespace khy
