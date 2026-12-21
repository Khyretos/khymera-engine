// Surfaces in the editor (task 158-7, docs/EDITOR.md "Surfaces").
//
// Kees: "pick a wall: its front and back face shown, each mesh's material and
// textures in the inspector, swap a texture or material from a texture
// browser, kept per copy or per asset." The Surfaces section lists the picked
// model's materials (colour, albedo and other maps, cut-out) and the meshes
// on each, and swaps its texture for one copy or every copy of its asset
// (ScriptModule::setSurfaceTexture, kept by Save). Faces draws the biggest
// triangles' fronts (green, along the normal) and backs (red) in the scene
// view, so a wall built the wrong way round shows at once. Assets lists the
// textures beside the picked model's own and in the game's folder.
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using Kind = EditorModule::Item::Kind;

namespace {
constexpr const char* kTexturePayload = "KHY_TEXTURE"; // a texture file dragged from Assets onto a model's Surfaces section
constexpr size_t kMaxTexturesPerFolder = 300;
constexpr size_t kFaceMarks = 48; // the biggest triangles shown by Faces

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isImage(const std::filesystem::path& p) {
    const std::string e = lower(p.extension().string());
    return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp";
}

// The images in a folder, sorted, read once per folder (a pack's Textures folder holds hundreds).
std::map<std::string, std::vector<std::string>>& imageCache() {
    static std::map<std::string, std::vector<std::string>> cache;
    return cache;
}

const std::vector<std::string>& imagesIn(const std::string& folder) {
    auto& cache = imageCache();
    auto [it, added] = cache.try_emplace(folder);
    if (added) {
        std::error_code ec;
        // Its sub-folders too, a few deep: many packs keep Textures/Alts, Textures/Characters ... (G548: every pack's
        // Textures folder showed as a heading with nothing under it).
        std::filesystem::recursive_directory_iterator walk(folder, std::filesystem::directory_options::skip_permission_denied, ec), end;
        for (; !ec && walk != end; walk.increment(ec)) {
            if (it->second.size() >= kMaxTexturesPerFolder) break;
            if (walk->is_directory(ec) && walk.depth() >= 2) walk.disable_recursion_pending();
            else if (walk->is_regular_file(ec) && isImage(walk->path())) it->second.push_back(walk->path().string());
        }
        std::sort(it->second.begin(), it->second.end());
    }
    return it->second;
}

// The folders a model's textures come from (its albedo maps'), each once.
std::vector<std::string> textureFolders(const ModelData& d) {
    std::set<std::string> seen;
    std::vector<std::string> out;
    for (const ModelMaterial& m : d.materials) {
        if (m.albedoTexture.empty()) continue;
        const std::string f = std::filesystem::path(m.albedoTexture).parent_path().string();
        if (!f.empty() && seen.insert(f).second) out.push_back(f);
    }
    return out;
}

// The biggest triangles of a model, model space, for the Faces marks: centre, unit normal (by the winding: front), size.
struct FaceMark {
    glm::vec3 centre, normal;
    float size;
};
const std::vector<FaceMark>& faceMarks(uint32_t model, const ModelData& d) {
    static std::unordered_map<uint32_t, std::vector<FaceMark>> cache;
    auto [it, added] = cache.try_emplace(model);
    if (!added) return it->second;
    std::vector<FaceMark> all;
    for (const ModelMesh& mesh : d.meshes) {
        if (mesh.skinned) continue; // a skinned mesh's vertices are not in model space
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const glm::vec3 a = mesh.vertices[mesh.indices[i]].position, b = mesh.vertices[mesh.indices[i + 1]].position,
                            c = mesh.vertices[mesh.indices[i + 2]].position;
            const glm::vec3 n = glm::cross(b - a, c - a);
            const float area2 = glm::length(n);
            if (area2 < 1e-8f) continue;
            all.push_back({ (a + b + c) / 3.0f, n / area2, std::sqrt(area2 * 0.5f) });
        }
    }
    const size_t keep = std::min(all.size(), kFaceMarks);
    std::partial_sort(all.begin(), all.begin() + std::ptrdiff_t(keep), all.end(), [](const FaceMark& x, const FaceMark& y) { return x.size > y.size; });
    all.resize(keep);
    it->second = std::move(all);
    return it->second;
}

std::string fileName(const std::string& path) { return std::filesystem::path(path).filename().string(); }
} // namespace

// ---------------------------------------------------------------- set from Lua or the section

