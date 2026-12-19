// The Project panel's file browser beyond the tree (Kees 2026-11-25: "in most editors you can make the icons bigger and/or show
// them as thumbnails ... by hovering over it you get a preview of what that file is ... if you click on it you see it in the
// Inspector, you should be able to easily drag it into the scene ... and its own right menu"):
//   - Tiles: the open folder as a grid of thumbnails (pictures as themselves, models rendered, other files by their icon), with a
//     size slider, like Unity's Project window and Godot's FileSystem dock in thumbnail mode.
//   Credit: idea only (the look of Unity's Project window and Godot's FileSystem dock, https://docs.godotengine.org); no code taken.
//   - A hover preview for every file: the picture, the model, a script's or text file's first lines, a sound's length.
//   - A click shows the file in the Inspector: a bigger preview, what it is, and what can be done with it.
//   - Models and prefabs drag into the scene view (the Assets view's drop: they land where they are let go).
//   - Right-click: what fits the kind of file (place, open, play, copy the path).
//
// Learned from, written anew (nothing copied): Godot's FileSystem dock (docs.godotengine.org, "Using the FileSystem dock")
// and Unity's Project window (docs.unity3d.com/Manual/ProjectView.html): thumbnails with a size slider, a preview on
// hover, the Inspector on a picked file, drag into the scene.
#include "khy/modules/EditorModule.h"
#include "khy/Video.h"
#include "khy/Isolation.h"
#include "khy/AssetIds.h"
#include "khy/EditorShell.h"

#include "../ProjectList.h"
#include "EditorCode.h"
#include "EditorWindows.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/ModelAsset.h"
#include "khy/Platform.h"
#include "khy/Window.h"
#include "khy/Application.h"
#include "khy/UiProbe.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/ThumbnailModule.h"
#include "khy/DevTools.h"
#include "khy/EditorGraph.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;

// The picture's size in pixels (EditorTwoDTools.cpp, where stb_image is); false when it can't be read.
bool editorImageSize(const std::string& path, int& width, int& height);

