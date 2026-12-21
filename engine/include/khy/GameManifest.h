#pragma once

#include <string>
#include <utility>
#include <vector>

namespace khy {

// The parsed contents of a "game folder"'s game.json — see docs/HISTORY.md's
// "Game folder convention & marketplace" section for the full spec and
// the fork-a-game-folder workflow this supports.
//
// `id` is the field that matters most: it's the dedup key the whole
// marketplace import story rests on. Two folders with the same `id` are
// the same game as far as MarketplaceIndex is concerned, no matter what
// the folders themselves are named or where they were copied from.
struct GameManifest {
    std::string id;                   // required, e.g. "com.kreativekompas.demo" — the dedup key
    std::string title;                // required, human-readable
    std::string description;
    std::string version = "0.1.0";
    std::string icon;                 // path relative to the game folder
    std::string banner;               // path relative to the game folder
    std::vector<std::string> tags;
    std::string engineVersion;        // informational for now — see Roadmap on compatibility checking
    std::vector<std::string> modules; // module names this game declares it uses
    bool modulesListed = false;       // game.json has "modules" (without it: every module the program has)
    // The asset packs it uses from the shared pack folder (khy/AssetCatalog.h), e.g. "POLYGON_Town". Listed: only these
    // are read (an empty list: none, the game uses only its own folder, as the starter kits do). Not listed: all.
    std::vector<std::string> packs;
    bool packsListed = false;
    // The names of the collision layers (RigidWorld::BodyDesc::layers): bit 0 is the first name. Not listed: one layer,
    // "Default". Set in the editor's Project settings; prefabs and physics.box{layers = ...} use the names.
    std::vector<std::string> collisionLayers;
    // Pairs of layers that never touch (game.json "layerPairsOff": [["Debris", "Player"]]): the project's who-touches-whom table,
    // edited in the editor's Game settings > Layers. A body that says nothing about "collidesWith" touches every layer but these.
    std::vector<std::pair<std::string, std::string>> layerPairsOff;
    // How deep (m) two bodies may sit in each other before they are pushed apart (game.json "physics":
    // {"overlapAllowed": 0.001}; RigidWorld::setOverlapAllowed), set in the editor's Game settings > Physics.
    // Below 0: not said, the engine's own (RigidWorld::Settings::overlapAllowed).
    float overlapAllowed = -1.0f;
    // The fastest (m/s) physics pushes apart two things that sit in each other (game.json "physics": {"pushOutSpeed": 3};
    // RigidWorld::setPushOutSpeed; 0 = no cap), set in the editor's Game settings > Physics. Below 0: not said, the
    // engine's own (RigidWorld::Settings::pushOutSpeed).
    float pushOutSpeed = -1.0f;
    // Seconds the engine's logo takes to fade out once the game has loaded, when the load was quicker than the logo's
    // moving part (game.json "intro": {"fadeOut": 0.3}), set in the editor's Game settings > Start. Below 0: not said,
    // the engine's own (Application::kIntroFadeOut). CB PC 2026-12-07: the load took 0.6-1.0 s and the logo ran on 1.2-1.6 s.
    float introFadeOut = -1.0f;
    // Game frames the load screen's last picture (black after the fade) stays over the game after the load, so what the
    // first update builds or poses is drawn before anyone sees it (game.json "intro": {"coverFrames": 2}; Game settings >
    // Start). Below 0: not said, the engine's own (Application::kIntroCoverFrames).
    int introCoverFrames = -1;
    // The rounds the physics solver takes each step (game.json "physics": {"solverSpeedRounds": 10,
    // "solverPushRounds": 6}; RigidWorld::setSolverRounds), set in the editor's Game settings > Physics. 0: not said,
    // the engine's own.
    int solverSpeedRounds = 0, solverPushRounds = 0;
    // Collision steps per 1/60 s (game.json "physics": {"stepsPerFrame": 4}; RigidWorld::setStepsPerFrame): 4 for a game
    // that throws thin hollow things very fast. 0: not said, the engine's own.
    int stepsPerFrame = 0;
    // G694, how real time becomes simulation ticks (khy/StepPlan.h, docs/TIMESTEP.md), set in the editor's Game settings >
    // Physics: game.json "physics": {"catchUpSteps": 4, "stepMode": "fixed" | "variable", "maxStep": 0.033}. catchUpSteps 0:
    // not said, the engine's own (4); a player's settings.json gameplay.catchUpSteps above 0 wins. stepMode "variable" ticks
    // the frame's own time in ticks of at most maxStep s (not repeatable; "fixed", the engine's own, is).
    int catchUpSteps = 0;
    std::string stepMode = "fixed";
    float maxStep = 1.0f / 30.0f;
    // FEMFX breakable parts that may split in one step (game.json "physics": {"breaksPerStep": 2};
    // PhysicsModule::setBreaksPerStep), set in the editor's Game settings > Physics. -1: not said, the engine's own; 0: no limit.
    int breaksPerStep = -1;
    // Whether terrain.* ground and voxel.* blocks get Jolt bodies in a game whose breakables run on FEMFX (game.json
    // "physics": {"terrainCollision": false}; Game settings > Breaking, G389). Read at the start. True: players, cars and
    // Jolt pieces stand on the ground; FEMFX pieces fall as before either way (the ground isn't mirrored into FEMFX).
    bool terrainCollision = true;
    // Whether rubble touches rubble (game.json "physics": {"crumbsTouchCrumbs": false}; RigidWorld::setCrumbsTouchCrumbs),
    // set in the editor's Game settings > Breaking (G470). True, the engine's own: crumbs pile on crumbs.
    bool crumbsTouchCrumbs = true;
    // G1019, how fast a damaged building gives way under its own weight (game.json "physics": {"weightBurst": 2,
    // "weightEarlyMargin": 1.5}; RigidBreakables::stressBurst / stressEarlyMargin), set in the editor's Game settings >
    // Physics. -1: not said, the engine's own. weightBurst 1 = no extra solver work after a break; weightEarlyMargin 0 =
    // joints break under weight only once the weight solve has fully settled (before G1019).
    float weightBurst = -1.0f;
    float weightEarlyMargin = -1.0f;
    // G1029: the longest side (m) from which a loose broken piece is never removed by the live-piece caps (game.json "physics":
    // {"debrisKeepSize": 1.0}; RigidBreakables::debrisKeepSize), set in the editor's Game settings > Physics. -1: not said, the
    // engine's own (1 m); 0: any size may go.
    float debrisKeepSize = -1.0f;
    // The layers the camera's see-through cuts open (game.json "seeThroughLayers": ["Walls"]), ticked in the editor's
    // Camera page. Empty: every layer, as before.
    std::vector<std::string> seeThroughLayers;
    // The game's own defaults for the player's settings (game.json "settings": {"graphics": {"msaa": 2}, ...}, the same shape as
    // settings.json), as JSON text; "" when it has none. They sit between the hardware target's defaults and what the player saved:
    // a saved setting and an environment variable (KHY_MSAA) win.
    std::string settingsJson;
    // The on-screen keyboard and controller switches (VirtualInputModule::useGameSettings), game.json "virtualInput":
    // {"keyboard": false, "pad": false, "autoShow": false, "height": 0.4}, as JSON text; "" when it has none.
    std::string virtualInputJson;
    // The player's HUD layout switches (UiModule, docs/HUD_LAYOUT.md), game.json "hud": {"editable": true, "portraitView":
    // [0.25, 0.75]}, as JSON text; "" when it has none (players can't move the HUD). Edited in the editor's The game > HUD.
    std::string hudJson;
    // game.json "dayNight": {"hour": 9, "dayLength": 900, "noon": 62, "moon": 0.5, "moonLight": 0.7, "moonSky": 0.8, "clouds": 1,
    // "cloudShadows": 0.4, "cloudLight": 1, "cloudGlow": 1.3, "cloudMotion": 1} as JSON text; "" when it has none: the game has
    // no day/night cycle of its own (khy::DayNightModule reads it, the editor's The game > Time of day edits it).
    std::string dayNightJson;
    std::string startScene; // "startScene": the scene the game opens with (scenes/<name>.scene.json), "" for none
    // game.json "levels": the game's levels that scripts build from a level file (not scenes/<name>.scene.json), so the
    // editor's scene list can name them, say which scripts build them and start the game in one. An entry: {"name": "site",
    // "label": "Job site (tutorial)", "file": "levels/site.level.json", "builtBy": ["game.lua"] (or one name),
    // "option": "level=site"}. "option" is the KHY_OPTION_<NAME>=value a run sets to start there ("" for none). An entry
    // without a name or a file is left out. KHY_OPTION_MANIFEST_LEVELS=off reads none. (Not khy::Level, khy/Level.h: that
    // is a level file itself.)
    struct LevelEntry {
        std::string name;
        std::string label;                // what the editor shows; the name when the entry has none
        std::string file;                 // relative to the game folder
        std::vector<std::string> builtBy; // the scripts that build it (scripts/ names)
        std::string optionName;           // "level" for "level=site"; "" for no option
        std::string optionValue;          // "site"
    };
    std::vector<LevelEntry> levels;
    // The load screen's tips (game.json "loading": {"tips": ["..."], "tipSeconds": 4}; khy/LoadingTips.h), edited in the
    // editor's Game settings > Loading screen. Empty: the engine's own. 0 seconds: the engine's pace.
    std::vector<std::string> loadingTips;
    float loadingTipSeconds = 0.0f;
    // The editor panels for one kind of game it wants (G497, khy/EditorPanels.h optInEditorPanels()): game.json
    // "editorPanels": ["weaponStyles"]. The editor shows those only in a project that lists them; ticked in its Game settings.
    std::vector<std::string> editorPanels;
    std::string mood; // the look it starts with (assets/moods/<mood>.yaml: "studio", "playful"), "" for the program's own
    // Whether the program should run module `name`: listed in "modules", or no list at all.
    bool wants(const std::string& name) const;

