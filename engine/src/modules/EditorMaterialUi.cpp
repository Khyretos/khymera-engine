// Credit: see khy/ModelMaterialOverrides.h and khy/ShaderInfo.h.
// The Material Editor (docs/EDITOR.md "The Material Editor"; Kees 2026-11-29: "a shader viewer, a material viewer,
// editor ... with its properties panel where every property can edit it"). Two tabs:
//
//   Materials: every material there is, in one list with a search box: the library's (what things are made of:
//   steel, brick), the materials of each model in the scene (and of a model file opened from Project), and the
//   material graphs. The picked one's every value in the Inspector's grid, with a preview ball, Save, Revert and
//   Undo / Redo (the editor's, Ctrl+Z / Ctrl+Y; Ctrl+S saves while the panel has the keys). A model's material also
//   shows what it is made of (its physics numbers) and the picked copy's own colour.
//   Shaders: every shader of the engine and the game, with its stage and what it takes (push constants, blocks,
//   samplers and images by set and binding, inputs, outputs, constants), and its source, read only.
//
// Nothing is written until Save: a model's change goes to model_materials.json (the model file is never changed, as
// Godot's external materials and Unity's material remap keep the source file), a library material's to
// materials.json, both in the game's folder.
#include "EditorMaterialRows.h"
#include "EditorWindows.h"
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorProps.h"
#include "khy/EditorUi.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/MaterialGraph.h"
#include "khy/MaterialLibrary.h"
#include "khy/ModelMaterialOverrides.h"
#include "khy/PropMaterials.h"
#include "khy/ShaderInfo.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/ThumbnailModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace khy {

std::string docsRepoFile(const std::string& rel); // EditorDocsUi.cpp: a repository file this install has, or ""

namespace tb = ui::icons::tb;
using editor::Prop;
using editor::PropKind;
using editor::PropValue;
using Kind = EditorModule::Item::Kind;

namespace {

float asFloat(const PropValue& v) { return std::holds_alternative<float>(v) ? std::get<float>(v) : 0.0f; }
glm::vec3 asVec(const PropValue& v) { return std::holds_alternative<glm::vec3>(v) ? std::get<glm::vec3>(v) : glm::vec3(0.0f); }
bool asBool(const PropValue& v) { return std::holds_alternative<bool>(v) && std::get<bool>(v); }
int asInt(const PropValue& v) { return std::holds_alternative<int>(v) ? std::get<int>(v) : 0; }
std::string asText(const PropValue& v) { return std::holds_alternative<std::string>(v) ? std::get<std::string>(v) : std::string(); }

Prop row(const std::string& section, const char* name, const char* tip, PropKind kind, std::function<PropValue()> get,
         std::function<void(const PropValue&)> set, const char* kept, const char* unit = "", float min = 0.0f, float max = 0.0f, float speed = 0.01f) {
    Prop p;
    p.section = section;
    p.name = name;
    p.tip = tip;
    p.kind = kind;
    p.get = std::move(get);
    p.set = std::move(set);
    p.kept = kept;
    p.unit = unit;
    p.min = min;
    p.max = max;
    p.speed = speed;
    return p;
}

bool matches(const std::string& text, const std::string& filter) {
    if (filter.empty()) return true;
    auto low = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return s;
    };
    return low(text).find(low(filter)) != std::string::npos;
}

// What is picked in the list.
struct Pick {
    enum class What : uint8_t { None, Library, Model };
    What what = What::None;
    std::string id;                // Library: the material's id
    ModelModule::ModelId model = 0; // Model: the model and its material
    int index = -1;
    bool operator==(const Pick& o) const { return what == o.what && id == o.id && model == o.model && index == o.index; }
};

// One shader file found.
struct ShaderFile {
    std::string path, name, from; // from: "Engine" or "Game"
};

struct MaterialEditorState {
    int tab = 0; // 0 Materials, 1 Shaders
    std::string filter, shaderFilter;
    Pick pick;
    std::set<std::pair<ModelModule::ModelId, int>> dirtyModels; // model materials changed since the last Save
    std::set<std::string> dirtyLibrary;                         // library materials changed since the last Save
    std::map<std::string, MaterialInfo> libraryOriginal;        // each library material as first seen here (Revert)
    std::string message;                                         // the last Save's or Revert's word
    bool messageBad = false;
    // The preview ball: the MTL text drawn last and when it last changed (written once it holds still).
    std::string previewMtl, previewShown;
    int previewChanged = 0;
    // Shaders.
    std::vector<ShaderFile> shaders;
    int shaderListFrame = -1000;
    std::string shaderPath;
    std::string shaderSource;
    ShaderInfo shaderInfo;
    // Bake from a material graph: the graph file picked and the maps' size (256, 512, 1024, 2048).
    std::string bakeGraph;
    int bakeSize = 512;
};

// What Save wrote, in words.
std::string savedWord() { return "Saved in the game's folder (model_materials.json for models, materials.json for the library)."; }

MaterialEditorState& state() {
    static MaterialEditorState s;
    return s;
}

std::string fileName(const std::string& path) { return std::filesystem::path(path).filename().string(); }

// The preview: a ball (and a cube, MaterialGraph's preview mesh) with this material, as an MTL.
std::string previewMtl(const glm::vec3& colour, float metallic, float roughness, const glm::vec3& glow, const std::string& albedo,
                       const std::string& normal, const std::string& roughMap, const std::string& metalMap, const std::string& glowMap) {
    std::ostringstream m;
    m << "newmtl preview\nKd " << colour.x << ' ' << colour.y << ' ' << colour.z << "\nPr " << roughness << "\nPm " << metallic << "\n";
    if (glow != glm::vec3(0.0f)) m << "Ke " << glow.x << ' ' << glow.y << ' ' << glow.z << "\n";
    if (!albedo.empty()) m << "map_Kd " << albedo << "\n";
    if (!normal.empty()) m << "norm " << normal << "\n";
    if (!roughMap.empty()) m << "map_Pr " << roughMap << "\n";
    if (!metalMap.empty()) m << "map_Pm " << metalMap << "\n";
    if (!glowMap.empty() && glow != glm::vec3(0.0f)) m << "map_Ke " << glowMap << "\n";
    return m.str();
}

// The ball's OBJ (radius 0.5, standing on y = 0) with texture coordinates.
std::string ballObj() {
    std::ostringstream o;
    o << "# The Material Editor's preview ball.\nmtllib preview.mtl\no ball\nusemtl preview\n";
    const int seg = 48, rings = 24;
    for (int r = 0; r <= rings; ++r)
        for (int s = 0; s <= seg; ++s) {
            const float th = 3.14159265f * float(r) / float(rings), ph = 6.2831853f * float(s) / float(seg);
            const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            const glm::vec3 p = n * 0.5f + glm::vec3(0.0f, 0.5f, 0.0f);
            o << "v " << p.x << ' ' << p.y << ' ' << p.z << "\nvn " << n.x << ' ' << n.y << ' ' << n.z << "\nvt " << float(s) / float(seg) * 2.0f << ' '
              << 1.0f - float(r) / float(rings) << "\n";
        }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            const int a = 1 + r * (seg + 1) + s, b = a + seg + 1;
            o << "f " << a << '/' << a << '/' << a << ' ' << b + 1 << '/' << b + 1 << '/' << b + 1 << ' ' << a + 1 << '/' << a + 1 << '/' << a + 1
              << "\nf " << a << '/' << a << '/' << a << ' ' << b << '/' << b << '/' << b << ' ' << b + 1 << '/' << b + 1 << '/' << b + 1 << "\n";
        }
    return o.str();
}