namespace {

constexpr const char* kAssetPayload = "KHY_ASSET"; // the Assets view's drop into the scene (EditorBuilderUi.cpp)

std::string lowerExt(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return e;
}

bool endsWith(const std::string& s, const char* tail) {
    const size_t n = std::char_traits<char>::length(tail);
    return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

} // namespace

// What a file is, for the browser: "folder", "picture", "model", "animation", "sound", "video", "script", "scene", "prefab", "text",
// or "file".
std::string EditorModule::fileKind(const std::string& path) const {
    std::error_code ec;
    if (fs::is_directory(path, ec)) return "folder";
    const std::string name = fs::path(path).filename().string();
    if (endsWith(name, ".scene.json") || endsWith(name, ".scene.yml") || endsWith(name, ".scene.yaml")) return "scene";
    if (endsWith(name, ".prefab.json")) return "prefab";
    if (endsWith(name, ".level.json")) return "level";
    const std::string k = projects::kindOf(path);
    const std::string ext = lowerExt(path);
    if (k == "textures") return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" ? "picture" : "texture";
    if (k == "models") return "model";
    if (k == "animations") return "animation";
    if (k == "sounds") return "sound";
    if (k == "videos") return "video";
    if (k == "scripts") return "script";
    if (k == "data" || k == "docs" || k == "code" || k == "ui" || k == "shaders" || k == "build") return "text";
    return "file";
}

// A file with a body to look at: a model, or an animation file that carries its character's mesh too (UAL's FBX: the
// mannequin and its clips). Kees 10 Dec (G547): a UAL FBX picked in Project showed nothing, because a file in an
// animations/ folder counts as an animation.
static bool hasBody(const std::string& kind, const std::string& path) {
    if (kind == "model") return true;
    if (kind != "animation") return false;
    std::string e = fs::path(path).extension().string();
    for (char& c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e == ".fbx" || e == ".glb" || e == ".gltf";
}

// The first lines of a text file, for its preview (kept per file until the files are read again).
const std::vector<std::string>& EditorModule::fileHead(const std::string& path) {
    static std::map<std::string, std::vector<std::string>> cache;
    static uint32_t seen = 0;
    if (seen != m_projectFilesSerial) {
        seen = m_projectFilesSerial;
        cache.clear();
    }
    auto it = cache.find(path);
    if (it != cache.end()) return it->second;
    std::vector<std::string> lines;
    std::ifstream in(path);
    std::string line;
    while (lines.size() < 14 && std::getline(in, line)) {
        if (line.size() > 90) line = line.substr(0, 87) + "...";
        for (char& c : line)
            if (c == '\t') c = ' ';
        lines.push_back(line);
    }
    return cache.emplace(path, std::move(lines)).first->second;
}

// What the scene view's drop places for this file ("" when it can't be placed): a model by its path in the game's folder,
// a prefab by its name.
std::string EditorModule::filePlaceable(const std::string& path) const {
    const std::string kind = fileKind(path);
    if (kind == "prefab") {
        std::string n = fs::path(path).filename().string();
        return "prefab:" + n.substr(0, n.size() - std::char_traits<char>::length(".prefab.json"));
    }
    if (kind != "model") return {};
    std::error_code ec;
    const fs::path rel = fs::relative(path, fileProjectRoot(), ec);
    if (ec || rel.empty() || rel.string().rfind("..", 0) == 0) return {};
    return rel.generic_string();
}

// The picture of a file, drawn into [lo, hi] keeping its shape: a picture as itself, a model as its thumbnail, else its icon.
// True when a picture was drawn (not just the icon).
bool EditorModule::filePicture(const std::string& path, glm::vec2 lo, glm::vec2 hi, ui::Icon fallback, uint32_t tint) {
    gui::DrawList dl = gui::windowDrawList();
    const std::string kind = fileKind(path);
    const glm::vec2 box = hi - lo;
    auto fit = [&](float w, float h, glm::vec2& a, glm::vec2& b) {
        const float s = std::min(box.x / std::max(w, 1.0f), box.y / std::max(h, 1.0f));
        const glm::vec2 size(std::floor(w * s), std::floor(h * s));
        a = lo + (box - size) * 0.5f;
        b = a + size;
    };
    if (kind == "picture") {
        if (const gui::TextureId tex = gui::imageFile(path)) {
            int w = 1, h = 1;
            if (!editorImageSize(path, w, h)) w = h = 1;
            glm::vec2 a, b;
            fit(float(w), float(h), a, b);
            dl.addRectFilled(a, b, ui::rgba(40, 40, 48, 255)); // under see-through pixels
            dl.addImage(tex, a, b);
            return true;
        }
    } else if (hasBody(kind, path)) {
        if (auto* thumbs = m_app ? m_app->getModule<ThumbnailModule>() : nullptr) {
            const ThumbnailModule::View v = thumbs->get(path, "game", [] { return ModelLoadOptions{}; });
            if (v.state == ThumbnailModule::State::Ready && v.texture) {
                glm::vec2 a, b;
                fit(1.0f, 1.0f, a, b);
                dl.addImage(v.texture, a, b, v.uv0, v.uv1);
                return true;
            }
        }
    }
    // Its icon, as big as the box allows.
    const float size = std::min(box.x, box.y) * 0.6f;
    gui::Font* font = ui::fontFor(fallback.set);
    const auto glyph = ui::utf8(fallback);
    const glm::vec2 g = gui::fontTextSize(font, size, glyph.s);
    dl.addText(font, size, lo + (box - g) * 0.5f, tint, glyph.s);
    return false;
}

// The hover preview: called right after the file's row or tile, while the mouse rests on it.
void EditorModule::fileHoverPreview(const std::string& path) {
    if (!gui::isItemHovered(gui::HoveredFlags::DelayNormal)) return;
    const std::string kind = fileKind(path);
    if (kind == "folder") return;
    if (!gui::beginTooltip()) return;
    const float fs = gui::fontSize();
    gui::separator(); // under the name and what a click does (ui::explain's part of the same tooltip)
    if (kind == "picture" || hasBody(kind, path)) {
        const glm::vec2 at = gui::cursorScreenPos();
        const float side = fs * 12.0f;
        gui::dummy(glm::vec2(side, side));
        filePicture(path, at, at + glm::vec2(side), tb::File, gui::colorU32(gui::StyleColor::Text));
        if (kind == "picture") {
            int w = 0, h = 0;
            if (editorImageSize(path, w, h)) gui::textDisabled("%d x %d pixels", w, h);
        }
    } else if (lowerExt(path) == ".mtl") {
        gui::textDisabled("Materials for .obj models. Click it to see each one on a ball, with its values, in the Inspector.");
    } else if (kind == "script" || kind == "text" || kind == "scene" || kind == "prefab" || kind == "level") {
        codeBadge(path);
        ui::pushFont(ui::font(ui::Font::Code));
        codeLines(path, fileHead(path));
        gui::popFont();
    } else if (kind == "sound") {
        gui::textDisabled("A sound. Double-click or right-click > Play to hear it.");
    } else if (kind == "video") {
        gui::textDisabled("A video. Double-click or right-click > Play to watch it.");
    }
    gui::endTooltip();
}

// A model or prefab file dragged out of the Project panel: dropped on the scene view it is placed there.
void EditorModule::fileDragSource(const std::string& path) {
    if (!gui::isItemActive()) return; // a drag starts only from a pressed row: no file kind worked out for every row every frame (pf6d)
    const std::string q = filePlaceable(path);
    if (q.empty() || !gui::beginDragDropSource()) return;
    gui::setDragDropPayload(kAssetPayload, q.data(), q.size());
    gui::text("Place %s", fs::path(path).filename().string().c_str());
    gui::textDisabled("Let go over the scene view");
    gui::endDragDropSource();
}

// The file's right-click menu: what fits its kind, then the path.
void EditorModule::fileMenuItems(const std::string& path) {
    const std::string kind = fileKind(path);
    const std::string q = filePlaceable(path);
    if (!q.empty() && ui::menuItem(tb::Cube, "Place in Scene", nullptr, false, "Puts a copy in the middle of the scene view. Dragging it onto the scene view puts it where you let go."))
        placeAtViewCentre(q);
    if (kind == "model" && ui::menuItem(tb::Box, "Show in Assets", nullptr, false, "Opens the Assets view on this model: its axes, grips and what it is for."))
        openByKind(path);
    if (kind == "model" && ui::menuItem(tb::Palette, "Edit materials", nullptr, false,
                                        "Opens the Material Editor on this model's materials: every value, live, kept in model_materials.json "
                                        "(the file itself is not changed).") &&
        !editMaterialsOfFile(path)) {
        m_status = "Can't load " + path + " to edit its materials (Output says why).";
        m_statusUntil = float(gui::time()) + 6.0f;
    }
    if (kind == "sound" && ui::menuItem(tb::PlayerPlay, "Play", nullptr, false, "Plays the sound once, here in the editor.")) previewSound(path);
    if (kind == "video" && ui::menuItem(tb::PlayerPlay, "Play##video", nullptr, false, "Opens the video player on it: its pictures and sound.")) previewVideo(path);
    if (kind == "picture" && ui::menuItem(tb::Photo, "Show in Inspector", nullptr, false, "Shows the picture big in the Inspector, with its size."))
        inspectFile(path);
    // A scene file of this game: open it as the scene, in the current tab or a new one (Kees 19 Dec 16:21 NL).
    if (const std::string scene = projectSceneOf(path); !scene.empty()) {
        if (ui::menuItem(tb::Map, "Open", nullptr, false, "Opens this scene in the Scene view's current tab (asks to save the open one's changes first)."))
            openSceneIn(scene, false);
        if (ui::menuItem(tb::LayoutNavbar, "Open in New Tab", nullptr, false, "Opens this scene in a tab of its own over the Scene view."))
            openSceneIn(scene, true);
    }
    if (kind == "level" && ui::menuItem(tb::LayoutDashboard, "Open in Level Panel", nullptr, false,
                                        "Opens the blockout level in the Level panel: its boxes and things in four views, to change and save."))
        openByKind(path);
    if (kind == "script" && ui::menuItem(tb::Code, "Open Script", nullptr, false, "Opens it in the Code view to read and change; it runs again when you save."))
        openCode(path);
    if ((kind == "text" || kind == "scene" || kind == "prefab" || kind == "level" || kind == "file") &&
        ui::menuItem(tb::FileArrowRight, "Open in Code Editor", nullptr, false, "Opens the file's text in the Code tab: edit it and save."))
        openCode(path);
    if (editor::mayHoldGraphs(path) &&
        ui::menuItem(tb::GitFork, "Open in Node Graph", nullptr, false, "Show the file's graphs (a scene's level graph and recipes, a block's recipe) in the Node Graph tab."))
        openGraph(path);
    gui::separator();
    if (ui::menuItem(tb::InfoCircle, "Show in Inspector", nullptr, false, "Shows what the file is in the Inspector, with a preview.") && kind != "picture") inspectFile(path);
    if (ui::menuItem(tb::Copy, "Copy Path", nullptr, false, "Copies the file's path inside the game (assets/...), as scripts name it.")) {
        std::error_code ec;
        const fs::path rel = fs::relative(path, fileProjectRoot(), ec);
        gui::setClipboardText((ec || rel.empty() ? fs::path(path) : rel).generic_string().c_str());
    }
    if (ui::menuItem(tb::Pencil, "Rename...", "F2", false, "A new name for the file; its .meta note moves along. One undo step.")) {
        m_fileRename = path;
        m_filePopup = "renameFile";
    }
    if (ui::menuItem(tb::Files, "Duplicate", nullptr, false, "A copy of the file beside it (\"name copy.ext\"). One undo step."))
        duplicateInProject(path);
    gui::separator();
    if (ui::menuItem(tb::Trash, "Delete...", "Del", false, "Delete the file: it asks first, then moves it to the game's bin (.khy/trash), "
                                                           "and Ctrl+Z puts it back.")) {
        m_fileDelete = path;
        m_filePopup = "deleteFile";
    }
}

// G100: a beginner can take a file out of the game from the editor. Not destroyed: moved to <project>/.khy/trash/<time>/,
// one undo step (Ctrl+Z moves it back), and the Files list shows the change at once.
void EditorModule::deleteFileToTrash(const std::string& path) {
    const fs::path project = fileProjectRoot();
    std::string why;
    char stamp[32];
    const std::time_t now = std::time(nullptr); // determinism: ok (the trashed file's name stamp, not game time)
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
    const fs::path trashed = editor::moveToTrash(project, path, stamp, &why);
    std::error_code ec;
    const std::string rel = fs::relative(path, project, ec).generic_string();
    if (trashed.empty()) {
        m_status = "Not deleted: " + why;
        m_statusUntil = float(gui::time()) + 8.0f;
        return;
    }
    ++m_projectFilesSerial;
    if (m_fileSelected == path) m_fileSelected.clear();
    if (m_inspectFile == path) m_inspectFile.clear();
    m_status = "Deleted " + rel + ": it is in the game's bin (.khy/trash). Ctrl+Z puts it back.";
    m_statusUntil = float(gui::time()) + 8.0f;
    log::get(name())->info("deleted {} (moved to {})", path, trashed.string());
    m_undo.push({ "Delete " + rel,
                  [this, trashed, path, rel] {
                      std::string w;
                      if (editor::restoreFromTrash(trashed, path, &w)) {
                          ++m_projectFilesSerial;
                          m_fileSelected = path;
                          m_status = "Put back " + rel + ".";
                      } else {
                          m_status = "Could not put back " + rel + ": " + w;
                      }
                      m_statusUntil = float(gui::time()) + 6.0f;
                  },
                  [this, trashed, path, rel] {
                      std::error_code e;
                      khy::isolation::makeFolders(trashed.parent_path(), e);
                      if (khy::isolation::rename(path, trashed, e)) {
                          ++m_projectFilesSerial;
                          m_status = "Deleted " + rel + " again (in the game's bin).";
                      } else {
                          m_status = "Could not delete " + rel + " again: " + e.message();
                      }
                      m_statusUntil = float(gui::time()) + 6.0f;
                  } });
}

// F2 or right-click > Rename in the Files panel (Kees 2026-11-26: a double-click opens, renaming is F2 or the menu).
// The file's .meta note goes along so its asset id stays; one undo step puts the old name back.
void EditorModule::renameFile(const std::string& path, const std::string& newName) {
    const fs::path from = path, to = from.parent_path() / newName;
    std::error_code ec;
    const auto moveBoth = [](const fs::path& a, const fs::path& b, std::error_code& e) {
        if (!khy::isolation::rename(a, b, e)) return false;
        std::error_code m;
        if (fs::exists(assetids::sidecarOf(a), m)) khy::isolation::rename(assetids::sidecarOf(a), assetids::sidecarOf(b), m);
        return true;
    };
    if (newName.empty() || newName.find_first_of("/\\") != std::string::npos || newName == "." || newName == "..") {
        m_status = "Not renamed: a name without / or \\.";
    } else if (fs::exists(to, ec)) {
        m_status = "Not renamed: " + newName + " is already there.";
    } else if (!moveBoth(from, to, ec)) {
        m_status = "Not renamed: " + ec.message();
    } else {
        ++m_projectFilesSerial;
        if (m_fileSelected == path) m_fileSelected = to.string();
        if (m_inspectFile == path) m_inspectFile = to.string();
        m_status = "Renamed " + from.filename().string() + " to " + newName + ". Ctrl+Z puts the old name back.";
        log::get(name())->info("renamed {} to {}", path, to.string());
        m_undo.push({ "Rename " + from.filename().string(),
                      [this, from, to, moveBoth] {
                          std::error_code e;
                          if (moveBoth(to, from, e)) { ++m_projectFilesSerial; m_fileSelected = from.string(); }
                      },
                      [this, from, to, moveBoth] {
                          std::error_code e;
                          if (moveBoth(from, to, e)) { ++m_projectFilesSerial; m_fileSelected = to.string(); }
                      } });
    }
    m_statusUntil = float(gui::time()) + 6.0f;
}

// A folder's right-click menu (b55 sweep: folders and the empty space had none). Every entry has its icon.
// On the empty space (onRow false) it is for the folder shown, without what only a picked folder takes (tester 19 Dec on
// 5f6dd2289: Rename was offered there with nothing picked); a folder's row has its name on top, Duplicate and Delete.
void EditorModule::folderMenuItems(const std::string& dir, bool onRow) {
    std::error_code ec;
    const fs::path rel = fs::relative(dir, fileProjectRoot(), ec);
    const bool gameFolder = ec || rel.empty() || rel == ".";
    const std::string shown = gameFolder ? std::string("the game's folder") : rel.generic_string() + "/";
    if (onRow) {
        gui::textDisabled("%s", gameFolder ? "The game's folder" : rel.generic_string().c_str());
        gui::separator();
    }
    if (ui::menuItem(tb::FolderPlus, "New Folder...", nullptr, false, ("Make a folder inside " + shown + ".").c_str())) {
        m_newFolder[0] = 0;
        m_newFolderIn = dir;
        m_newScriptProblem.clear();
        m_filePopup = "newFolder";
    }
    if (onRow && !gameFolder &&
        ui::menuItem(tb::Pencil, "Rename...", nullptr, false, "A new name for the folder: everything in it moves along. One undo step.")) {
        m_fileRename = dir;
        m_filePopup = "renameFile";
    }
    if (onRow && !gameFolder &&
        ui::menuItem(tb::Copy, "Duplicate", nullptr, false, "A copy of the folder and everything in it beside it (\"name copy\"). One undo step."))
        duplicateInProject(dir);
    if (ui::menuItem(tb::FilePlus, "New Script...", nullptr, false, "Make a Lua script in the game's scripts/ folder (every script there runs when the game starts) and open it.")) {
        m_newScript[0] = 0;
        m_newScriptProblem.clear();
        m_filePopup = "newScript";
    }
    if (ui::menuItem(tb::Download, "Import Files...", nullptr, false,
                     "Copy models, textures or sounds from this computer into the game: models go to assets/models, pictures to "
                     "assets/textures, sounds to assets/sounds. Dropping files on the window does the same."))
        m_app->window().openFileDialog({}, true, [this](const std::vector<std::string>& files) {
            for (const std::string& f : files) queueImport(f);
        });
    gui::separator();
    if (ui::menuItem(tb::LayoutGrid, "Show as Tiles", nullptr, false, "Show this folder's files as tiles, with pictures and models as themselves.")) {
        m_fileTilesView = true;
        m_fileFolder = dir;
    }
    if (ui::menuItem(tb::ExternalLink, "Open in File Manager", nullptr, false, "Open this folder in the computer's own file manager.")) {
        std::string why;
        if (!platform::openUrl(dir, &why)) {
            m_status = "Couldn't open the folder: " + why;
            m_statusUntil = float(gui::time()) + 6.0f;
        }
    }
    if (ui::menuItem(tb::Copy, "Copy Path", nullptr, false, "Copies the folder's path inside the game (assets/models, ...), as scripts name it."))
        gui::setClipboardText((ec || rel.empty() ? fs::path(dir) : rel).generic_string().c_str());
    if (onRow && !gameFolder) {
        gui::separator();
        if (ui::menuItem(tb::Trash, "Delete...", "Del", false, "Delete the folder and everything in it: it asks first, then moves it to the game's bin "
                                                               "(.khy/trash), and Ctrl+Z puts it back.")) {
            m_fileDelete = dir;
            m_filePopup = "deleteFile";
        }
    }
}

void EditorModule::duplicateInProject(const std::string& path) {
    const fs::path from = path;
    std::error_code ec;
    const bool folder = fs::is_directory(from, ec);
    // "name copy", then "name copy 2" ...: beside it, with the extension kept for a file.
    const std::string stem = folder ? from.filename().string() : from.stem().string(), ext = folder ? std::string() : from.extension().string();
    fs::path to = from.parent_path() / (stem + " copy" + ext);
    for (int n = 2; fs::exists(to, ec) && n < 1000; ++n) to = from.parent_path() / (stem + " copy " + std::to_string(n) + ext);
    bool ok = true;
    if (folder) {
        ok = khy::isolation::makeFolders(to, ec) || !ec;
        for (auto it = fs::recursive_directory_iterator(from, ec); ok && !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const fs::path target = to / fs::relative(it->path(), from, ec);
            ok = it->is_directory(ec) ? (khy::isolation::makeFolders(target, ec) || !ec) : khy::isolation::copyFile(it->path(), target, ec);
        }
    } else {
        ok = khy::isolation::copyFile(from, to, ec);
    }
    if (!ok || ec) {
        m_status = "Not duplicated: " + (ec ? ec.message() : std::string("a write was refused"));
        m_statusUntil = float(gui::time()) + 6.0f;
        return;
    }
    ++m_projectFilesSerial;
    m_fileSelected = to.string();
    const fs::path project = fileProjectRoot();
    const std::string name = to.filename().string();
    m_status = "Made " + name + ". Ctrl+Z takes it away.";
    m_statusUntil = float(gui::time()) + 6.0f;
    // Undo moves the copy to the game's bin (nothing is destroyed); redo puts it back.
    auto binned = std::make_shared<fs::path>();
    m_undo.push({ "Duplicate " + from.filename().string(),
                  [this, project, to, binned] {
                      std::string why;
                      char stamp[40];
                      const std::time_t now = std::time(nullptr); // determinism: ok (the bin folder's name, not game time)
                      std::strftime(stamp, sizeof stamp, "copy-%Y%m%d-%H%M%S", std::localtime(&now));
                      *binned = editor::moveToTrash(project, to, stamp, &why);
                      ++m_projectFilesSerial;
                  },
                  [this, to, binned] {
                      std::string why;
                      if (!binned->empty() && editor::restoreFromTrash(*binned, to, &why)) ++m_projectFilesSerial;
                  } });
}

void EditorModule::inspectFile(const std::string& path) {
    m_inspectFile = path;
    m_hasSelection = false; // the Inspector shows the file now (like picking a file in Unity's Project window)
    m_inspectGroup.clear();
    m_inspectorFor = InspectorFor::Scene; // a bone, state or fix picked in a panel before gives way to the file (pass 2026-11-29)
    if (!m_showInspector) m_showInspector = true;
    focusWindow(editor_windows::kInspector);
    // A model picked here is the Asset panel's model too (G547: it said "No model picked" beside a picked FBX).
    if (hasBody(fileKind(path), path)) {
        m_assetPicked = filePlaceable(path); // "" for an animation file: shown, but not placed as a prop
        m_assetPickedPath = fs::path(path).lexically_normal().generic_string();
        m_assetPickedPack.clear();
    }
}

// The Inspector on a file picked in the Project panel: a big preview, what it is, and its buttons.
// A model in a small studio that turns with the mouse (Kees 2026-12-06: "in the preview I should be able to rotate it
// with the mouse"): as wide as the panel, square, at most `maxFonts` font sizes tall. Drag turns it round and tips it,
// a double-click shows its front again; a model with no picture says why.
void EditorModule::turnPreview(const std::string& path, const std::function<ModelLoadOptions()>& options, float maxFonts) {
    const float fs = gui::fontSize();
    const float avail = std::max(fs * 4.0f, gui::contentRegionAvail().x);
    const float side = std::min(avail, fs * maxFonts);
    const glm::vec2 frameAt = gui::cursorScreenPos();
    const glm::vec2 frameEnd = frameAt + glm::vec2(avail, side);
    gui::invisibleButton("##turnPreview", glm::vec2(avail, side));
    if (m_previewPath != path) {
        m_previewPath = path;
        m_previewYaw = m_previewPitch = 0.0f;
    }
    if (gui::isItemActive()) {
        m_previewYaw += gui::mouseDelta().x * 0.6f;
        m_previewPitch = std::clamp(m_previewPitch + gui::mouseDelta().y * 0.6f, -80.0f, 80.0f);
    }
    if (gui::isItemHovered() && gui::isMouseDoubleClicked(MouseButton::Left)) m_previewYaw = m_previewPitch = 0.0f;
    if (gui::isItemHovered() || gui::isItemActive()) gui::setMouseCursor(gui::Cursor::ResizeAll);
    ui::explain("Preview", "The model in a small studio. Drag to turn it round and tip it; double-click shows its front again.");
    gui::DrawList dl = gui::windowDrawList();
    const float round = fs * 0.3f;
    dl.addRectFilled(frameAt, frameEnd, ui::colour(ui::Colour::Night, 0.6f), round);
    const glm::vec2 at = frameAt + glm::vec2((avail - side) * 0.5f, 0.0f);
    auto* thumbs = m_app ? m_app->getModule<ThumbnailModule>() : nullptr;
    const ThumbnailModule::View turned = thumbs ? thumbs->turntable(path, options, m_previewYaw, m_previewPitch) : ThumbnailModule::View{};
    if (turned.state == ThumbnailModule::State::Ready && turned.texture) dl.addImage(turned.texture, at, at + glm::vec2(side), turned.uv0, turned.uv1);
    else filePicture(path, at, at + glm::vec2(side), tb::Cube, gui::colorU32(gui::StyleColor::Text));
    dl.addRect(frameAt, frameEnd, ui::colour(ui::Colour::Slate), round, 1.0f);
    if ((turned.state == ThumbnailModule::State::Failed || turned.state == ThumbnailModule::State::NoMesh) && turned.error) {
        gui::pushTextWrapPos(0.0f);
        ui::message(turned.state == ThumbnailModule::State::Failed ? ui::Colour::Bad : ui::Colour::Warn, ("No picture of it: " + *turned.error).c_str());
        gui::popTextWrapPos();
    }
}

bool EditorModule::fileInspector() {
    m_fileInspectorFocused = !m_inspectFile.empty() && m_inspectFile == m_fileSelected && gui::isWindowFocused(gui::FocusedFlags::ChildWindows);
    if (m_inspectFile.empty()) return false;
    std::error_code ec;
    if (!fs::exists(m_inspectFile, ec)) {
        m_inspectFile.clear();
        return false;
    }
    const std::string& path = m_inspectFile;
    const std::string kind = fileKind(path);
    const float fs = gui::fontSize();
    const fs::path rel = fs::relative(path, fileProjectRoot(), ec);
    ui::heading(kind == "picture" ? tb::Photo : kind == "model" ? tb::Cube : kind == "sound" ? tb::Volume : kind == "video" ? tb::Movie : kind == "script" ? tb::FileCode : tb::File,
                fs::path(path).filename().string().c_str());
    const auto bytes = fs::file_size(path, ec);
    const std::string size = ec ? std::string() : bytes < 1024 ? std::to_string(bytes) + " bytes" : std::to_string((bytes + 512) / 1024) + " kB";
    gui::textDisabled("%s, %s", rel.empty() ? path.c_str() : rel.generic_string().c_str(), size.c_str());
    ui::explain("Where it is", "Its place inside the game's folder: scripts name it so (models.load, audio.play, ...).");
    const char* what = kind == "picture"   ? "A picture: a tile sheet, a texture or a menu image."
                       : kind == "texture" ? "A texture for models, in a GPU format."
                       : kind == "model"   ? "A 3D model. Drag it onto the scene view, or press Place in Scene."
                       : kind == "animation" ? "An animation file: moves for a character's bones. Give it to a character in the Animation view."
                       : kind == "sound"   ? "A sound. Play hears it here; a Sound component or audio.play in a script plays it in the game."
                       : kind == "video"   ? (lowerExt(path) == ".webm" ? "A video. Play opens the video player; AV1 WebM is what the engine plays."
                                                                        : "A video. The game plays AV1 WebM; Encode to AV1 below makes a copy that it plays.")
                       : kind == "script"  ? "A Lua script: it runs when the game starts, and again each time you save it."
                       : kind == "scene"   ? "A scene: a level's placed models, lights and spawn point."
                       : kind == "level"   ? "A level: its rooms, walls and spots drawn as shapes in the Level panel. The game's scripts build the world "
                                             "from it (a script names it, as arena.lua reads levels/arena.level.json). Open in Level shows and changes it."
                       : kind == "prefab"  ? "A prefab: a model with its parts (collider, sound, script) to place many times."
                       : lowerExt(path) == ".mtl" ? "A material library: the looks an .obj model names (mtllib). Each is shown on a ball below."
                                           : "A file of the game.";
    gui::pushTextWrapPos(0.0f);
    gui::textUnformatted(what);
    gui::popTextWrapPos();
    ui::gap();
    if (kind == "model") {
        turnPreview(path, [] { return ModelLoadOptions{}; });
        ui::gap();
        modelDetails(path);
    } else if (kind == "picture") {
        // As wide as the panel, centred, in a frame that shows the area it takes (E1, Kees's b68 review): a picture keeps
        // its shape (its width to height) and grows no taller than about half a 1080p panel.
        int w = 0, h = 0;
        const bool sized = editorImageSize(path, w, h) && w > 0 && h > 0;
        const float avail = std::max(fs * 4.0f, gui::contentRegionAvail().x);
        const float maxH = fs * 24.0f;
        glm::vec2 box(avail, sized ? avail * float(h) / float(w) : avail);
        if (box.y > maxH) box = glm::vec2(box.x * maxH / box.y, maxH);
        const glm::vec2 frameAt = gui::cursorScreenPos();
        const glm::vec2 frameEnd = frameAt + glm::vec2(avail, box.y);
        gui::dummy(glm::vec2(avail, box.y));
        ui::explain("Preview", "The picture as it is in the file, fitted to the panel.");
        gui::DrawList dl = gui::windowDrawList();
        const float round = fs * 0.3f;
        dl.addRectFilled(frameAt, frameEnd, ui::colour(ui::Colour::Night, 0.6f), round);
        const glm::vec2 at = frameAt + glm::vec2((avail - box.x) * 0.5f, 0.0f);
        filePicture(path, at, at + box, tb::File, gui::colorU32(gui::StyleColor::Text));
        dl.addRect(frameAt, frameEnd, ui::colour(ui::Colour::Slate), round, 1.0f);
        if (sized) gui::textDisabled("%d x %d pixels", w, h);
        ui::gap();
        pictureDetails(path);
    } else if (kind == "sound") {
        soundPlayer(path);
        ui::gap();
        soundDetails(path);
    } else if (kind == "texture") {
        pictureDetails(path);
    } else if (kind == "animation") {
        if (hasBody(kind, path)) {
            turnPreview(path, [] { return ModelLoadOptions{}; });
            ui::gap();
        }
        modelDetails(path);
    } else if (kind == "video") {
        videoDetails(path);
    } else if (lowerExt(path) == ".mtl") {
        mtlDetails(path);
    } else if (kind == "script" || kind == "text" || kind == "scene" || kind == "prefab" || kind == "level") {
        codeBadge(path); // what kind of text it is, so it reads as code (Kees 2026-12-06)
        gui::pushStyleColor(gui::StyleColor::ChildBg, codeBackground());
        gui::beginChild("##fileHead", glm::vec2(0.0f, fs * 16.0f), gui::ChildFlags::Borders, gui::WindowFlags::HorizontalScrollbar);
        ui::pushFont(ui::font(ui::Font::Code));
        codeLines(path, fileHead(path));
        gui::popFont();
        gui::endChild();
        gui::popStyleColor();
        ui::explain("First lines", "The start of the file. Open it to read and change all of it.");
    }
    ui::gap();
    // The file's actions on one row, side by side (E2, Kees's b68 review), wrapping when the panel is narrow.
    const std::string q = filePlaceable(path);
    bool first = true;
    auto next = [&first](const char* label) {
        if (!first) {
            const float w = gui::calcTextSize(label).x + gui::fontSize() * 3.0f;
            if (gui::contentRegionAvail().x > w + gui::fontSize() * 8.0f) gui::sameLine();
        }
        first = false;
        return true;
    };
    if (!q.empty() && next("Place in Scene") && ui::button(tb::Cube, "Place in Scene##fileInspect", "Puts a copy in the middle of the scene view.")) placeAtViewCentre(q);
    if ((kind == "model" || kind == "picture" || kind == "animation") && next("Show in Assets") &&
        ui::button(tb::Box, "Show in Assets##fileInspect", "Opens the Assets view with this file picked and outlined."))
        openByKind(path);
    if (kind == "level" && next("Open in Level") &&
        ui::button(tb::LayoutDashboard, "Open in Level##fileInspect", "Opens it in the Level panel: its shapes in four views, to change and Save (double-click does it too)."))
        openByKind(path);
    if (kind == "video" && lowerExt(path) == ".webm" && next("Play") && ui::button(tb::PlayerPlay, "Play##fileInspectVideo", "Opens the video player on it: its pictures and sound.")) previewVideo(path);
    if (kind != "picture" && kind != "model" && kind != "sound" && kind != "video" && kind != "texture" && kind != "animation" && kind != "level" && next("Open") &&
        ui::button(tb::FileArrowRight, "Open##fileInspect", "Opens it in the Code view (a graph file in the Node Graph view).")) openByKind(path);
    return true;
}

// A video's details in the Inspector (Kees 2026-11-26): what it is, whether the game plays it, and Encode to AV1 (only
// when pressed) with how far it is.
void EditorModule::videoDetails(const std::string& path) {
    static std::string cachedPath;
    static fs::file_time_type cachedTime{};
    static video::Details d;
    std::error_code ec;
    const fs::file_time_type t = fs::last_write_time(path, ec);
    if (path != cachedPath || t != cachedTime) {
        d = video::describe(path);
        cachedPath = path;
        cachedTime = t;
    }
    if (gui::beginTable("##videoDetails", 2, gui::TableFlags::SizingStretchProp)) {
        auto row = [](const char* key, const std::string& value, const char* tip) {
            gui::tableNextRow();
            gui::tableSetColumnIndex(0);
            gui::textDisabled("%s", key);
            gui::setItemTooltip("%s", tip);
            gui::tableSetColumnIndex(1);
            gui::textUnformatted(value.empty() ? "-" : value.c_str());
        };
        char buf[96];
        row("Video", d.videoCodec, "How the pictures are stored (the codec). The game plays AV1.");
        std::snprintf(buf, sizeof buf, "%d x %d pixels", d.width, d.height);
        row("Size", d.width > 0 ? buf : "", "The picture's width and height.");
        std::snprintf(buf, sizeof buf, "%.2f", d.fps);
        row("Frames a second", d.fps > 0.0 ? buf : "", "How many pictures it shows each second.");
        std::snprintf(buf, sizeof buf, "%d:%05.2f", int(d.seconds) / 60, std::fmod(d.seconds, 60.0));
        row("Length", d.seconds > 0.0 ? buf : "", "How long it plays (minutes:seconds).");
        std::snprintf(buf, sizeof buf, "%d kbit/s", d.bitrateKbps);
        row("Bit rate", d.bitrateKbps > 0 ? buf : "", "How much data each second of it takes: more is sharper and bigger.");
        row("Pixels", d.pixelFormat, "How each pixel's colour is stored (yuv420p is the usual; 10le means 10-bit, HDR).");
        row("Sound", d.sound.empty() ? "none" : d.sound, "Its sound track: codec, rate, channels.");
        row("File type", d.container, "The container around the video and sound.");
        gui::endTable();
    }
    gui::pushTextWrapPos(0.0f);
    if (d.plays)
        ui::message(ui::Colour::Good, "Plays in the game. AV1 is decoded by the engine itself (dav1d, on the processor), so it plays on every "
                                      "graphics card, old ones too: no AV1 hardware needed.");
    else
        ui::message(ui::Colour::Warn, ("Doesn't play in the game: " + d.why + ".").c_str());
    gui::popTextWrapPos();
    if (d.plays) return;
    const float progress = encodeProgress(path);
    if (progress >= 0.0f) {
        char text[64];
        std::snprintf(text, sizeof text, progress > 0.0f ? "Encoding: %.0f%%" : "Waiting its turn", double(progress) * 100.0);
        gui::progressBar(progress, glm::vec2(-FLT_MIN, 0.0f), text);
        ui::explain("Encoding", "FFmpeg is making an AV1 copy beside it. You can keep working; the status bar counts too.");
        return;
    }
    gui::beginDisabled(video::ffmpegProgram().empty());
    if (ui::button(tb::Movie, "Encode to AV1##fileInspect",
                   "Makes an AV1 WebM copy beside it (the original stays as it is) that the game plays on any graphics card: the engine "
                   "decodes AV1 itself, no AV1 hardware needed. Takes a while for a long video; the bar shows how far.")) {
        std::string msg;
        encodeVideo(path, &msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 8.0f;
    }
    gui::endDisabled();
    if (video::ffmpegProgram().empty()) ui::hintf("Encoding needs FFmpeg: put ffmpeg in the editor's tools/ffmpeg folder or on PATH.");
}

// The open folder as tiles: its folders first (double-click goes in), then its files with their pictures.
void EditorModule::fileTiles(const std::string& root, const std::vector<std::pair<std::string, bool>>& entries) {
    const float fs = gui::fontSize();
    const float side = std::round(fs * std::clamp(m_fileTileFonts, 3.0f, 12.0f));
    const float pad = fs * 0.35f;
    const float tileW = side + pad * 2.0f, tileH = side + pad * 2.0f + gui::textLineHeightWithSpacing();
    const float avail = gui::contentRegionAvail().x;
    const int columns = std::max(1, int((avail + gui::style().itemSpacing.x) / (tileW + gui::style().itemSpacing.x)));
    int col = 0;
    std::string enter;
    for (const auto& [path, folder] : entries) {
        if (col > 0) gui::sameLine();
        gui::pushId(path.c_str());
        const glm::vec2 lo = gui::cursorScreenPos();
        const bool picked = m_fileSelected == path;
        if (gui::selectable("##tile", picked, gui::SelectableFlags::AllowDoubleClick, glm::vec2(tileW, tileH))) {
            m_fileSelected = path;
            if (gui::isMouseDoubleClicked(khy::MouseButton::Left)) { // the second click of a double-click: go in, or open it
                if (folder) enter = path;
                else openByKind(path);
            } else if (!folder) {
                inspectFile(path);
            }
        }
        const std::string name = fs::path(path).filename().string();
        if (uiprobe::active()) uiprobe::noteName(name.c_str());
        ui::explain(name.c_str(), folder ? "A folder: double-click to go in." : "Click to see it in the Inspector, double-click to open it, drag a model into the scene, right-click for more.");
        if (!folder) {
            fileHoverPreview(path);
            fileDragSource(path);
            if (gui::beginPopupContextItem("tileMenu")) {
                fileMenuItems(path);
                gui::endPopup();
            }
        }
        const ui::Icon icon = folder ? tb::Folder : fileKindIcon(path);
        const uint32_t tint = folder ? ui::colour(ui::Colour::Orange) : ui::iconColour(gui::colorU32(gui::StyleColor::Text));
        filePicture(path, lo + glm::vec2(pad), lo + glm::vec2(pad + side), icon, tint);
        // The name under it, cut to the tile.
        gui::DrawList dl = gui::windowDrawList();
        std::string shown = name;
        while (shown.size() > 3 && gui::calcTextSize(shown.c_str()).x > tileW - pad) shown = shown.substr(0, shown.size() - 4) + "..";
        const float tw = gui::calcTextSize(shown.c_str()).x;
        dl.addText(glm::vec2(lo.x + (tileW - tw) * 0.5f, lo.y + pad * 2.0f + side), gui::colorU32(gui::StyleColor::Text), shown.c_str());
        gui::popId();
        col = (col + 1) % columns;
    }
    if (entries.empty()) gui::textDisabled("This folder is empty.");
    if (!enter.empty()) m_fileFolder = enter;
    (void)root;
}

std::string EditorModule::fileProjectRoot() const {
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) return project;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->projectFolder() : std::string();
}

ui::Icon EditorModule::fileKindIcon(const std::string& path) const {
    const std::string kind = fileKind(path);
    if (kind == "picture" || kind == "texture") return tb::Photo;
    if (kind == "model") return tb::Cube;
    if (kind == "animation") return tb::Run;
    if (kind == "sound") return tb::Volume;
    if (kind == "video") return tb::Movie;
    if (kind == "script") return tb::FileCode;
    if (kind == "scene") return tb::Map;
    if (kind == "level") return tb::LayoutDashboard;
    if (kind == "prefab") return tb::Box;
    if (kind == "text") return tb::FileText;
    return tb::File;
}

} // namespace khy