    // Developer-declared, not automatically inferred — see
    // khy/HardwareCheck.h for why automatic inference from arbitrary
    // game code isn't realistic, and what checking this against real
    // hardware actually looks like.
    struct HardwareRequirements {
        int vramMb = 0;                                  // 0 = not declared
        std::string vulkanApiVersion;                     // e.g. "1.2", empty = not declared
        std::vector<std::string> requiredDeviceFeatures;  // e.g. "largePoints" — see HardwareCheck.cpp for the recognized set
    };
    HardwareRequirements minimumRequirements;
    HardwareRequirements recommendedRequirements;
    std::string requirementsNotes;

    // NOT part of game.json itself. Filled in by whatever imported this
    // manifest (MarketplaceIndex::importGame), so a re-scan can find the
    // manifest again and so two same-id games can be told apart in logs.
    std::string sourcePath;
};

// Parses <gameFolderPath>/game.json. Throws std::runtime_error with a
// specific, human-readable message — file not found, invalid JSON,
// missing required "id" or "title" — rather than letting a bare JSON
// library exception propagate. Callers scanning many game folders need
// to catch-and-skip one bad manifest without the whole scan failing, and
// a specific message is what makes that debuggable rather than mysterious.
GameManifest loadGameManifest(const std::string& gameFolderPath);

// The manifest of the project this program runs: KHY_PROJECT_DIR (a project opened from the launcher, which may be a
// Lua game run by another game's program), else `fallbackFolder`. Never throws: a game.json without "id" or "title"
// still gives its modules, packs and mood (the folder's name stands in for both); no or an unreadable game.json gives an
// empty manifest that wants every module and every pack (titled with the folder's name when KHY_PROJECT_DIR names it, so a
// Lua game run by the starter game's program is never called "Starter Game").
GameManifest currentProjectManifest(const std::string& fallbackFolder);

// The game folder of a scripts-folder run (KHY_SCRIPTS_DIR=games/scribble_dungeon/scripts ./starter_game): the folder one up
// from `scriptsDir` when it holds a game.json, else "". G269/G718: such a run read no game.json, so a 2D Lua game got Jolt
// and the unused 3D player, whose start spot over nothing stopped every proof run on the spawn guard. A trailing slash is
// fine ("games/x/scripts/").
std::string gameFolderOfScripts(const std::string& scriptsDir);

} // namespace khy