// The ball's files for this MTL (in the temp folder, one folder per look: the thumbnails keep a picture per file).
std::string previewFile(const std::string& mtl) {
    std::error_code ec;
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path(ec) / "khy-material-preview" / std::to_string(std::hash<std::string>{}(mtl));
    const std::filesystem::path obj = folder / "ball.obj";
    if (std::filesystem::is_regular_file(obj, ec)) return obj.string();
    khy::isolation::makeFolders(folder, ec);
    {
        // The OBJ loader reads a map's path relative to the OBJ's folder (an absolute one is prefixed with it: see
        // Hlod.cpp's hlodTextureBeside), so each picture is copied beside the ball and named by its file name.
        std::istringstream in(mtl);
        std::ostringstream out;
        std::string line;
        int n = 0;
        while (std::getline(in, line)) {
            const size_t sp = line.find(' ');
            const std::string key = line.substr(0, sp);
            if (sp != std::string::npos && (key == "map_Kd" || key == "norm" || key == "map_Pr" || key == "map_Pm" || key == "map_Ke")) {
                const std::filesystem::path from(line.substr(sp + 1));
                const std::string name = std::to_string(n++) + "_" + from.filename().string();
                if (!std::filesystem::exists(folder / name, ec)) khy::isolation::copyFile(from, folder / name, ec);
                line = key + " " + name;
            }
            out << line << "\n";
        }
        khy::isolation::ofstream m(folder / "preview.mtl", std::ios::binary | std::ios::trunc);
        m << out.str();
        if (!m) return {};
    }
    khy::isolation::ofstream o(obj, std::ios::binary | std::ios::trunc);
    o << ballObj();
    return o ? obj.string() : std::string();
}

// What differs between the file's material and the one now: the override Save keeps.
ModelMaterialOverride overrideOf(const ModelMaterial& file, const ModelMaterial& now, ScriptModule& scripts) {
    ModelMaterialOverride o;
    if (now.baseColor != file.baseColor) o.color = now.baseColor;
    if (now.metallic != file.metallic) o.metallic = now.metallic;
    if (now.roughness != file.roughness) o.roughness = now.roughness;
    if (now.emissive != file.emissive) o.emissive = now.emissive;
    auto map = [&scripts](const std::string& was, const std::string& is, std::optional<std::string>& slot) {
        if (is != was) slot = is.empty() ? std::string() : scripts.storedTexturePath(is);
    };
    map(file.albedoTexture, now.albedoTexture, o.albedo);
    map(file.normalTexture, now.normalTexture, o.normal);
    map(file.roughnessTexture, now.roughnessTexture, o.roughnessMap);
    map(file.metallicTexture, now.metallicTexture, o.metallicMap);
    map(file.emissiveTexture, now.emissiveTexture, o.emissiveMap);
    if (now.alphaTest != file.alphaTest) o.alphaTest = now.alphaTest;
    if (now.opaque != file.opaque) o.opaque = now.opaque;
    return o;
}

// The images in a folder (and under it), as the game stores their paths: a map's suggestions.
std::vector<std::string> imagesIn(const std::vector<std::filesystem::path>& folders, ScriptModule& scripts) {
    std::vector<std::string> out{ std::string() };
    for (const std::filesystem::path& folder : folders) {
        std::error_code ec;
        std::vector<std::string> found;
        for (std::filesystem::recursive_directory_iterator it(folder, ec), end; !ec && it != end && found.size() < 300; it.increment(ec)) {
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga") found.push_back(scripts.storedTexturePath(it->path().string()));
        }
        std::sort(found.begin(), found.end());
        for (std::string& f : found)
            if (std::find(out.begin(), out.end(), f) == out.end()) out.push_back(std::move(f));
    }
    return out;
}

// Every shader: the engine's (its source, when this install has it) and the game's own shaders/ folder.
std::vector<ShaderFile> findShaders(ScriptModule* scripts) {
    std::vector<ShaderFile> out;
    auto scan = [&out](const std::filesystem::path& folder, const char* from) {
        std::error_code ec;
        std::vector<ShaderFile> found;
        for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string ext = it->path().extension().string();
            if (ext == ".vert" || ext == ".frag" || ext == ".comp" || ext == ".glsl" || ext == ".geom" || ext == ".tesc" || ext == ".tese" ||
                ext == ".mesh" || ext == ".task")
                found.push_back({ it->path().string(), it->path().filename().string(), from });
        }
        std::sort(found.begin(), found.end(), [](const ShaderFile& a, const ShaderFile& b) { return a.name < b.name; });
        out.insert(out.end(), found.begin(), found.end());
    };
    if (const std::string one = docsRepoFile("engine/shaders/model.frag"); !one.empty()) scan(std::filesystem::path(one).parent_path(), "Engine");
    if (scripts && !scripts->gameFolder().empty()) scan(std::filesystem::path(scripts->gameFolder()) / "shaders", "Game");
    return out;
}

} // namespace

void EditorModule::editMaterialsOf(uint32_t model, int material) {
    MaterialEditorState& s = state();
    s.tab = 0;
    s.pick = Pick{ Pick::What::Model, {}, model, std::max(material, 0) };
    m_showMaterials = true;
    focusWindow(editor_windows::kMaterials);
}

void EditorModule::editLibraryMaterial(const std::string& id) {
    MaterialEditorState& s = state();
    s.tab = 0;
    s.pick = Pick{ Pick::What::Library, id, 0, -1 };
    m_showMaterials = true;
    focusWindow(editor_windows::kMaterials);
}

bool EditorModule::editMaterialsOfFile(const std::string& path) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return false;
    const ModelModule::ModelId id = models->load(path);
    if (!id) return false;
    editMaterialsOf(id, 0);
    return true;
}

bool EditorModule::saveMaterials(std::string* why) {
    MaterialEditorState& s = state();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) {
        if (why) *why = "no game running";
        return false;
    }
    bool ok = true;
    std::string err;
    if (!s.dirtyModels.empty()) {
        ModelMaterialOverrides all = scripts->modelMaterials();
        for (const auto& [model, index] : s.dirtyModels) {
            const ModelData* data = models->model(model);
            const ModelMaterial* file = models->fileMaterial(model, index);
            const std::string stored = scripts->storedTexturePath(models->modelPath(model));
            if (!data || !file || size_t(index) >= data->materials.size() || stored.empty()) continue;
            all.set(stored, data->materials[size_t(index)].name, overrideOf(*file, data->materials[size_t(index)], *scripts));
        }
        if (scripts->saveModelMaterials(all, &err)) s.dirtyModels.clear();
        else ok = false;
    }
    if (!s.dirtyLibrary.empty()) {
        std::string err2;
        if (scripts->saveGameMaterials(std::vector<std::string>(s.dirtyLibrary.begin(), s.dirtyLibrary.end()), &err2)) {
            for (const std::string& id : s.dirtyLibrary)
                if (const MaterialInfo* m = MaterialLibrary::shared().find(id)) s.libraryOriginal[id] = *m; // Revert goes back to what is saved
            s.dirtyLibrary.clear();
        } else {
            ok = false;
            err = err.empty() ? err2 : err + "; " + err2;
        }
    }
    if (why) *why = err;
    return ok;
}

bool EditorModule::materialsUnsaved() const {
    const MaterialEditorState& s = state();
    return !s.dirtyModels.empty() || !s.dirtyLibrary.empty();
}

void EditorModule::materialsPanel() {
    if (!m_showMaterials) return;
    const std::string title = std::string(ui::utf8(tb::Palette).s) + "  Materials" + editor_windows::kMaterials;
    if (!gui::begin(title.c_str(), &m_showMaterials)) {
        gui::end();
        return;
    }
    MaterialEditorState& s = state();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) {
        ui::emptyState(tb::Palette, "No game running.", "Materials are the running game's: its models' and what its things are made of.");
        gui::end();
        return;
    }
    if (gui::beginTabBar("##materialTabs")) {
        if (gui::beginTabItem("Materials")) {
            s.tab = 0;
            materialsTab();
            gui::endTabItem();
        }
        if (gui::beginTabItem("Shaders")) {
            s.tab = 1;
            shadersTab();
            gui::endTabItem();
        }
        gui::endTabBar();
    }
    // Ctrl+S while this panel has the keys saves the materials (the panel's route wins over the editor's scene save).
    if (gui::isWindowFocused(gui::FocusedFlags::RootAndChildWindows)) claimEditKeys(EditKeys::Save);
    if (!gui::wantTextInput() && gui::shortcut(khy::Key::S, gui::Mod::Ctrl, false)) {
        std::string why;
        if (!materialsUnsaved()) {
            s.message = "Nothing changed to save.";
            s.messageBad = false;
        } else if (saveMaterials(&why)) {
            s.message = savedWord();
            s.messageBad = false;
        } else {
            s.message = "Not saved: " + why;
            s.messageBad = true;
        }
    }
    gui::end();
}

