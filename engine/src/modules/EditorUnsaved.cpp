// What the editor holds unsaved, in one list (code review R31): Save (Ctrl+S), the question before closing the window,
// Switch project, Restart now and Play all read it. Before this list Save knew some panels and the close question others:
// the town layout, the 2D maps, the city, the streamed world and a baked material were undo steps Save did not write, and
// it said "Saved" and took the star away all the same.
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/ParticleLibrary.h"
#include "khy/ScriptTerrain.h"
#include "khy/modules/ScriptModule.h"

#include <string>
#include <utility>
#include <vector>

namespace khy {

std::vector<UnsavedKind> EditorModule::unsavedKinds() {
    using Message = std::string*;
    std::vector<UnsavedKind> kinds;
    auto add = [&kinds](const char* name, std::function<bool()> changed, std::function<bool(Message)> save) {
        kinds.push_back({ name, std::move(changed), std::move(save) });
    };
    add("mood", [this] { return m_moodEdited; }, [this](Message m) { return saveMood(m); });
    add("terrain", [this] { return m_terrainEdited; }, [this](Message m) { // the terrain brush (EditorTerrainUi.cpp)
        if (ScriptTerrain* st = scriptTerrain(); !st || !st->terrain()) { // the scripts ran again without it: nothing is left to save
            m_terrainEdited = false;
            if (m) *m = "The terrain is gone, and the changes made to it with it";
            return true;
        }
        return terrainSave(m);
    });
    add("timeline", [this] { return !m_tlEditedIds.empty(); }, [this](Message m) { return timelineSave(m); });
    add("prefab", [this] { return !m_prefabsDirty.empty(); }, [this](Message m) { // changed in the inspector (EditorPrefabUi.cpp)
        bool ok = true;
        std::string all;
        for (const std::string& p : std::vector<std::string>(m_prefabsDirty.begin(), m_prefabsDirty.end())) {
            std::string said;
            ok = savePrefab(p, &said) && ok;
            all += (all.empty() ? "" : "; ") + said;
        }
        if (m) *m = all;
        return ok;
    });
    add("items", [this] { return studioItemsUnsaved(); }, [this](Message m) { return studioSaveItems(m); });
    // Kees 2026-12-03: "can I not press Control S?"
    add("weapon style", [this] { return weaponStyleDirty(); }, [this](Message m) { return weaponStyleSave(m); });
    add("interaction", [this] { return m_interactDirty; }, [this](Message m) { return saveInteractions(m); });
    add("animation clip", [this] { return clipEditsDirty(); }, [this](Message m) { return saveClipEdits(m); });
    add("cloth", [this] { return clothEditsDirty(); }, [this](Message m) { return saveClothEdits(m); });
    add("hair", [this] { return hairEditsDirty(); }, [this](Message m) { return saveHairEdits(m); });
    add("things", [this] { return thingsDirty(); }, [this](Message m) { return saveThings(m); });
    add("level", [this] { return levelDirty(); }, [this](Message m) { return saveLevel(m); });
    add("wire", [this] { return wiresDirty(); }, [this](Message m) { return saveWires(m); });
    add("paths", [this] { return pathsDirty(); }, [this](Message m) { return savePaths(m); }); // beside the scene file (G781)
    add("zone", [this] { return zonesDirty(); }, [this](Message m) { return saveZones(m); });
    add("town layout", [this] { return townUnsaved(); }, [this](Message m) { return townSave(m); });
    add("2D maps", [this] { return m_twodUnsaved; }, [this](Message m) { return twodSave(m); });
    add("city", [this] { return m_cityUnsaved; }, [this](Message m) { return citySave(m); });
    add("streamed world", [this] { return m_worldUnsaved; }, [this](Message m) {
        if (!scriptWorld()) { // the scripts ran again without it: nothing is left to save
            m_worldUnsaved = false;
            if (m) *m = "The streamed world is gone, and the changes made to it with it";
            return true;
        }
        return worldSave(m);
    });
    add("material", [this] { return materialsUnsaved(); }, [this](Message m) {
        std::string why;
        const bool ok = saveMaterials(&why);
        if (m) *m = ok ? "Saved the materials" : "Materials not saved: " + why;
        return ok;
    });
    add("sound", [this] { return soundUnsaved(); }, [this](Message m) { return soundSave(m); });
    add("effect", [this] { return effectsUnsaved(); }, [this](Message m) { return effectsSave(m); });
    add("effect numbers", [this] { return effectEditsUnsaved(); }, [this](Message m) { // changed in the inspector; after the tool's, into the same file
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (scripts) return saveEffectEdits(ParticleLibrary::editsFileIn(scripts->scriptsDir()), m);
        if (m) *m = "Effects not saved: this game has no scripts folder to keep them in";
        return false;
    });
    add("state machine", [this] { return machineUnsaved(); }, [this](Message m) { return machineSave(m); });
    add("game process", [this] { return processUnsaved(); }, [this](Message m) { return processSave(m); });
    add("table", [this] { return tableDirty(); }, [this](Message m) { return saveTable(m); });
    add("node graph", [this] { return graphUnsaved(); }, [this](Message m) { return saveGraph(m); });
    add("UI page", [this] { return uiPagesUnsaved(); }, [this](Message m) { return saveUi(m); });
    return kinds;
}

std::string EditorModule::unsavedWork() { return unsavedNames(unsavedKinds()); }

bool EditorModule::saveEverything(std::string* why) {
    std::string said;
    bool ok = (!m_undo.dirty() && unsavedWork().empty()) || save(&said);
    if (std::string code; !saveAllCode(&code)) {
        ok = false;
        said = code;
    }
    const std::string left = unsavedWork();
    if (ok && !left.empty()) said = "your " + left + " could not be saved: look at its own panel first.";
    ok = ok && left.empty();
    if (why && !ok) *why = said;
    return ok;
}

void EditorModule::pushUnsaved(UndoStack::Step step, bool* unsaved) {
    auto marked = [unsaved](std::function<void()> run) {
        return [unsaved, apply = std::move(run)] {
            apply();
            *unsaved = true;
        };
    };
    step.undo = marked(std::move(step.undo));
    step.redo = marked(std::move(step.redo));
    m_undo.push(std::move(step));
    *unsaved = true;
}

void EditorModule::keepUnsavedScene(bool playing) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    if (playing) {
        scripts->keepSceneAside(m_undo.dirty());
        return;
    }
    const std::string during = scripts->openSceneName();
    if (scripts->bringSceneBack()) {
        const std::string now = scripts->openSceneName();
        m_status = "The game went on to the scene " + during + ". Your unsaved changes to " + (now.empty() ? std::string("the game's own world") : now) + " are back.";
        log::get(name())->info("{}", m_status);
    }
}

} // namespace khy