bool EditorModule::setSelectedTexture(const std::string& file, bool everyCopy, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !m_hasSelection || m_selected.kind != Kind::Model) {
        if (why) *why = "pick a model first";
        return false;
    }
    const uint32_t inst = m_selected.id;
    bool wasEvery = false;
    const std::string before = scripts->surfaceTexture(inst, &wasEvery);
    std::string err;
    if (!scripts->setSurfaceTexture(inst, file, everyCopy, &err)) {
        if (why) *why = err;
        return false;
    }
    const std::string after = scripts->storedTexturePath(file);
    // One undo step: the texture as it was (for the same scope) and as it is.
    m_undo.push({ "texture " + (after.empty() ? std::string("reset") : fileName(after)),
                  [this, inst, before, everyCopy] {
                      if (auto* s = m_app->getModule<ScriptModule>()) s->setSurfaceTexture(inst, s->resolveTexture(before), everyCopy);
                  },
                  [this, inst, after, everyCopy] {
                      if (auto* s = m_app->getModule<ScriptModule>()) s->setSurfaceTexture(inst, s->resolveTexture(after), everyCopy);
                  } });
    (void)wasEvery;
    return true;
}

bool EditorModule::setSelectedPaint(const Paint& paint, bool everyCopy, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !m_hasSelection || m_selected.kind != Kind::Model) {
        if (why) *why = "pick a model first";
        return false;
    }
    const uint32_t inst = m_selected.id;
    const Paint before = m_paintDragging ? m_paintEditing : scripts->surfacePaint(inst);
    m_paintDragging = false;
    if (!scripts->setSurfacePaint(inst, paint, everyCopy, why)) return false;
    Paint after = paint;
    after.decal = scripts->storedTexturePath(paint.decal);
    if (after == before) return true;
    // One undo step: the paint as it was and as it is (decals kept as stored, found again on undo).
    m_undo.push({ "paint",
                  [this, inst, before, everyCopy] {
                      if (auto* s = m_app->getModule<ScriptModule>()) {
                          Paint p = before;
                          p.decal = s->resolveTexture(before.decal);
                          s->setSurfacePaint(inst, p, everyCopy);
                      }
                  },
                  [this, inst, after, everyCopy] {
                      if (auto* s = m_app->getModule<ScriptModule>()) {
                          Paint p = after;
                          p.decal = s->resolveTexture(after.decal);
                          s->setSurfacePaint(inst, p, everyCopy);
                      }
                  } });
    return true;
}

// ---------------------------------------------------------------- faces in the scene view

void EditorModule::surfaceOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_showFaces || !m_hasSelection || m_selected.kind != Kind::Model) return;
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    const auto model = models->instanceModel(m_selected.id);
    const ModelData* d = models->model(model);
    if (!d) return;
    const glm::mat4 at = models->transform(m_selected.id);
    const glm::mat3 normalM = glm::transpose(glm::inverse(glm::mat3(at)));
    const uint32_t front = ui::colour(ui::Colour::Good), back = ui::colour(ui::Colour::Bad, 0.8f);
    const float scale = std::cbrt(std::abs(glm::determinant(glm::mat3(at))));
    for (const FaceMark& f : faceMarks(uint32_t(model), *d)) {
        const glm::vec3 c = glm::vec3(at * glm::vec4(f.centre, 1.0f));
        const glm::vec3 n = glm::normalize(normalM * f.normal);
        const float len = std::clamp(f.size * scale * 0.5f, 0.08f, 0.8f);
        glm::vec2 pc, pf, pb;
        if (!editor::projectPoint(viewProj, rect, c, pc)) continue;
        if (editor::projectPoint(viewProj, rect, c + n * len, pf)) dl.addLine(glm::vec2(pc.x, pc.y), glm::vec2(pf.x, pf.y), front, 2.0f);
        if (editor::projectPoint(viewProj, rect, c - n * len * 0.4f, pb)) dl.addLine(glm::vec2(pc.x, pc.y), glm::vec2(pb.x, pb.y), back, 2.0f);
        dl.addCircleFilled(glm::vec2(pc.x, pc.y), 2.5f, front);
    }
}

// ---------------------------------------------------------------- the inspector's Surfaces section