void EditorModule::materialsTab() {
    MaterialEditorState& s = state();
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    const float fs = gui::fontSize();

    ui::beginSplit("##materialSplit", 16.0f, 0.34f);
    // ---- the list
    gui::setNextItemWidth(-1.0f);
    gui::inputTextWithHint("##materialFilter", "Search materials and models", s.filter);
    ui::itemTip("Shows only the materials, models and graphs whose name has these letters.");
    gui::beginChild("##materialList", glm::vec2(0.0f, 0.0f), gui::ChildFlags::Borders);
    // The picked copy's model first: what you are most likely here for.
    ModelModule::ModelId pickedModel = 0;
    if (m_hasSelection && m_selected.kind == Kind::Model) pickedModel = models->instanceModel(m_selected.id);
    auto modelRows = [&](ModelModule::ModelId mid, const std::string& label, bool open) {
        const ModelData* data = models->model(mid);
        if (!data || data->materials.empty()) return;
        bool any = matches(label, s.filter);
        for (const ModelMaterial& m : data->materials) any = any || matches(m.name, s.filter);
        if (!any) return;
        gui::pushId(int(mid));
        const bool unsaved = std::any_of(s.dirtyModels.begin(), s.dirtyModels.end(), [mid](const auto& d) { return d.first == mid; });
        const std::string head = label + (unsaved ? " *" : "") + "  (" + std::to_string(data->materials.size()) + ")";
        if (ui::treeNode(tb::Box, head.c_str(), open || !s.filter.empty() || (s.pick.what == Pick::What::Model && s.pick.model == mid),
                         ("The materials inside " + models->modelPath(mid) + ". A change is laid over the file, never written into it.").c_str())) {
            for (size_t i = 0; i < data->materials.size(); ++i) {
                const ModelMaterial& m = data->materials[i];
                const Pick here{ Pick::What::Model, {}, mid, int(i) };
                const bool dirty = s.dirtyModels.count({ mid, int(i) }) > 0;
                const std::string name = (m.name.empty() ? "material " + std::to_string(i) : m.name) + (dirty ? " *" : "");
                gui::pushId(int(i));
                if (ui::selectable(tb::Sphere, name.c_str(), s.pick == here, "Edit this material: every value, live on every copy of the model.")) s.pick = here;
                gui::treeLeafItem(); // the model's guide line reaches the row
                gui::popId();
            }
            gui::treePop();
        }
        gui::popId();
    };
    if (pickedModel) modelRows(pickedModel, "Picked: " + m_selected.label, true);
    if (ui::treeNode(tb::Atom, "Made of (library)", true,
                     "What things are made of (MaterialLibrary): how heavy, how strong, how they break, dent and stop bullets, and their "
                     "colour. Shared by everything made of one. Saved to materials.json in the game's folder.")) {
        for (const std::string& id : MaterialLibrary::shared().names()) {
            const MaterialInfo* m = MaterialLibrary::shared().find(id);
            if (!m || (!matches(id, s.filter) && !matches(m->label, s.filter))) continue;
            const Pick here{ Pick::What::Library, id, 0, -1 };
            const std::string name = (m->label.empty() ? id : m->label) + (s.dirtyLibrary.count(id) ? " *" : "");
            gui::pushId(id.c_str());
            if (ui::selectable(tb::Atom, name.c_str(), s.pick == here, m->about.empty() ? "Edit this material." : m->about.c_str())) s.pick = here;
            gui::treeLeafItem();
            gui::popId();
        }
        gui::treePop();
    }
    // rows draw their lines in modelRows
    if (ui::treeNode(tb::Box, "Models in the game", !s.filter.empty(),
                     "Every model the game has loaded, with the materials inside it. Open another model file from Project > right-click > "
                     "Edit materials.")) {
        std::vector<std::pair<std::string, ModelModule::ModelId>> list;
        for (const std::string& key : models->modelKeys())
            if (const ModelModule::ModelId mid = models->find(key); mid && mid != pickedModel) list.emplace_back(fileName(key), mid);
        std::sort(list.begin(), list.end());
        for (const auto& [label, mid] : list) modelRows(mid, label, false);
        gui::treePop();
    }
    if (ui::treeNode(tb::Hierarchy2, "Material graphs", false, "Materials built from nodes (the Graph view), baked to texture maps. Open one to edit its nodes.")) {
        std::error_code ec;
        const std::filesystem::path folder = std::filesystem::path(scripts->gameFolder()) / "materials";
        int shown = 0;
        for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if (name.size() < 15 || name.substr(name.size() - 14) != ".matgraph.json" || !matches(name, s.filter)) continue;
            ++shown;
            gui::pushId(name.c_str());
            if (ui::selectable(tb::Hierarchy2, name.c_str(), false, "Opens it in the Graph view's material graph, where its nodes are edited and baked."))
                openCode(it->path().string());
            gui::treeLeafItem();
            gui::popId();
        }
        if (!shown) ui::hint("None in the game's materials/ folder yet (the Graph view makes one).");
        gui::treePop();
    }
    gui::endChild();

    // ---- the picked material: its own scrolled part, so the list stays in view while its values scroll
    ui::splitNext();
    gui::beginChild("##materialSide", glm::vec2(0.0f, 0.0f));
    if (!s.message.empty()) ui::message(s.messageBad ? ui::Colour::Bad : ui::Colour::Good, s.message.c_str());
    // Save, Revert and Undo / Redo, the same as Ctrl+S, Ctrl+Z, Ctrl+Y.
    const bool unsaved = materialsUnsaved();
    gui::beginDisabled(!unsaved);
    if (ui::button(tb::DeviceFloppy, unsaved ? "Save *" : "Save", "Writes every changed material (Ctrl+S while this panel has the keys): models' to "
                                                                    "model_materials.json, the library's to materials.json, in the game's folder. "
                                                                    "The model files themselves are never changed.")) {
        std::string why;
        s.messageBad = !saveMaterials(&why);
        s.message = s.messageBad ? "Not saved: " + why : savedWord();
    }
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(!m_undo.canUndo());
    if (ui::button(tb::ArrowBackUp, "Undo", "Takes back the last change (Ctrl+Z).")) undo();
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(!m_undo.canRedo());
    if (ui::button(tb::ArrowForwardUp, "Redo", "Does again what Undo took back (Ctrl+Y).")) redo();
    gui::endDisabled();

    std::vector<Prop> props;
    std::string what;
    std::string previewKey; // the MTL for the ball
    if (s.pick.what == Pick::What::Model) {
        const ModelModule::ModelId mid = s.pick.model;
        const int index = s.pick.index;
        const ModelData* data = models->model(mid);
        if (!data || index < 0 || size_t(index) >= data->materials.size()) {
            s.pick = {};
        } else {
            const ModelMaterial& mat = data->materials[size_t(index)];
            what = "Material " + mat.name;
            // Revert: back to what is saved (the file and the saved overrides); Use the file's: drop the override.
            gui::sameLine();
            const std::string stored = scripts->storedTexturePath(models->modelPath(mid));
            const ModelMaterial* file = models->fileMaterial(mid, index);
            if (ui::button(tb::Restore, "Revert", "Back to the values last saved (the model file with model_materials.json laid over it).") && file) {
                ModelMaterial back = *file;
                if (const ModelMaterialOverride* o = scripts->modelMaterials().find(stored, mat.name))
                    o->applyTo(back, [scripts](const std::string& p) { return scripts->resolveTexture(p); });
                models->setModelMaterial(mid, index, back);
                s.dirtyModels.erase({ mid, index });
                s.message = "Reverted to the saved values.";
                s.messageBad = false;
            }
            gui::sameLine();
            if (ui::button(tb::FileImport, "Use the file's", "Every value back to what the model file says (Save then removes this material's "
                                                           "entry from model_materials.json).") && file) {
                models->setModelMaterial(mid, index, *file);
                s.dirtyModels.insert({ mid, index });
            }
            ui::hint(("In " + (stored.empty() ? models->modelPath(mid) : stored) + " (kept under this name in model_materials.json)").c_str());
            materialGraphBakeRow(mid, index);
            materialModelProps(mid, index, props);
            previewKey = previewMtl(mat.baseColor, mat.metallic, mat.roughness, mat.emissive, mat.albedoTexture, mat.normalTexture,
                                    mat.roughnessTexture, mat.metallicTexture, mat.emissiveTexture);
        }
    } else if (s.pick.what == Pick::What::Library) {
        const MaterialInfo* m = MaterialLibrary::shared().find(s.pick.id);
        if (!m) {
            s.pick = {};
        } else {
            if (!s.libraryOriginal.count(m->id)) s.libraryOriginal[m->id] = *m;
            what = "Made of " + m->id;
            gui::sameLine();
            if (ui::button(tb::Restore, "Revert", "Back to the values it had when you opened it here (or last saved).")) {
                MaterialLibrary::shared().set(s.libraryOriginal[m->id]);
                s.dirtyLibrary.erase(m->id);
            }
            gui::sameLine();
            if (ui::button(tb::Copy, "Duplicate", "A new material like this one (id \"<id>_2\"), to change without changing everything made of this one.")) {
                MaterialInfo copy = *m;
                int n = 2;
                while (MaterialLibrary::shared().has(m->id + "_" + std::to_string(n))) ++n;
                copy.id = m->id + "_" + std::to_string(n);
                copy.label = (m->label.empty() ? m->id : m->label) + " " + std::to_string(n);
                MaterialLibrary::shared().set(copy);
                s.dirtyLibrary.insert(copy.id);
                s.pick = Pick{ Pick::What::Library, copy.id, 0, -1 };
            }
            if (m) {
                const MaterialInfo* now = MaterialLibrary::shared().find(s.pick.id);
                if (now) {
                    materialLibraryProps(now->id, props);
                    const glm::vec3 lin = glm::pow(now->color, glm::vec3(2.2f));
                    previewKey = previewMtl(lin, now->metallic, now->roughness, glm::vec3(0.0f),
                                            now->texture.empty() ? std::string() : scripts->resolveTexture(now->texture), {}, {}, {}, {});
                }
            }
        }
    }
    if (s.pick.what == Pick::What::None) {
        ui::emptyState(tb::Palette, "No material picked.",
                       "Pick one on the left: a model's own material (the picked copy's are at the top), or what things are made of. Every "
                       "value shows here and changes live; Save keeps it.");
        gui::endChild();
        ui::endSplit();
        return;
    }
    // The preview ball, drawn again once the values hold still for a moment (a drag is not a picture per frame).
    if (previewKey != s.previewMtl) {
        s.previewMtl = previewKey;
        s.previewChanged = gui::frameCount();
    }
    if (s.previewShown != s.previewMtl && gui::frameCount() - s.previewChanged > 8) s.previewShown = s.previewMtl;
    if (auto* thumbs = m_app->getModule<ThumbnailModule>(); thumbs && !s.previewShown.empty()) {
        const std::string ball = previewFile(s.previewShown);
        const float side = std::min(fs * 9.0f, gui::contentRegionAvail().x);
        const glm::vec2 at = gui::cursorScreenPos();
        gui::dummy(glm::vec2(side, side));
        gui::DrawList dl = gui::windowDrawList();
        dl.addRectFilled(at, at + glm::vec2(side), ui::colour(ui::Colour::Night), fs * 0.3f);
        const ThumbnailModule::View v = ball.empty() ? ThumbnailModule::View{} : thumbs->get(ball, "", [] { return ModelLoadOptions{}; });
        if (v.state == ThumbnailModule::State::Ready && v.texture)
            dl.addImage(gui::TextureId(v.texture), at, at + glm::vec2(side), v.uv0, v.uv1);
        else {
            const char* word = v.state == ThumbnailModule::State::Failed ? "no preview" : "...";
            dl.addText(at + glm::vec2(fs * 0.5f), ui::colour(ui::Colour::Muted), word);
        }
        ui::itemTip("The material on a ball, lit as the asset pictures are. It is drawn again a moment after a value stops changing.");
    }
    if (propertyGrid(props, what)) {
        if (s.pick.what == Pick::What::Model) s.dirtyModels.insert({ s.pick.model, s.pick.index });
        else if (s.pick.what == Pick::What::Library) s.dirtyLibrary.insert(s.pick.id);
        s.message.clear(); // "Saved" is no longer true
    }
    gui::endChild();
    ui::endSplit();
}

