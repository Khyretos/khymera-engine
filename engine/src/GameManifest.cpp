#include "khy/GameManifest.h"
#include "khy/DataFile.h"
#include "khy/Log.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <system_error>

namespace khy {

namespace {
// game.json "levels" (GameManifest::LevelEntry): the editor's scene list names them. A bad entry is skipped, never an error:
// the game runs without the list.
void readLevels(const nlohmann::json& json, GameManifest& manifest) {
    if (!json.contains("levels") || !json["levels"].is_array()) return;
    for (const auto& entry : json["levels"]) {
        if (!entry.is_object()) continue;
        GameManifest::LevelEntry level;
        level.name = datafile::text(entry, "name");
        level.file = datafile::text(entry, "file");
        if (level.name.empty() || level.file.empty()) continue;
        level.label = datafile::text(entry, "label", level.name);
        if (entry.contains("builtBy")) {
            const auto& by = entry["builtBy"];
            if (by.is_string() && !by.get<std::string>().empty()) level.builtBy.push_back(by.get<std::string>());
            if (by.is_array())
                for (const auto& script : by)
                    if (script.is_string() && !script.get<std::string>().empty()) level.builtBy.push_back(script.get<std::string>());
        }
        const std::string option = datafile::text(entry, "option");
        const size_t equals = option.find('=');
        if (equals != std::string::npos && equals > 0) {
            level.optionName = option.substr(0, equals);
            level.optionValue = option.substr(equals + 1);
        }
        manifest.levels.push_back(std::move(level));
    }
}

// strict: id and title must be there (the exporter, the game list). Not strict: a project the editor runs with a hand-made
// game.json that lacks them still has its modules, packs and mood read (its folder's name stands in).
GameManifest readManifest(const std::string& gameFolderPath, bool strict) {
    // game.json, game.yml or game.yaml; the newest wins when they differ.
    if (!datafile::exists(gameFolderPath, "game")) {
        throw std::runtime_error("no game.json (or game.yml) found in: " + gameFolderPath);
    }
    datafile::Loaded loaded;
    std::string error;
    if (!datafile::load(gameFolderPath, "game", loaded, &error)) throw std::runtime_error(error);
    const std::string manifestPath = loaded.file.string();
    const nlohmann::json& json = loaded.data;
    if (!json.is_object()) throw std::runtime_error(manifestPath + " must hold an object of fields");

    GameManifest manifest;

    const std::string folderName = std::filesystem::path(gameFolderPath).filename().string();
    if (!json.contains("id") || !json["id"].is_string() || json["id"].get<std::string>().empty()) {
        if (strict) throw std::runtime_error(manifestPath + " is missing a required non-empty \"id\" field");
        manifest.id = folderName;
    } else {
        manifest.id = json["id"].get<std::string>();
    }

    if (!json.contains("title") || !(json["title"].is_string() || json["title"].is_number()) || datafile::text(json, "title").empty()) {
        if (strict) throw std::runtime_error(manifestPath + " is missing a required non-empty \"title\" field");
        manifest.title = folderName;
    } else {
        manifest.title = datafile::text(json, "title");
    }

    manifest.description = datafile::text(json, "description");
    manifest.version = datafile::text(json, "version", "0.1.0");
    manifest.icon = datafile::text(json, "icon");
    manifest.banner = datafile::text(json, "banner");
    manifest.engineVersion = datafile::text(json, "engine_version");
    manifest.mood = datafile::text(json, "mood");
    manifest.startScene = datafile::text(json, "startScene");
    if (const char* off = std::getenv("KHY_OPTION_MANIFEST_LEVELS"); !(off && std::string(off) == "off")) readLevels(json, manifest);
    if (json.contains("loading") && json["loading"].is_object()) {
        const auto& loading = json["loading"];
        if (loading.contains("tips") && loading["tips"].is_array())
            for (const auto& tip : loading["tips"])
                if (tip.is_string() && !tip.get<std::string>().empty()) manifest.loadingTips.push_back(tip.get<std::string>());
        if (loading.contains("tipSeconds") && loading["tipSeconds"].is_number())
            manifest.loadingTipSeconds = std::clamp(loading["tipSeconds"].get<float>(), 0.5f, 60.0f);
    }

    if (json.contains("tags") && json["tags"].is_array()) {
        for (const auto& tag : json["tags"]) {
            if (tag.is_string()) manifest.tags.push_back(tag.get<std::string>());
        }
    }
    if (json.contains("settings") && json["settings"].is_object()) manifest.settingsJson = json["settings"].dump();
    if (json.contains("virtualInput") && json["virtualInput"].is_object()) manifest.virtualInputJson = json["virtualInput"].dump();
    if (json.contains("hud") && json["hud"].is_object()) manifest.hudJson = json["hud"].dump();
    if (json.contains("dayNight") && json["dayNight"].is_object()) manifest.dayNightJson = json["dayNight"].dump();
    if (json.contains("packs") && json["packs"].is_array()) {
        manifest.packsListed = true;
        for (const auto& pack : json["packs"])
            if (pack.is_string()) manifest.packs.push_back(pack.get<std::string>());
    }
    if (json.contains("editorPanels") && json["editorPanels"].is_array())
        for (const auto& panel : json["editorPanels"])
            if (panel.is_string()) manifest.editorPanels.push_back(panel.get<std::string>());
    if (json.contains("collisionLayers") && json["collisionLayers"].is_array()) {
        for (const auto& layer : json["collisionLayers"])
            if (layer.is_string() && manifest.collisionLayers.size() < 32) manifest.collisionLayers.push_back(layer.get<std::string>());
    }
    if (json.contains("layerPairsOff") && json["layerPairsOff"].is_array()) {
        for (const auto& pair : json["layerPairsOff"])
            if (pair.is_array() && pair.size() == 2 && pair[0].is_string() && pair[1].is_string())
                manifest.layerPairsOff.emplace_back(pair[0].get<std::string>(), pair[1].get<std::string>());
    }
    if (json.contains("physics") && json["physics"].is_object()) {
        const auto& physics = json["physics"];
        if (physics.contains("overlapAllowed") && physics["overlapAllowed"].is_number())
            manifest.overlapAllowed = std::clamp(physics["overlapAllowed"].get<float>(), 0.0f, 0.05f);
        if (physics.contains("pushOutSpeed") && physics["pushOutSpeed"].is_number())
            manifest.pushOutSpeed = std::clamp(physics["pushOutSpeed"].get<float>(), 0.0f, 100.0f);
        if (physics.contains("solverSpeedRounds") && physics["solverSpeedRounds"].is_number_integer())
            manifest.solverSpeedRounds = std::clamp(physics["solverSpeedRounds"].get<int>(), 0, 64);
        if (physics.contains("solverPushRounds") && physics["solverPushRounds"].is_number_integer())
            manifest.solverPushRounds = std::clamp(physics["solverPushRounds"].get<int>(), 0, 32);
        if (physics.contains("stepsPerFrame") && physics["stepsPerFrame"].is_number_integer())
            manifest.stepsPerFrame = std::clamp(physics["stepsPerFrame"].get<int>(), 0, 8);
        if (physics.contains("catchUpSteps") && physics["catchUpSteps"].is_number_integer())
            manifest.catchUpSteps = std::clamp(physics["catchUpSteps"].get<int>(), 0, 8);
        if (physics.contains("stepMode") && physics["stepMode"].is_string())
            manifest.stepMode = physics["stepMode"].get<std::string>() == "variable" ? "variable" : "fixed";
        if (physics.contains("maxStep") && physics["maxStep"].is_number())
            manifest.maxStep = std::clamp(physics["maxStep"].get<float>(), 0.005f, 0.1f);
        if (physics.contains("breaksPerStep") && physics["breaksPerStep"].is_number_integer())
            manifest.breaksPerStep = std::clamp(physics["breaksPerStep"].get<int>(), 0, 64);
        if (physics.contains("terrainCollision") && physics["terrainCollision"].is_boolean())
            manifest.terrainCollision = physics["terrainCollision"].get<bool>();
        if (physics.contains("crumbsTouchCrumbs") && physics["crumbsTouchCrumbs"].is_boolean())
            manifest.crumbsTouchCrumbs = physics["crumbsTouchCrumbs"].get<bool>();
        if (physics.contains("weightBurst") && physics["weightBurst"].is_number())
            manifest.weightBurst = std::clamp(physics["weightBurst"].get<float>(), 1.0f, 16.0f);
        if (physics.contains("weightEarlyMargin") && physics["weightEarlyMargin"].is_number())
            manifest.weightEarlyMargin = std::clamp(physics["weightEarlyMargin"].get<float>(), 0.0f, 100.0f);
        if (physics.contains("debrisKeepSize") && physics["debrisKeepSize"].is_number())
            manifest.debrisKeepSize = std::clamp(physics["debrisKeepSize"].get<float>(), 0.0f, 20.0f);
    }
    if (json.contains("intro") && json["intro"].is_object()) {
        const auto& intro = json["intro"];
        if (intro.contains("fadeOut") && intro["fadeOut"].is_number())
            manifest.introFadeOut = std::clamp(intro["fadeOut"].get<float>(), 0.0f, 2.4f);
        if (intro.contains("coverFrames") && intro["coverFrames"].is_number_integer())
            manifest.introCoverFrames = std::clamp(intro["coverFrames"].get<int>(), 0, 30);
    }
    if (json.contains("seeThroughLayers") && json["seeThroughLayers"].is_array()) {
        for (const auto& layer : json["seeThroughLayers"])
            if (layer.is_string()) manifest.seeThroughLayers.push_back(layer.get<std::string>());
    }
    if (json.contains("modules") && json["modules"].is_array()) {
        manifest.modulesListed = true;
        for (const auto& mod : json["modules"]) {
            if (mod.is_string()) manifest.modules.push_back(mod.get<std::string>());
        }
    }

    // "requirements" is entirely optional — a manifest without it is
    // just a manifest that hasn't declared any, not an error.
    if (json.contains("requirements") && json["requirements"].is_object()) {
        const auto& req = json["requirements"];

        auto parseTier = [](const nlohmann::json& tier) {
            GameManifest::HardwareRequirements result;
            result.vramMb = datafile::number<int>(tier, "vram_mb", 0); // any spelling; a bad one throws (BadValue, a runtime_error)
            result.vulkanApiVersion = datafile::text(tier, "vulkan_api_version");
            if (tier.contains("required_device_features") && tier["required_device_features"].is_array()) {
                for (const auto& feature : tier["required_device_features"]) {
                    if (feature.is_string()) result.requiredDeviceFeatures.push_back(feature.get<std::string>());
                }
            }
            return result;
        };

        if (req.contains("minimum") && req["minimum"].is_object()) {
            manifest.minimumRequirements = parseTier(req["minimum"]);
        }
        if (req.contains("recommended") && req["recommended"].is_object()) {
            manifest.recommendedRequirements = parseTier(req["recommended"]);
        }
        manifest.requirementsNotes = datafile::text(req, "notes");
    }

    manifest.sourcePath = gameFolderPath;
    return manifest;
}
} // namespace

GameManifest loadGameManifest(const std::string& gameFolderPath) { return readManifest(gameFolderPath, true); }

bool GameManifest::wants(const std::string& name) const {
    return !modulesListed || std::find(modules.begin(), modules.end(), name) != modules.end();
}

std::string gameFolderOfScripts(const std::string& scriptsDir) {
    if (scriptsDir.empty()) return {};
    std::filesystem::path dir(scriptsDir);
    if (!dir.has_filename()) dir = dir.parent_path(); // "games/x/scripts/"
    std::error_code err;
    if (std::filesystem::is_regular_file(dir.parent_path() / "game.json", err)) return dir.parent_path().string();
    return {};
}

GameManifest currentProjectManifest(const std::string& fallbackFolder) {
    std::string folder = fallbackFolder;
    const char* project = std::getenv("KHY_PROJECT_DIR");
    if (project && *project) folder = project;
    if (folder.empty()) return GameManifest{};
    // U2: a project opened from the launcher is never called by the program it runs in ("Starter Game"), also when its
    // game.json is missing or broken: its folder's name stands in, as it does for a game.json without a title.
    GameManifest none;
    if (project && *project) {
        std::filesystem::path name = std::filesystem::path(folder);
        if (!name.has_filename()) name = name.parent_path(); // "games/x/"
        none.title = name.filename().string();
    }
    try {
        return readManifest(folder, false);
    } catch (const std::exception& e) {
        log::get("Game")->debug("no game.json of its own in {}: {}", folder, e.what());
    }
    // A packaged build (the Android APK) carries game.json only as marketplace/<game>/game.json, not in the game's own folder: the
    // hardware target's game defaults (game.json "settings") and the module list were never read there.
    try {
        const std::filesystem::path name = std::filesystem::path(folder).filename();
        if (!name.empty() && name != "." && name != "..") return readManifest((std::filesystem::path("marketplace") / name).string(), false);
    } catch (const std::exception& e) {
        log::get("Game")->debug("no packaged game.json for {}: {}", folder, e.what());
    }
    return none;
}

} // namespace khy