void EditorModule::surfaceInspector(const Item& item) {
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!models || item.kind != Kind::Model) return;
    const auto model = models->instanceModel(item.id);
    const ModelData* d = models->model(model);
    if (!d) return;
    const float fs = gui::fontSize();
    ui::Section sec(tb::Palette, "Surfaces", true, nullptr);
    ui::explain("Surfaces", "What this model is painted with: each material, its colour and its images (albedo, normal, roughness, metallic), "
                            "and how many meshes and triangles use it. Swap its texture below for this copy or every copy.");
    if (!sec) return;
    ui::toggle(tb::FlipVertical, "Show faces", &m_showFaces,
               "Marks its biggest triangles in the scene view: green along the way each faces (its front, the side that is drawn and lit), red behind "
               "(its back). A wall that shows red toward the room is built the wrong way round.");

    // The materials, with the meshes on each.
    std::vector<size_t> meshes(d->materials.size(), 0), tris(d->materials.size(), 0);
    for (const ModelMesh& m : d->meshes)
        if (m.material < d->materials.size()) {
            ++meshes[m.material];
            tris[m.material] += m.indices.size() / 3;
        }
    const std::string override = models->textureOverride(item.id);
    for (size_t i = 0; i < d->materials.size(); ++i) {
        const ModelMaterial& mat = d->materials[i];
        gui::pushId(int(2000 + i));
        gui::colorButton("##c", glm::vec4(mat.baseColor.r, mat.baseColor.g, mat.baseColor.b, 1.0f), gui::ColorEditFlags::NoTooltip, glm::vec2(fs, fs));
        gui::sameLine();
        gui::text("%s", mat.name.empty() ? "(no name)" : mat.name.c_str());
        gui::sameLine();
        gui::textDisabled("%zu mesh%s, %zu tris", meshes[i], meshes[i] == 1 ? "" : "es", tris[i]);
        char tip[1024];
        std::snprintf(tip, sizeof tip, "Colour %.2f %.2f %.2f, metallic %.2f, roughness %.2f%s%s%s", double(mat.baseColor.r), double(mat.baseColor.g), double(mat.baseColor.b), double(mat.metallic),
                      double(mat.roughness), mat.alphaTest ? ", cut-out (the albedo's alpha cuts holes)" : "", mat.opaque ? ", opaque" : "",
                      glm::length(mat.emissive) > 0.0f ? ", glows" : "");
        ui::tip(tip);
        const std::string albedo = !override.empty() && !mat.albedoTexture.empty() ? override : mat.albedoTexture;
        gui::indent(fs * 1.2f);
        if (!albedo.empty()) {
            const float x0 = gui::cursorPosX(); // the section's indent: a fixed column from the window's edge overlapped the name
            gui::textDisabled("albedo");
            gui::sameLine(x0 + fs * 5.5f);
            gui::textColored(gui::toVec4(ui::colour(albedo == override ? ui::Colour::Neon : ui::Colour::Mist)), "%s", fileName(albedo).c_str());
            ui::tip((albedo + (albedo == override ? "\nSwapped in for this model (below)." : "")).c_str());
        } else if (!mat.albedoTextureOriginal.empty()) {
            ui::message(ui::Colour::Warn, ("Albedo not found: " + fileName(mat.albedoTextureOriginal)).c_str());
            ui::tip(("The file names " + mat.albedoTextureOriginal + ", which is not on this machine: the colour alone is drawn.").c_str());
        } else {
            gui::textDisabled("no albedo: colour only");
        }
        for (const auto& [label, path] : { std::pair<const char*, const std::string*>{ "normal", &mat.normalTexture }, { "rough", &mat.roughnessTexture },
                                           { "metal", &mat.metallicTexture }, { "glow", &mat.emissiveTexture } })
            if (!path->empty()) {
                const float x0 = gui::cursorPosX();
                gui::textDisabled("%s", label);
                gui::sameLine(x0 + fs * 5.5f);
                gui::textUnformatted(fileName(*path).c_str());
                ui::tip(path->c_str());
            }
        gui::unindent(fs * 1.2f);
        gui::popId();
    }

    if (!scripts) return;
    paintInspector(item);
    // Another texture: for this copy or every copy of its asset.
    gui::spacing();
    gui::textDisabled("Texture");
    ui::explain("Texture", "Draw this model with another image in place of its albedo textures: Synty packs ship recoloured versions of one atlas "
                           "(Texture_01_A, _B, _C). Kept by Save; drop a texture from Assets > Textures here, or pick one of the list.");
    bool every = false;
    const std::string stored = scripts->surfaceTexture(item.id, &every);
    if (stored.empty()) gui::textDisabled("Its own");
    else gui::textColored(gui::toVec4(ui::colour(ui::Colour::Neon)), "%s (%s)", fileName(stored).c_str(), every ? "every copy" : "this copy");
    if (!stored.empty()) ui::tip(stored.c_str());
    if (gui::beginDragDropTarget()) {
        if (gui::Payload p; gui::acceptDragDropPayload(kTexturePayload, p)) {
            std::string why;
            if (!setSelectedTexture(std::string(static_cast<const char*>(p.data), size_t(p.size)), m_textureEveryCopy, &why)) {
                m_status = "Texture not set: " + why;
                m_statusUntil = float(gui::time()) + 5.0f;
            }
        }
        gui::endDragDropTarget();
    }
    gui::checkbox("Every copy", &m_textureEveryCopy);
    ui::explain("Every copy", "On: the texture goes to every copy of this asset (kept by its asset name). Off: only this copy (a model a script or the "
                              "editor placed). A copy's own texture wins over its asset's.");
    if (!stored.empty()) {
        gui::sameLine();
        if (ui::button(tb::ArrowBackUp, "Its own", "Back to the model's own textures (for this copy, or every copy when Every copy is on).")) {
            std::string why;
            if (!setSelectedTexture({}, m_textureEveryCopy, &why)) {
                m_status = "Not reset: " + why;
                m_statusUntil = float(gui::time()) + 5.0f;
            }
        }
    }
    // The images beside its own textures: the pack's recoloured atlases.
    const std::vector<std::string> folders = textureFolders(*d);
    if (folders.empty()) return;
    const bool nearOpen = gui::treeNode("##near", "Beside its textures (%s)", fileName(folders.front()).c_str());
    ui::tip("The other images in the folders of its own textures (a pack's recoloured atlases): click one to draw the model with it.");
    if (nearOpen) {
        const std::string current = scripts->resolveTexture(stored);
        for (const std::string& folder : folders)
            for (const std::string& img : imagesIn(folder)) {
                const bool on = img == current;
                if (gui::selectable(fileName(img).c_str(), on)) {
                    std::string why;
                    if (!setSelectedTexture(img, m_textureEveryCopy, &why)) {
                        m_status = "Texture not set: " + why;
                        m_statusUntil = float(gui::time()) + 5.0f;
                    }
                }
                ui::tip((img + "\nClick: draw this model with it (" + (m_textureEveryCopy ? "every copy" : "this copy") + ").").c_str());
                gui::treeLeafItem(); // the folder's guide line reaches the row
            }
        gui::treePop();
    }
}