// Material task 1 (Kees 2026-11-29: "can an assistant make procedural materials?"): a material graph baked onto a model's
// own material, as Substance's bake to a mesh's material or Blender's Bake to image on a material's texture nodes.
bool EditorModule::bakeGraphOntoMaterial(uint32_t model, int index, const std::string& graphFile, int size, std::string* why) {
    auto fail = [why](std::string w) {
        if (why) *why = std::move(w);
        return false;
    };
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return fail("no models here");
    const ModelModule::ModelId mid = model;
    const ModelData* data = models->model(mid);
    if (!data || index < 0 || size_t(index) >= data->materials.size()) return fail("that model has no such material");
    std::ifstream in(graphFile, std::ios::binary);
    if (!in) return fail("can't read " + graphFile);
    std::stringstream text;
    text << in.rdbuf();
    if (!matgraph::isMaterialGraph(text.str())) return fail(fileName(graphFile) + " is not a material graph");
    const std::filesystem::path file(graphFile);
    std::string stem = file.filename().string();
    stem = stem.substr(0, stem.size() - std::string(".matgraph.json").size());
    const NodeGraph graph = NodeGraph::fromJson(text.str(), stem);
    std::string err;
    const matgraph::Maps maps = matgraph::bake(graph, std::clamp(size, 16, 4096), &err);
    if (maps.size == 0) return fail("the graph doesn't bake: " + err);
    matgraph::Files files;
    if (!matgraph::writeMaps(maps, file.parent_path() / stem, stem, &files, &err)) return fail(err);
    const ModelMaterial before = data->materials[size_t(index)];
    ModelMaterial after = before;
    // The maps carry the look, so the multipliers that scale them are 1 (emission only when it glows somewhere).
    after.albedoTexture = files.albedo.string();
    after.normalTexture = files.normal.string();
    after.roughnessTexture = files.roughness.string();
    after.metallicTexture = files.metallic.string();
    after.emissiveTexture = maps.emits ? files.emission.string() : std::string();
    after.baseColor = glm::vec3(1.0f);
    after.roughness = 1.0f;
    after.metallic = 1.0f;
    after.emissive = maps.emits ? glm::vec3(1.0f) : glm::vec3(0.0f);
    auto apply = [this, mid, index](const ModelMaterial& m) {
        if (auto* mm = m_app->getModule<ModelModule>()) mm->setModelMaterial(mid, index, m);
        state().dirtyModels.insert({ mid, index });
    };
    apply(after);
    m_undo.push({ "Bake " + stem + " onto " + (before.name.empty() ? "the material" : before.name), [apply, before] { apply(before); },
                  [apply, after] { apply(after); } });
    return true;
}

void EditorModule::materialGraphBakeRow(uint32_t model, int index) {
    MaterialEditorState& s = state();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!scripts) return;
    std::vector<std::filesystem::path> graphs;
    std::error_code ec;
    const std::filesystem::path folder = std::filesystem::path(scripts->gameFolder()) / "materials";
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.size() > 14 && name.substr(name.size() - 14) == ".matgraph.json") graphs.push_back(it->path());
    }
    std::sort(graphs.begin(), graphs.end());
    ui::inlineLabel("From a graph");
    if (graphs.empty()) {
        ui::hint("No material graphs in the game's materials/ folder yet: make one in the Graph view (New material), then bake it here.");
        return;
    }
    if (s.bakeGraph.empty() || std::find(graphs.begin(), graphs.end(), std::filesystem::path(s.bakeGraph)) == graphs.end())
        s.bakeGraph = graphs.front().string();
    const float fs = gui::fontSize();
    gui::setNextItemWidth(fs * 12.0f);
    if (gui::beginCombo("##bakeGraph", fileName(s.bakeGraph).c_str())) {
        for (const auto& g : graphs)
            if (gui::selectable(g.filename().string().c_str(), g.string() == s.bakeGraph)) s.bakeGraph = g.string();
        gui::endCombo();
    }
    ui::explain("Material graph", "Which material graph (the Graph view's nodes: noise, bricks, cells, colour ramps...) to bake onto this material.");
    gui::sameLine();
    gui::setNextItemWidth(fs * 5.5f);
    const std::string sizeWord = std::to_string(s.bakeSize) + " px";
    if (gui::beginCombo("##bakeSize", sizeWord.c_str())) {
        for (const int side : { 256, 512, 1024, 2048 })
            if (gui::selectable((std::to_string(side) + " px").c_str(), side == s.bakeSize)) s.bakeSize = side;
        gui::endCombo();
    }
    ui::explain("Size", "The maps' width and height in pixels. Bigger is sharper up close, and takes more memory and a longer bake.");
    gui::sameLine();
    if (ui::button(tb::Wand, "Bake onto it", "Bakes the graph to its five maps (albedo, normal, roughness, metallic, emission) in materials/<graph>/ and "
                                             "puts them on this material, live on every copy. One undo step; Save keeps it.")) {
        std::string why;
        s.messageBad = !bakeGraphOntoMaterial(model, index, s.bakeGraph, s.bakeSize, &why);
        s.message = s.messageBad ? "Not baked: " + why : "Baked " + fileName(s.bakeGraph) + " onto this material: Save keeps it.";
    }
}

