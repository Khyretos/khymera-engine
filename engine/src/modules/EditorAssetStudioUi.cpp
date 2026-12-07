// The Assets view's middle (Kees 2026-12-06: "every screen needs its purpose"; the Assets view showed the game and the same
// list as the Scene side bar): the asset browser on the left, the picked model on the right, big and turned with the mouse,
// with how it loads (its pack, its textures), what is in the file, its materials and Place. The stage (the game) stays beside
// it, where a placed copy shows its axes and grips for the Asset panel below.
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/AssetCatalog.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/SceneLoader.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <filesystem>
#include <string>

namespace khy {

namespace {
namespace tb = ui::icons::tb;
} // namespace

void EditorModule::assetStudioPanel() {
    if (!m_showAssetStudio) return;
    const std::string title = std::string(ui::utf8(tb::Package).s) + "  Asset studio" + editor_windows::kAssetStudio;
    if (!gui::begin(title.c_str(), &m_showAssetStudio)) {
        gui::end();
        return;
    }
    // Wide: the browser and the picked model side by side, each scrolling on its own. Narrow: the picked model on top, the
    // browser under it (a browser in a child of the whole height would push the model out of sight).
    ui::beginSplit("##assetStudio", 20.0f, 0.5f);
    const bool wide = ui::splitIsWide();
    if (wide) {
        gui::beginChild("##assetBrowser", glm::vec2(0.0f, 0.0f));
        assetsView(); // the browser: prefabs, surfaces, models, from the game and its packs
        gui::endChild();
        ui::splitNext();
        gui::beginChild("##assetPicked", glm::vec2(0.0f, 0.0f));
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const AssetCatalog* cat = scripts ? scripts->catalogIfReady() : nullptr;
    const CatalogAsset* a = nullptr;
    // The pick by its file (a click in the browser), else by its name (Place's arrows, editor.model): "pack/name", or a bare name.
    if (cat && !m_assetPickedPath.empty())
        for (const CatalogAsset& c : cat->assets)
            if (c.pack == m_assetPickedPack && std::filesystem::path(c.path).lexically_normal().generic_string() == m_assetPickedPath) a = &c;
    if (cat && !a && !m_assetPicked.empty())
        for (const CatalogAsset& c : cat->assets)
            if ((c.pack.empty() ? c.name : c.pack + "/" + c.name) == m_assetPicked) a = &c;
    if (!a && !wide) {
        ui::hintf("Pick a model in the list below: it shows here big, and turns when you drag it.");
    } else if (!a) {
        ui::emptyState(tb::Package, "Pick a model in the list",
                       "It shows here big, in a small studio: drag to turn it round. Its file, its pack's textures and its materials are listed "
                       "under it, and Place puts a copy in the scene beside.");
    } else {
        ui::heading(tb::Package, a->name.c_str());
        gui::textDisabled("%s%s%s", a->pack.empty() ? "the game's own" : a->pack.c_str(), a->category.empty() ? "" : ", ", a->category.c_str());
        ui::explain("Where it is from", "Its pack (or the game's own assets folder) and the kind of thing the pack files it under.");
        turnPreview(a->path, [cat, a] { return packLoadOptions(*cat, *a); }, 28.0f);
        if (ui::button(tb::Plus, "Place", "Puts a copy in the middle of the stage beside and picks it: its axes, grips and use are then set in the "
                                          "Asset panel below. Ctrl+Z takes it away again."))
            placeAtViewCentre(m_assetPicked);
        gui::sameLine();
        if (ui::button(tb::Palette, "Edit materials", "Opens the Material Editor on this model's materials: colour, metal, roughness, glow, maps; "
                                                      "live on every copy, kept beside the model (the file stays as it is).") &&
            !editMaterialsOfFile(a->path)) {
            m_status = "Can't load " + a->path + " to edit its materials (Output says why).";
            m_statusUntil = float(gui::time()) + 6.0f;
        }
        if (ui::section(tb::Download, "How it loads", true, "What the engine does when it reads this file: the pack's textures it is given.")) {
            const ModelLoadOptions o = packLoadOptions(*cat, *a);
            if (ui::beginProps("##assetLoads")) {
                ui::prop("File", "The model file.");
                gui::textWrapped("%s", a->path.c_str());
                ui::prop("Pack texture", "The texture a material gets when its own is missing (asset-store packs share one atlas).");
                gui::textWrapped("%s", o.fallbackTexture.empty() ? "none" : std::filesystem::path(o.fallbackTexture).filename().string().c_str());
                ui::prop("Its own texture", "A texture made for this model, which wins over the pack's.");
                gui::textWrapped("%s", o.assetTexture.empty() ? "none" : std::filesystem::path(o.assetTexture).filename().string().c_str());
                ui::prop("Untextured parts", "Whether parts that name no texture get the pack's atlas too (Synty packs map every part onto it).");
                gui::textUnformatted(o.atlasForUntextured ? "the pack's atlas" : "their plain colour");
                ui::prop("Texture folders", "Where textures the file names are looked for, besides its own folder.");
                gui::textWrapped("%zu", o.textureSearchPaths.size());
                ui::prop("Skinned", "A character or anything with bones that bend.");
                gui::textUnformatted(a->skinned ? "yes" : "no");
                ui::endProps();
            }
            ui::endSection();
        }
        if (ui::section(tb::InfoCircle, "In the file", true, "What the file holds: parts, triangles, materials, bones, animations.")) {
            modelDetails(a->path);
            ui::endSection();
        }
    }
    if (wide) gui::endChild();
    else {
        ui::splitNext();
        assetsView();
    }
    ui::endSplit();
    gui::end();
}

} // namespace khy