// ---------------------------------------------------------------- Surfaces > Paint (G448)

void EditorModule::paintInspector(const Item& item) {
    auto* scripts = m_app->getModule<ScriptModule>();
    auto* models = m_app->getModule<ModelModule>();
    const uint32_t slots = models->paintSlots(models->instanceModel(item.id));
    if (!slots) return; // nothing to paint: no material named Paint, Paint2, Paint3 or Decal
    const float fs = gui::fontSize();
    gui::spacing();
    gui::textDisabled("Paint");
    ui::explain("Paint", "This model's own colours: the parts made of the materials named Paint, Paint2 and Paint3 take the main, secondary and "
                         "tertiary colour, the one named Decal a picture (a logo, a number). Kept by Save, for this copy or every copy (Every copy "
                         "below); scripts set the same with models.paint and vehicle.paint.");
    bool every = false;
    const Paint stored = scripts->surfacePaint(item.id, &every);
    Paint shown = models->paint(item.id); // what it draws (a script's paint too)
    std::string why;
    auto commit = [&](const Paint& p) {
        if (!setSelectedPaint(p, m_textureEveryCopy, &why)) {
            m_status = "Paint not set: " + why;
            m_statusUntil = float(gui::time()) + 5.0f;
        }
    };
    gui::pushId("paint");
    const std::pair<PaintSlot, const char*> rows[] = { { PaintSlot::Main, "Main" }, { PaintSlot::Secondary, "Secondary" }, { PaintSlot::Tertiary, "Tertiary" } };
    for (const auto& [slot, label] : rows) {
        if (!(slots & (1u << static_cast<unsigned>(slot)))) continue;
        std::optional<glm::vec3>& colour = slot == PaintSlot::Main ? shown.main : slot == PaintSlot::Secondary ? shown.secondary : shown.tertiary;
        float rgb[3] = { 1.0f, 1.0f, 1.0f };
        if (colour) { rgb[0] = colour->r; rgb[1] = colour->g; rgb[2] = colour->b; }
        // room for the label and the arrow beside it (the arrow ran off the panel's edge in a 355 px Inspector)
        gui::setNextItemWidth(std::max(fs * 6.0f, gui::contentRegionAvail().x - fs * 8.0f));
        const bool changed = gui::colorEdit3(label, rgb);
        const bool started = gui::isItemActive() && !m_paintDragging;
        if (started) {
            m_paintEditing = stored;
            m_paintDragging = true;
        }
        if (changed) {
            colour = glm::vec3(rgb[0], rgb[1], rgb[2]);
            models->setPaint(item.id, scripts->resolvedPaint(shown)); // live while dragging; kept when let go
        }
        if (gui::isItemDeactivatedAfterEdit()) commit(shown);
        if (colour) {
            gui::sameLine();
            gui::pushId(label);
            if (ui::button(tb::ArrowBackUp, "##own", "This part's own colour again.")) {
                colour.reset();
                commit(shown);
            }
            gui::popId();
        }
    }
    if (slots & (1u << static_cast<unsigned>(PaintSlot::Decal))) {
        gui::textUnformatted("Decal");
        gui::sameLine();
        if (shown.decal.empty()) gui::textDisabled("its own (drop a picture here)");
        else gui::textColored(gui::toVec4(ui::colour(ui::Colour::Neon)), "%s", fileName(shown.decal).c_str());
        ui::tip("The picture on the part made of the material named Decal: drop one from Assets > Textures here.");
        if (gui::beginDragDropTarget()) {
            if (gui::Payload p; gui::acceptDragDropPayload(kTexturePayload, p)) {
                shown.decal = std::string(static_cast<const char*>(p.data), size_t(p.size));
                commit(shown);
            }
            gui::endDragDropTarget();
        }
        if (!shown.decal.empty()) {
            gui::sameLine();
            if (ui::button(tb::ArrowBackUp, "##decal", "The decal part's own picture again.")) {
                shown.decal.clear();
                commit(shown);
            }
        }
    }
    if (!stored.empty()) gui::textDisabled("Kept for %s", every ? "every copy" : "this copy");
    else if (!shown.empty()) gui::textDisabled("Set by a script: not kept (change it here to keep it)");
    gui::popId();
}