void EditorModule::materialModelProps(uint32_t model, int index, std::vector<Prop>& out) {
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    const ModelModule::ModelId mid = model;
    constexpr const char* kept = "Live on every copy of the model; Save keeps it in model_materials.json (the model file is not changed).";
    // A value of the material: read from the model, written by changing a copy and setting it back (live on every copy).
    auto get = [models, mid, index](auto read) {
        return [models, mid, index, read] {
            const ModelData* d = models->model(mid);
            return d && size_t(index) < d->materials.size() ? PropValue(read(d->materials[size_t(index)])) : PropValue(read(ModelMaterial{}));
        };
    };
    auto put = [models, mid, index](auto write) {
        return [models, mid, index, write](const PropValue& v) {
            const ModelData* d = models->model(mid);
            if (!d || size_t(index) >= d->materials.size()) return;
            ModelMaterial m = d->materials[size_t(index)];
            write(m, v);
            models->setModelMaterial(mid, index, m);
        };
    };
    const ModelMaterial* file = models->fileMaterial(mid, index);
    auto add = [&out, file](Prop p, const std::function<PropValue(const ModelMaterial&)>& fileValue) {
        if (file && fileValue) p.reset = fileValue(*file); // the reset arrow: the file's value
        out.push_back(std::move(p));
    };
    const std::string sec = "Surface";
    add(row(sec, "Name", "The material's name in the model file: model_materials.json keeps a change under it.", PropKind::Text,
            get([](const ModelMaterial& m) { return m.name; }), {}, ""),
        {});
    out.back().readOnly = "The model file names it.";
    add(row(sec, "Base colour", "The surface's colour (with an albedo map: the map times this).", PropKind::Colour,
            get([](const ModelMaterial& m) { return m.baseColor; }), put([](ModelMaterial& m, const PropValue& v) { m.baseColor = asVec(v); }), kept),
        [](const ModelMaterial& m) { return PropValue(m.baseColor); });
    add(row(sec, "Metallic", "0 is a plastic, paint or wood; 1 a bare metal (its colour tints the reflections).", PropKind::Float,
            get([](const ModelMaterial& m) { return m.metallic; }), put([](ModelMaterial& m, const PropValue& v) { m.metallic = asFloat(v); }), kept, "",
            0.0f, 1.0f),
        [](const ModelMaterial& m) { return PropValue(m.metallic); });
    add(row(sec, "Roughness", "0 is a mirror, 1 chalk: how blurred its reflections are.", PropKind::Float,
            get([](const ModelMaterial& m) { return m.roughness; }), put([](ModelMaterial& m, const PropValue& v) { m.roughness = asFloat(v); }), kept,
            "", 0.0f, 1.0f),
        [](const ModelMaterial& m) { return PropValue(m.roughness); });
    add(row("Glow", "Emission", "The light it gives off itself (colour times strength, may go past 1; 0 = none). Bloom makes it shine and the light "
                                "probes take it as light.",
            PropKind::ColourHdr, get([](const ModelMaterial& m) { return m.emissive; }),
            put([](ModelMaterial& m, const PropValue& v) { m.emissive = glm::max(asVec(v), glm::vec3(0.0f)); }), kept, "", 0.0f, 50.0f),
        [](const ModelMaterial& m) { return PropValue(m.emissive); });
    // The maps: a path typed, dropped from Assets > Textures, or picked from the images beside the game and the current map.
    std::vector<std::filesystem::path> folders;
    if (const std::string game = scripts->gameFolder(); !game.empty()) folders = { std::filesystem::path(game) / "textures", std::filesystem::path(game) / "models" };
    if (const ModelData* d = models->model(mid); d && size_t(index) < d->materials.size() && !d->materials[size_t(index)].albedoTexture.empty())
        folders.push_back(std::filesystem::path(d->materials[size_t(index)].albedoTexture).parent_path());
    const std::vector<std::string> images = imagesIn(folders, *scripts);
    struct Map {
        const char* name;
        const char* tip;
        std::string ModelMaterial::*field;
    };
    const Map maps[] = {
        { "Albedo map", "The colour picture (sRGB), times Base colour. Empty: plain colour.", &ModelMaterial::albedoTexture },
        { "Normal map", "Small bumps without more triangles: a tangent-space normal map (OpenGL, +Y up).", &ModelMaterial::normalTexture },
        { "Roughness map", "Roughness per pixel, from the red channel (times Roughness).", &ModelMaterial::roughnessTexture },
        { "Metallic map", "Metallic per pixel, from the red channel (times Metallic).", &ModelMaterial::metallicTexture },
        { "Emission map", "Where it glows (sRGB), times Emission: a sign's letters glow, its board doesn't.", &ModelMaterial::emissiveTexture },
    };
    for (const Map& m : maps) {
        auto field = m.field;
        Prop p = row("Maps", m.name, m.tip, PropKind::Text,
                     [models, mid, index, field, scripts] {
                         const ModelData* d = models->model(mid);
                         const std::string fileHere = d && size_t(index) < d->materials.size() ? d->materials[size_t(index)].*field : std::string();
                         return PropValue(fileHere.empty() ? fileHere : scripts->storedTexturePath(fileHere));
                     },
                     [models, mid, index, field, scripts](const PropValue& v) {
                         const ModelData* d = models->model(mid);
                         if (!d || size_t(index) >= d->materials.size()) return;
                         ModelMaterial mat = d->materials[size_t(index)];
                         const std::string typed = asText(v);
                         const std::string fileHere = typed.empty() ? std::string() : scripts->resolveTexture(typed);
                         if (!typed.empty() && fileHere.empty()) {
                             log::get("Editor")->warn("map '{}' not found in the game's or the packs' folder", typed);
                             return;
                         }
                         mat.*field = fileHere;
                         models->setModelMaterial(mid, index, mat);
                     },
                     kept);
        p.drop = "KHY_TEXTURE";
        p.choices = images;
        if (file) p.reset = PropValue(file->*field == std::string() ? std::string() : scripts->storedTexturePath(file->*field));
        out.push_back(std::move(p));
    }
    add(row("Transparency", "Alpha cuts holes", "The albedo's alpha cuts holes (a leaf or a fence card); the shadow has the holes too.", PropKind::Bool,
            get([](const ModelMaterial& m) { return m.alphaTest; }), put([](ModelMaterial& m, const PropValue& v) { m.alphaTest = asBool(v); }), kept),
        [](const ModelMaterial& m) { return PropValue(m.alphaTest); });
    add(row("Transparency", "Opaque", "The albedo's alpha is not coverage (Unity's Opaque): nothing is cut out, whatever the alpha.", PropKind::Bool,
            get([](const ModelMaterial& m) { return m.opaque; }), put([](ModelMaterial& m, const PropValue& v) { m.opaque = asBool(v); }), kept),
        [](const ModelMaterial& m) { return PropValue(m.opaque); });

    // Physics: what this model is made of (PropMaterials), and that material's numbers (shared by everything made of it).
    if (const std::string asset = scripts->assetOfModel(mid); !asset.empty()) {
        const std::vector<std::string> names = MaterialLibrary::shared().names();
        const std::string guess = guessPropMaterial(asset);
        Prop made = row("Physics", "Made of",
                        "What this model is made of: breakables made from it break that way, bullets and dents follow its numbers. Read from its "
                        "name unless chosen here; a choice holds for every copy.",
                        PropKind::Choice,
                        [asset, names] {
                            const std::string mine = PropMaterials::shared().chosen(asset);
                            const auto it = std::find(names.begin(), names.end(), mine);
                            return PropValue(mine.empty() || it == names.end() ? 0 : int(it - names.begin()) + 1);
                        },
                        [scripts, asset, names](const PropValue& v) {
                            const int i = asInt(v);
                            std::string why;
                            if (!scripts->setPropMaterial(asset, i > 0 && size_t(i) <= names.size() ? names[size_t(i) - 1] : std::string(), &why))
                                log::get("Editor")->warn("prop material not saved: {}", why);
                        },
                        "Saved at once to prop_materials.json in the game's folder.");
        made.choices.push_back("From its name (" + (guess.empty() ? std::string("unknown") : guess) + ")");
        made.choices.insert(made.choices.end(), names.begin(), names.end());
        out.push_back(std::move(made));
        if (const std::string of = PropMaterials::shared().of(asset); MaterialLibrary::shared().has(of)) {
            Prop open = row("Physics", "Its numbers", "Its weight, strength, breaking, dents and bullets: pick it under Made of (library) on the left "
                                                     "to edit them (they are shared by everything made of it).",
                            PropKind::Text, [of] { return PropValue(MaterialLibrary::shared().find(of)->sign()); }, {}, "");
            open.readOnly = "Edit them on the library material (left).";
            out.push_back(std::move(open));
        }
    }

    // The picked copy's own colour for this material (Unity's MaterialPropertyBlock, Godot's surface override).
    if (m_hasSelection && m_selected.kind == Kind::Model && models->instanceModel(m_selected.id) == mid) {
        const uint32_t inst = m_selected.id;
        Prop own = row("This copy only", "Own colour", "This copy's own base colour for this material, in place of the material's (a team colour). "
                                                       "The reset arrow gives it back the material's.",
                       PropKind::Colour,
                       [models, inst, index, mid] {
                           if (const auto c = models->materialColor(inst, index)) return PropValue(*c);
                           const ModelData* d = models->model(mid);
                           return PropValue(d && size_t(index) < d->materials.size() ? d->materials[size_t(index)].baseColor : glm::vec3(1.0f));
                       },
                       [models, inst, index](const PropValue& v) { models->setMaterialColor(inst, index, asVec(v)); },
                       "Live only: a game sets it in code (models.setMaterialColor).");
        if (file) own.reset = PropValue(file->baseColor);
        out.push_back(std::move(own));
        Prop has = row("This copy only", "Has its own colour", "Off: this copy draws the material's colour, like every other copy.", PropKind::Bool,
                       [models, inst, index] { return PropValue(models->materialColor(inst, index).has_value()); },
                       [models, inst, index, mid](const PropValue& v) {
                           if (asBool(v)) {
                               const ModelData* d = models->model(mid);
                               models->setMaterialColor(inst, index, d && size_t(index) < d->materials.size() ? d->materials[size_t(index)].baseColor : glm::vec3(1.0f));
                           } else {
                               models->setMaterialColor(inst, index, std::nullopt);
                           }
                       },
                       "Live only.");
        out.push_back(std::move(has));
    }
}

void EditorModule::materialLibraryProps(const std::string& made, std::vector<Prop>& out) {
    auto* scripts = m_app->getModule<ScriptModule>();
    constexpr const char* kept = "Shared by everything made of it, live; Save keeps it in materials.json in the game's folder.";
    auto get = [made](auto field) {
        return [made, field] {
            const MaterialInfo* m = MaterialLibrary::shared().find(made);
            using T = std::remove_cvref_t<decltype(std::declval<MaterialInfo>().*field)>;
            return PropValue(m ? m->*field : T());
        };
    };
    auto put = [made](auto field, float lo, float hi) {
        return [made, field, lo, hi](const PropValue& v) {
            const MaterialInfo* m = MaterialLibrary::shared().find(made);
            if (!m) return;
            MaterialInfo next = *m;
            next.*field = std::clamp(asFloat(v), lo, hi);
            MaterialLibrary::shared().set(next);
        };
    };
    auto text = [made](std::string MaterialInfo::*field) {
        return [made, field](const PropValue& v) {
            const MaterialInfo* m = MaterialLibrary::shared().find(made);
            if (!m) return;
            MaterialInfo next = *m;
            next.*field = asText(v);
            MaterialLibrary::shared().set(next);
        };
    };
    out.push_back(row("Material", "Id", "What games and data name it by (\"steel\").", PropKind::Text, get(&MaterialInfo::id), {}, ""));
    out.back().readOnly = "Its name in the data. Duplicate makes a new one.";
    out.push_back(row("Material", "Label", "What a sign or a panel shows (\"Steel\").", PropKind::Text, get(&MaterialInfo::label), text(&MaterialInfo::label), kept));
    out.push_back(row("Material", "About", "One line for the sign: what it does when hit.", PropKind::Text, get(&MaterialInfo::about), text(&MaterialInfo::about), kept));
    // Its look: colour, metallic, roughness, and the picture on its pieces (kept with the looks, material_looks.json).
    out.push_back(row("Look", "Colour", "Its pieces' colour when it has no picture.", PropKind::Colour,
                      [made] {
                          const MaterialInfo* m = MaterialLibrary::shared().find(made);
                          return PropValue(glm::pow(m ? m->color : glm::vec3(1.0f), glm::vec3(2.2f))); // kept as sRGB, edited as light
                      },
                      [made](const PropValue& v) {
                          const MaterialInfo* m = MaterialLibrary::shared().find(made);
                          if (!m) return;
                          MaterialInfo next = *m;
                          next.color = glm::pow(glm::clamp(asVec(v), glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f / 2.2f));
                          MaterialLibrary::shared().set(next);
                      },
                      kept));
    out.push_back(row("Look", "Metallic", "0 is a stone or wood, 1 a bare metal.", PropKind::Float, get(&MaterialInfo::metallic),
                      put(&MaterialInfo::metallic, 0.0f, 1.0f), kept, "", 0.0f, 1.0f));
    out.push_back(row("Look", "Roughness", "0 is a mirror, 1 chalk.", PropKind::Float, get(&MaterialInfo::roughness), put(&MaterialInfo::roughness, 0.0f, 1.0f),
                      kept, "", 0.0f, 1.0f));
    if (scripts) materialLookProps(made, *scripts, out, "Look");
    // Physics: the same rows as the Inspector's "Made of", and the rest of its numbers.
    std::vector<Prop> physics;
    madeOfProps(made, physics, kept);
    for (Prop& p : physics)
        if (p.name != "Material") out.push_back(std::move(p));
    struct Num {
        const char* section;
        const char* name;
        const char* tip;
        float MaterialInfo::*field;
        const char* unit;
        float lo, hi, speed;
    };
    const Num more[] = {
        { "Made of", "Stiffness", "How stiff it is (Young's modulus): stiffer dents less from the same blow.", &MaterialInfo::young, "GPa", 0.001f, 1000.0f, 0.5f },
        { "Made of", "Bulge", "How much it bulges sideways when pressed (Poisson's ratio).", &MaterialInfo::poisson, "", 0.0f, 0.5f, 0.005f },
        { "Made of", "Crush energy", "Energy to break up a cubic metre: how big the crater a hit leaves is.", &MaterialInfo::crushEnergy, "MJ/m3", 0.0f, 100.0f, 0.05f },
        { "Made of", "Hollow wall", "The wall thickness of a hollow thing made of it (a cardboard box 5 mm): it creases and crumples as a shell. 0 = solid.",
          &MaterialInfo::shell, "m", 0.0f, 0.5f, 0.0005f },
        { "Made of", "Crack strength", "What a brittle one holds against a blow's force, per metre of wall (glass 40, brick 2).", &MaterialInfo::crackStrength,
          "MPa", 0.0f, 1000.0f, 0.5f },
        { "Made of", "Crack run", "How far cracks run on past what the blow broke, times (glass 8, brick 1).", &MaterialInfo::crackRun, "x", 0.0f, 50.0f, 0.05f },
        { "Made of", "Tear strain", "How far one blow's dent may stretch the surface before it tears (steel 0.2). 0 = never from one blow.",
          &MaterialInfo::tearStrain, "", 0.0f, 5.0f, 0.005f },
        { "Made of", "Contact time", "How long a blow lasts: its force is the impulse over this. Softer things take longer.", &MaterialInfo::contactTime, "s",
          0.00001f, 1.0f, 0.0001f },
        { "Bullets", "Resistance", "What a bullet loses per metre of it (wood 4000, brick 15000).", &MaterialInfo::bulletResistance, "J/m", 0.0f, 1.0e7f, 50.0f },
        { "Bullets", "Stops below", "A sheet as thick as the bullet is wide stops anything slower (steel 700, cardboard 6). 0: Resistance is used instead.",
          &MaterialInfo::bulletLimit, "m/s", 0.0f, 5000.0f, 1.0f },
        { "Rubble", "Friction", "How its loose pieces grip the ground and each other (concrete 0.9: rubble stops where it lands). -1: the breakable's own.",
          &MaterialInfo::rubbleFriction, "", -1.0f, 2.0f, 0.01f },
        { "Rubble", "Bounce", "How its loose pieces bounce (concrete 0.02: they thud down, not bounce like plastic). -1: the breakable's own.",
          &MaterialInfo::rubbleBounce, "", -1.0f, 1.0f, 0.005f },
        { "Rubble", "Spin loss", "How fast its loose pieces stop tumbling, per second (concrete 0.8). -1: automatic.", &MaterialInfo::rubbleSpinLoss, "1/s",
          -1.0f, 50.0f, 0.01f },
        { "Rubble", "Weight", "Gravity times this for its loose pieces, on top of the breakable's own: above 1 reads heavier.", &MaterialInfo::rubbleWeight, "x",
          0.2f, 5.0f, 0.01f },
        { "Bullets", "Ricochet under", "A bullet this close to the surface bounces off (steel 30). 0 = never.", &MaterialInfo::ricochet, "deg", 0.0f, 90.0f, 0.5f },
    };
    for (const Num& n : more)
        out.push_back(row(n.section, n.name, n.tip, PropKind::Float, get(n.field), put(n.field, n.lo, n.hi), kept, n.unit, n.lo, n.hi, n.speed));
    out.push_back(row("Hit", "Sound", "What a hit sounds like: metal, stone, wood, glass ... (empty: guessed).", PropKind::Text, get(&MaterialInfo::sound),
                      text(&MaterialInfo::sound), kept));
    out.back().choices = { "", "metal", "stone", "wood", "glass", "plastic", "flesh", "dirt", "cloth" };
    out.push_back(row("Hit", "Particles", "What flies off a hit: dust, wood_chips, sparks ... (empty: none).", PropKind::Text, get(&MaterialInfo::particles),
                      text(&MaterialInfo::particles), kept));
    out.back().choices = { "", "dust", "wood_chips", "sparks", "glass_shards", "debris" };
    // Stylise: ENGINE's stylise options (toon bands, outlines per material) land here when the engine has them.
    Prop styl = row("Stylise", "Toon look", "A cel-shaded look per material comes with the engine's stylise work; until then a copy is made toon "
                                            "with models.setToon in code.",
                    PropKind::Text, [] { return PropValue(std::string("not per material yet")); }, {}, "");
    styl.readOnly = "Waits on the engine's stylise settings (task list: stylise, toon bands).";
    out.push_back(std::move(styl));
}