// ---------------------------------------------------------------- Assets: textures

void EditorModule::surfaceAssets() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!scripts || !models) return;
    std::vector<std::string> folders;
    if (const std::string game = scripts->projectFolder(); !game.empty())
        for (const char* sub : { "textures", "models" }) {
            std::error_code ec;
            const std::filesystem::path f = std::filesystem::path(game) / sub;
            if (std::filesystem::is_directory(f, ec)) folders.push_back(f.string());
        }
    // Every installed pack's texture folders too (Kees 2026-12-04: "I do not see anything about textures if we imported so
    // many Synty models"): they were listed only beside a picked model of that pack.
    if (const AssetCatalog* cat = scripts->catalogIfReady())
        for (const CatalogPack& pack : cat->packs)
            for (const std::string& f : pack.textureDirs)
                if (std::find(folders.begin(), folders.end(), f) == folders.end()) folders.push_back(f);
    for (const std::string& f : m_textureShownFolders) // folders Show in Assets brought a picture from
        if (std::find(folders.begin(), folders.end(), f) == folders.end()) folders.push_back(f);
    if (m_hasSelection && m_selected.kind == Kind::Model)
        if (const ModelData* d = models->model(models->instanceModel(m_selected.id)))
            for (const std::string& f : textureFolders(*d))
                if (std::find(folders.begin(), folders.end(), f) == folders.end()) folders.push_back(f);
    // Show in Assets on a picture (E2): open this section, then pick and outline the file in it (or say why it is not here).
    if (!m_assetReveal.empty() && fileKind(m_assetReveal) == "picture") {
        std::error_code ec;
        const std::filesystem::path want = std::filesystem::weakly_canonical(m_assetReveal, ec);
        // Any picture of the game: its folder joins the list (read again, so a file added since shows).
        const std::string parent = std::filesystem::path(m_assetReveal).parent_path().string();
        imageCache().erase(parent);
        if (std::find(folders.begin(), folders.end(), parent) == folders.end()) {
            folders.push_back(parent);
            m_textureShownFolders.push_back(parent);
        }
        bool here = false;
        for (const std::string& folder : folders)
            for (const std::string& img : imagesIn(folder))
                if (std::filesystem::weakly_canonical(img, ec) == want) here = true;
        if (here) {
            m_texturePicked = m_assetReveal;
            ui::reveal("Textures"); // opens the section; the row is outlined next
            m_textureReveal = fileName(m_assetReveal);
        } else {
            m_builderNote = fileName(m_assetReveal) + " is not one of the textures here: this list holds the game's textures/ and models/ folders "
                            "and the images beside the picked model's textures.";
        }
        m_assetReveal.clear();
    }
    // A section like every other group (docs/editor-ui-guidelines.md rule 3), folded at first.
    if (!ui::section(tb::Palette, "Textures", false,
                     "Images in the game's textures/ and models/ folders, every installed pack's texture folders and beside the picked "
                     "model's own textures (a pack's recoloured atlases). Drag one onto the Inspector's Surfaces > Texture to paint the picked model with it."))
        return;
    const std::string filter = lower(m_assetFilter);
    // Each folder under its owner's name (the game, or the pack): a folder name alone read "Textures" twenty times (G548).
    const std::string game = scripts->projectFolder();
    const AssetCatalog* cat = scripts->catalogIfReady();
    auto ownerOf = [&](const std::string& folder) {
        std::error_code ec;
        const std::filesystem::path f(folder);
        auto under = [&](const std::string& root, std::string* rest) {
            if (root.empty()) return false;
            const std::filesystem::path r = f.lexically_relative(root);
            if (r.empty() || r.generic_string().rfind("..", 0) == 0) return false;
            *rest = r.generic_string();
            return true;
        };
        std::string rest;
        if (cat)
            for (const CatalogPack& pack : cat->packs)
                if (under(pack.root, &rest)) return pack.name + ": " + rest;
        if (under(game, &rest)) return "This game: " + rest;
        return f.parent_path().filename().string() + "/" + f.filename().string();
    };
    int shown = 0, emptyFolders = 0;
    std::set<std::string> listed; // a picture in two listed folders (a Textures folder inside another): once
    for (const std::string& folder : folders) {
        std::vector<const std::string*> rows;
        for (const std::string& img : imagesIn(folder)) {
            if (!filter.empty() && lower(fileName(img)).find(filter) == std::string::npos) continue;
            if (listed.insert(img).second) rows.push_back(&img);
        }
        if (rows.empty()) {
            ++emptyFolders; // a folder with no picture (or none matching): no heading for it
            continue;
        }
        const std::string owner = ownerOf(folder);
        if (!m_textureReveal.empty())
            for (const std::string* img : rows)
                if (fileName(*img) == m_textureReveal) gui::setNextItemOpen(true); // Show in Assets: its folder opens
        const bool open = gui::treeNodeEx(folder.c_str(), gui::TreeNodeFlags::SpanAvailWidth | (filter.empty() ? 0 : gui::TreeNodeFlags::DefaultOpen),
                                          "%s  (%zu)", owner.c_str(), rows.size());
        ui::tip(folder.c_str());
        if (!open) {
            shown += int(rows.size());
            continue;
        }
        for (const std::string* imgp : rows) {
            const std::string& img = *imgp;
            const std::string n = fileName(img);
            gui::selectable(n.c_str(), img == m_texturePicked);
            if (gui::isItemClicked()) m_texturePicked = img;
            gui::treeLeafItem(); // the folder's guide line reaches the row
            if (!m_textureReveal.empty() && n == m_textureReveal) {
                ui::reveal(n.c_str()); // the section is open now: the row's turn (outlined from the next frame)
                m_textureReveal.clear();
            }
            ui::revealItem(n.c_str());
            if (gui::beginDragDropSource()) {
                gui::setDragDropPayload(kTexturePayload, img.data(), img.size());
                gui::text("Texture %s", n.c_str());
                gui::textDisabled("Let go over Inspector > Surfaces > Texture");
                gui::endDragDropSource();
            }
            ui::tip(img.c_str());
            fileHoverPreview(img); // the picture itself under the path
            ++shown;
        }
        gui::treePop();
    }
    if (shown == 0) ui::hint(filter.empty() ? "No pictures in the game's textures/ and models/ folders or its packs." : "No picture's name has that in it.");
    else if (emptyFolders > 0) ui::hintf("%d folder%s with no picture%s left out.", emptyFolders, emptyFolders == 1 ? "" : "s", filter.empty() ? "" : " matching");
    ui::endSection();
}

} // namespace khy