void EditorModule::shadersTab() {
    MaterialEditorState& s = state();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (gui::frameCount() - s.shaderListFrame > 600) { // looked for again every ten seconds or so: a new file shows
        s.shaders = findShaders(scripts);
        s.shaderListFrame = gui::frameCount();
    }
    ui::beginSplit("##shaderSplit", 14.0f, 0.3f);
    gui::setNextItemWidth(-1.0f);
    gui::inputTextWithHint("##shaderFilter", "Search shaders", s.shaderFilter);
    ui::itemTip("Shows only the shaders whose name has these letters.");
    gui::beginChild("##shaderList", glm::vec2(0.0f, 0.0f), gui::ChildFlags::Borders);
    if (s.shaders.empty())
        ui::hint("No shader source here: this install has only the compiled shaders. The source comes with the engine's source download, "
                 "and a game's own go in its shaders/ folder.");
    std::string from;
    for (const ShaderFile& f : s.shaders) {
        if (!matches(f.name, s.shaderFilter)) continue;
        if (f.from != from) {
            from = f.from;
            gui::separatorText(from == "Engine" ? "Engine (engine/shaders)" : "Game (shaders/)");
        }
        gui::pushId(f.path.c_str());
        const std::string stage = shaderStage(f.name);
        const ui::Icon icon = stage == "compute" ? tb::Cpu : stage == "include" ? tb::FileCode : tb::Brush;
        if (ui::selectable(icon, f.name.c_str(), s.shaderPath == f.path, (stage + " shader: " + f.path).c_str()) && s.shaderPath != f.path) {
            s.shaderPath = f.path;
            std::ifstream in(f.path, std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            s.shaderSource = text.str();
            s.shaderInfo = readShader(s.shaderSource, f.name);
        }
        gui::popId();
    }
    gui::endChild();
    ui::splitNext();
    if (s.shaderPath.empty()) {
        ui::emptyState(tb::Brush, "No shader picked.", "Pick one on the left: what it takes (its parameters by set and binding) and its source show here.");
        ui::endSplit();
        return;
    }
    gui::beginChild("##shaderSide", glm::vec2(0.0f, 0.0f), 0, gui::WindowFlags::HorizontalScrollbar);
    const ShaderInfo& info = s.shaderInfo;
    const bool engine = std::any_of(s.shaders.begin(), s.shaders.end(), [&s](const ShaderFile& f) { return f.path == s.shaderPath && f.from == "Engine"; });
    if (ui::button(tb::Code, engine ? "Open in Code (read only)" : "Open in Code",
                   engine ? "Opens it in the Code view, read only: it is the engine's. Shaders are compiled with the engine (Vulkan), so a change "
                            "needs a rebuild; it is never live."
                          : "Opens it in the Code view to change it. Shaders are compiled when the game is built, so a change shows after a rebuild.")) {
        std::string why;
        if (!(engine ? openCodeReadOnly(s.shaderPath, &why) : openCode(s.shaderPath, &why))) {
            m_status = "Can't open " + s.shaderPath + ": " + why;
            m_statusUntil = float(gui::time()) + 6.0f;
        }
    }
    if (ui::section(tb::Brush, fileName(s.shaderPath).c_str(), true, "The shader's stage, version and the files it takes in.")) {
        if (ui::beginProps("##shaderWhat")) {
            ui::prop("Stage", "Which step of drawing runs it: vertex, fragment (a pixel), compute, or an include other shaders take in.");
            gui::textWrapped("%s", info.stage.c_str());
            ui::prop("GLSL", "The #version it is written for.");
            gui::textWrapped("%s", info.version.empty() ? "(an include: the shader that takes it in says)" : info.version.c_str());
            if (!info.includes.empty()) {
                std::string inc;
                for (const std::string& i : info.includes) inc += (inc.empty() ? "" : ", ") + i;
                ui::prop("Includes", "The files it takes in (#include): pick one on the left to see it.");
                gui::textWrapped("%s", inc.c_str());
            }
            ui::endProps();
        }
        ui::endSection();
    }
    if (ui::section(tb::ListDetails, "Parameters", true, "What it takes, read from its source: each with its set and binding (or location), and its note.",
                    std::to_string(info.params.size()).c_str())) {
        if (info.params.empty()) ui::hint("It declares none itself (its includes may).");
        else if (gui::beginTable("##shaderParams", 4, gui::TableFlags::RowBg | gui::TableFlags::BordersInnerV | gui::TableFlags::Resizable)) {
            gui::tableSetupColumn("Kind");
            gui::tableSetupColumn("Name");
            gui::tableSetupColumn("Where");
            gui::tableSetupColumn("Type / note");
            gui::tableHeadersRow();
            for (const ShaderParam& p : info.params) {
                gui::tableNextRow();
                gui::tableNextColumn();
                gui::textUnformatted(p.kind.c_str());
                gui::tableNextColumn();
                gui::textUnformatted(p.name.c_str());
                gui::tableNextColumn();
                std::string where;
                if (p.set >= 0) where += "set " + std::to_string(p.set);
                if (p.binding >= 0) where += (where.empty() ? "" : ", ") + std::string("binding ") + std::to_string(p.binding);
                if (p.location >= 0) where += "location " + std::to_string(p.location);
                if (p.constantId >= 0) where += "constant_id " + std::to_string(p.constantId);
                gui::textUnformatted(where.empty() ? "-" : where.c_str());
                gui::tableNextColumn();
                std::string t = p.type;
                if (!p.format.empty()) t += " (" + p.format + ")";
                if (!p.value.empty()) t += " = " + p.value;
                if (!p.note.empty()) t += "  " + p.note;
                gui::textWrapped("%s", t.c_str());
                if (!p.fields.empty()) {
                    std::string fields;
                    for (const auto& [ft, fn] : p.fields) fields += (fields.empty() ? "" : "\n") + ft + " " + fn;
                    gui::textDisabled("%s", fields.c_str());
                }
            }
            gui::endTable();
        }
        ui::endSection();
    }
    if (ui::section(tb::FileCode, "Source", true, "The shader's text, read only here (Open in Code to read it with colours and search).")) {
        // In the side's own scroll (no box of its own: a scroll inside a scroll caught the wheel and the top went out of reach).
        gui::textUnformatted(s.shaderSource.c_str(), s.shaderSource.c_str() + s.shaderSource.size());
        ui::endSection();
    }
    gui::endChild();
    ui::endSplit();
}


// A .mtl file picked in Project (E8, Kees's b68 review): each material in it on a preview ball with its values, not only
// its text. The ball is the Material Editor's, with the file's texture paths made whole (they are relative to the .mtl).
void EditorModule::mtlDetails(const std::string& path) {
    struct MtlMaterial {
        std::string name;
        glm::vec3 kd{0.8f}, ke{0.0f};
        float roughness = 0.8f, metallic = 0.0f, opacity = 1.0f;
        bool roughnessSet = false;
        std::string albedo, normal, roughMap, metalMap, glowMap;
    };
    static std::string readFor;
    static std::filesystem::file_time_type readAt{};
    static std::vector<MtlMaterial> mats;
    static int picked = 0;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(path, ec);
    if (path != readFor || t != readAt) {
        readFor = path;
        readAt = t;
        mats.clear();
        picked = 0;
        std::ifstream in(path);
        const std::filesystem::path dir = std::filesystem::path(path).parent_path();
        auto whole = [&dir](std::string rest) {
            // A map line's options (-bm 1, -s 1 1 1 ...) come before the file name: the last word is the file.
            const size_t sp = rest.find_last_of(" \t");
            if (sp != std::string::npos) rest = rest.substr(sp + 1);
            std::filesystem::path p(rest);
            std::error_code e;
            if (p.is_relative()) p = dir / p;
            return std::filesystem::is_regular_file(p, e) ? p.lexically_normal().string() : std::string();
        };
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::istringstream ls(line);
            std::string key;
            ls >> key;
            std::string rest;
            std::getline(ls >> std::ws, rest);
            if (key == "newmtl") {
                mats.push_back({});
                mats.back().name = rest;
                continue;
            }
            if (mats.empty()) continue;
            MtlMaterial& m = mats.back();
            std::istringstream v(rest);
            if (key == "Kd") v >> m.kd.x >> m.kd.y >> m.kd.z;
            else if (key == "Ke") v >> m.ke.x >> m.ke.y >> m.ke.z;
            else if (key == "Pr") { v >> m.roughness; m.roughnessSet = true; }
            else if (key == "Pm") v >> m.metallic;
            else if (key == "d") v >> m.opacity;
            else if (key == "Tr") { float tr = 0.0f; v >> tr; m.opacity = 1.0f - tr; }
            else if (key == "Ns" && !m.roughnessSet) { float ns = 0.0f; v >> ns; m.roughness = std::clamp(std::sqrt(2.0f / (std::max(ns, 0.0f) + 2.0f)), 0.0f, 1.0f); }
            else if (key == "map_Kd") m.albedo = whole(rest);
            else if (key == "norm" || key == "map_Bump" || key == "map_bump" || key == "bump") m.normal = whole(rest);
            else if (key == "map_Pr") m.roughMap = whole(rest);
            else if (key == "map_Pm") m.metalMap = whole(rest);
            else if (key == "map_Ke") m.glowMap = whole(rest);
        }
    }
    if (mats.empty()) {
        ui::hintf("No materials in it (no newmtl line).");
        return;
    }
    const float fs = gui::fontSize();
    picked = std::clamp(picked, 0, int(mats.size()) - 1);
    if (mats.size() > 1) {
        ui::inlineLabel("Material");
        gui::setNextItemWidth(-FLT_MIN);
        if (gui::beginCombo("##mtlPick", mats[size_t(picked)].name.c_str())) {
            for (int k = 0; k < int(mats.size()); ++k)
                if (gui::selectable(mats[size_t(k)].name.c_str(), k == picked)) picked = k;
            gui::endCombo();
        }
        ui::explain("Material", "The file holds several materials: which one the ball and the table show.");
    }
    const MtlMaterial& m = mats[size_t(picked)];
    if (auto* thumbs = m_app ? m_app->getModule<ThumbnailModule>() : nullptr) {
        const std::string ball = previewFile(previewMtl(m.kd, m.metallic, m.roughness, m.ke, m.albedo, m.normal, m.roughMap, m.metalMap, m.glowMap));
        const float side = std::min(fs * 12.0f, gui::contentRegionAvail().x);
        const glm::vec2 at = gui::cursorScreenPos() + glm::vec2((gui::contentRegionAvail().x - side) * 0.5f, 0.0f);
        gui::dummy(glm::vec2(gui::contentRegionAvail().x, side));
        gui::DrawList dl = gui::windowDrawList();
        dl.addRectFilled(at, at + glm::vec2(side), ui::colour(ui::Colour::Night), fs * 0.3f);
        const ThumbnailModule::View v = ball.empty() ? ThumbnailModule::View{} : thumbs->get(ball, "", [] { return ModelLoadOptions{}; });
        if (v.state == ThumbnailModule::State::Ready && v.texture) dl.addImage(gui::TextureId(v.texture), at, at + glm::vec2(side), v.uv0, v.uv1);
        else dl.addText(at + glm::vec2(fs * 0.5f), ui::colour(ui::Colour::Muted), v.state == ThumbnailModule::State::Failed ? "no preview" : "...");
        ui::itemTip("The material on a ball, lit as the asset pictures are.");
    }
    if (gui::beginTable("##mtlDetails", 2, gui::TableFlags::SizingStretchProp)) {
        auto row = [](const char* key, const std::string& value, const char* tip) {
            gui::tableNextRow();
            gui::tableSetColumnIndex(0);
            gui::textDisabled("%s", key);
            gui::setItemTooltip("%s", tip);
            gui::tableSetColumnIndex(1);
            gui::textUnformatted(value.empty() ? "-" : value.c_str());
        };
        char buf[96];
        std::snprintf(buf, sizeof buf, "%.3f %.3f %.3f", double(m.kd.x), double(m.kd.y), double(m.kd.z));
        row("Colour (Kd)", buf, "The base colour, red green blue 0..1.");
        std::snprintf(buf, sizeof buf, "%.2f", double(m.roughness));
        row(m.roughnessSet ? "Roughness (Pr)" : "Roughness (from Ns)", buf, "0 is a mirror, 1 is chalk. Older files give shininess (Ns), turned into roughness.");
        std::snprintf(buf, sizeof buf, "%.2f", double(m.metallic));
        row("Metallic (Pm)", buf, "0 for paint, wood and stone; 1 for bare metal.");
        std::snprintf(buf, sizeof buf, "%.3f %.3f %.3f", double(m.ke.x), double(m.ke.y), double(m.ke.z));
        row("Glow (Ke)", m.ke == glm::vec3(0.0f) ? "none" : buf, "Light it gives off itself.");
        std::snprintf(buf, sizeof buf, "%.2f", double(m.opacity));
        row("Opacity (d)", buf, "1 is solid; less lets light through.");
        auto map = [&row](const char* key, const std::string& file, const char* tip) {
            row(key, file.empty() ? "none" : std::filesystem::path(file).filename().string(), tip);
        };
        map("Albedo map", m.albedo, "The colour picture (map_Kd).");
        map("Normal map", m.normal, "Small bumps (norm or map_Bump).");
        map("Roughness map", m.roughMap, "Roughness per pixel (map_Pr).");
        map("Metallic map", m.metalMap, "Metal per pixel (map_Pm).");
        map("Glow map", m.glowMap, "Glow per pixel (map_Ke).");
        gui::endTable();
    }
}

} // namespace khy
