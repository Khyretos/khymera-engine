#pragma once

// Crowds (demos/crowd_demo/README.md, docs/BIG_CROWDS.md): thousands of
// POLYGON City people living in a small town, and a plane of up to a
// million that the GPU moves itself, with or without collision. Both run
// on khy::BigCrowdModule; this module builds the scenes, moves the town's
// people (khy::CrowdTown), flies the camera and shows what it all costs.

#include "khy/AssetCatalog.h"
#include "khy/AutoSeeInside.h"
#include "khy/BigCrowd.h"
#include "khy/BlueprintHost.h"
#include "khy/LifeSim.h"
#include "khy/LiveWatch.h"
#include "khy/Module.h"
#include "khy/modules/BigCrowdModule.h"
#include "khy/modules/ModelModule.h"

#include "CrowdWorld.h"
#include "Interiors.h"
#include "LimpKills.h"
#include "TownLayout.h"
#include "TownDresser.h"
#include "TownLife.h"
#include "TownWalk.h"
#include "Wildlife.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class DroneCameraModule;
class LoadingBarModule;
class TaskPool;
class OrbitCameraModule;
class ScriptModule;
struct Camera;
class DynamicMeshRenderer;
}

namespace khy_crowd {

class CrowdDemoModule : public khy::Module, public khy::BlueprintHost {
public:
    CrowdDemoModule();
    ~CrowdDemoModule() override;
    const char* name() const override { return "CrowdDemo"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void afterInit(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    // A click (or a tap) in the town picks the person or animal under it for the profile card (row 31b).
    void onInput(const khy::InputEvent& event) override;
    // Task 217: the town builds a little each frame (the title menu runs meanwhile, paused or not).
    void frameStart(const khy::UpdateContext& ctx) override;
    void shutdown() override;
    // Task 158-9b: the editor's City plans window edits the buildings' inside walls through these (khy/BlueprintHost.h).
    std::string blueprintTitle() const override { return "Crowd town"; }
    std::vector<khy::BlueprintBuilding> blueprintBuildings() const override;
    bool setBlueprintEdits(int id, const khy::blueprint::Edits& edits, std::string* why = nullptr) override;
    bool rebuildBlueprintWorld(std::string* why = nullptr) override;
    // Task 156m: a storey's walk check as the town placed it (TownValidate.h walkPlanOf), for the editor's walk grid.
    bool blueprintWalk(int id, int storey, khy::BlueprintWalk& out) const override;
    void renderTranslucent(const khy::RenderContext& ctx) override; // the town's glass (task 156j)

    enum class Scene : uint8_t { Town, Plane };
    enum class View : uint8_t { FlyOver, Street, Plaza, Free, Drone, Follow, Shops, Suburb, Plans, Inside, Block, Bench };

private:
    void findAssets();
    void bakeBodies();
    void clearScene();
    void buildTown();
    // Task 217: the town in steps (planTown on a worker; the rest a few milliseconds a frame).
    struct TownBuild;
    bool townStep(double budgetMs);
    void spawnTownPiece(size_t k);
    std::unique_ptr<TownBuild> m_build;
    bool m_streamTown = true;   // KHY_TOWN_STREAM=0: the whole town at once, as before
    double m_townBudgetMs = 6.0; // KHY_TOWN_BUDGET_MS: a fixed share of each frame while it builds
    bool m_townBudgetFixed = false; // without it, the share follows the frame (TownStream.h, task 217b)
    bool m_droneGuard = false;
    khy::DroneCameraModule* m_drone = nullptr; // the engine's drone camera: the Free view (task 217)
    khy::LoadingBarModule* m_bar = nullptr;
    void buildPlane();
    void setScene(Scene scene);
    void populateTown();
    void startPlane();
    void makeSignals();
    void updateSignals();
    // A box's six faces into `m` (outward, counter-clockwise), for the stand-ins and the bulbs.
    static void addBox(khy::ModelMesh& m, glm::vec3 lo, glm::vec3 hi);
    void makeGround(float side, float y, float squares, glm::vec3 a, glm::vec3 b);
    // The world round the plane (CrowdWorld.h): its models chosen once, then laid out for each size.
    void chooseWorldModels();
    void buildWorld(float halfSide, khy::BigCrowdModule::Plane& plane);
    void makeStrips(const std::vector<WorldStrip>& strips);
    khy::ModelModule::ModelId modelForAsset(const khy::CatalogAsset& asset);
    // The drone: a loop from high over the ring road down into the crowd, past the things standing in it.
    void buildDronePath();
    // The island under each scene (scripts/island.lua): a plain `flat` metres round the middle for
    // what is built there, mountains beyond, the sea round it; made once the scripts are loaded.
    void islandFor(float flat);
    void applyIsland();
    void applySky(); // the weather, the clouds and the light (panel)
    bool droneCamera(khy::Camera& camera, float dt);
    khy::ModelModule::ModelId modelFor(const std::string& name, bool optional = false); // optional: no warning when missing
    void buildPanel();
    bool directCamera(khy::Camera& camera, float dt);
    void setView(View view);
    const char* freeViewName() const; // the Free view's row in the camera lists
    void stepTown(float dt);
    // The living town (khy::LifeSim, docs/LIVING_TOWN.md): homes, jobs and days for the town's people.
    void startLife();
    void applyClock();             // the sky follows the town's clock (scripts/island.lua "CrowdClock")
    bool followCamera(khy::Camera& camera, float dt);
    void followNext();             // the next person out on the street
    std::string lifeLine(size_t k) const; // the panel's lines about the person followed
    void lifeStats();              // KHY_LIFE_STATS=<file.csv>: who is doing what, a row every town hour
    // The wild edge round the town (Wildlife.h, docs/WILDLIFE.md): animals baked from the Unity
    // packs (assets/unity-store), the lake, the farm and cottages, the meadows' grass.
    void bakeAnimals();
    void startEdge();       // the ring for this town, told to the island before it is made ("CrowdEdge")
    void placeEdge();       // once the island stands: the buildings and the animals on its ground
    // Trails from the town's edge to each cottage and the farm (walkway nodes the town's people
    // walk, over the hills), and the farm's paddock as a place farmers work at.
    void addTrails();
    void addEdgeLife(TownLife& life); // the cottages as homes, the farm and its farmers
    void stepWild(float dt);
    float groundAt(float x, float z) const; // the island's ground (0 without one)
    float clockHour() const; // the town's clock (or the wild's own when the town's life is off)
    void followNextAnimal();
    std::string wildLine(size_t k) const;   // the panel's lines about the animal followed
    // The follow camera's eye, swung round (or brought in) so no lamp post or tree is between it and `focus`.
    glm::vec3 clearEye(const glm::vec3& focus, const glm::vec3& eye) const;
    void saveTown();
    void loadTown();
    void measure(float dt);
    void benchStep(float dt);
    // Row 33, the benchmark for friends' PCs (KHY_CROWD_BENCHMARK, main.cpp --benchmark): starts the measured run once the town
    // and its wild edge stand.
    void friendsBenchStep(float dt);
    std::string frameLine() const;
    std::string peopleLine() const;

    khy::Application* m_app = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::BigCrowdModule* m_crowd = nullptr;
    khy::OrbitCameraModule* m_orbit = nullptr;
    std::string m_packDir, m_ualFile;
    khy::AssetCatalog m_catalog;
    bool m_city = false;   // POLYGON City is installed
    std::map<std::string, khy::ModelModule::ModelId> m_modelIds;
    std::vector<khy::ModelModule::InstanceId> m_instances;
    std::vector<uint32_t> m_variants; // per body
    struct Signal {
        khy::ModelModule::InstanceId red = 0, green = 0;
        int group = 0;
    };
    std::vector<Signal> m_signals;
    int m_signalGreen = -1; // group 0's light as last shown

    Scene m_scene = Scene::Town;
    View m_view = View::FlyOver;
    int m_sceneChoice = 0, m_viewChoice = 0; // the panel's
    float m_viewTime = 0.0f;

    // The town.
    TownLayout m_layout;
    // Hand edits per building (unit), read from the edits files once and kept in step with what the editor writes.
    std::string townEditsFolder() const;      // where the editor writes: KHY_TOWN_EDITS, else the user's folder (never the source tree)
    std::string townShippedFolder() const;    // edits that come with the demo (data/blueprints), only read
    std::string townEditsFile(int unit) const;  // the file the editor writes for a building
    std::string townEditsReadFile(int unit) const; // the file the town reads: the user's, else the shipped one
    const khy::blueprint::Edits& townEditsOf(int unit) const;
    mutable std::map<int, khy::blueprint::Edits> m_townEdits;
    uint64_t m_layoutSeed = 11;
    khy::CrowdTown m_town;
    std::unique_ptr<khy::TaskPool> m_pool;
    std::vector<khy::CrowdAgentGpu> m_agents;
    int m_townPeople = 3000;
    float m_tickLeft = 0.0f;
    float m_tickMs = 0.0f; // the town's last tick, CPU time (for the panel)
    static constexpr float kTick = 1.0f / 30.0f;
    // Its life.
    khy::LifeSim m_life;
    bool m_lifeOn = true;          // KHY_LIFE=0: people wander as before
    int m_speedChoice = 2;         // index into kLifeSpeeds: x30
    bool m_skyClock = true;        // the sky follows the clock (off: the Light row's fixed light)
    bool m_clockOn = false;        // the clock is lighting the scene now
    float m_startHour = 7.5f;      // KHY_LIFE_HOUR
    int m_follow = -1;             // the person the Follow camera follows
    bool m_followInside = false;   // KHY_CROWD_FOLLOW=inside: Follow picks someone walking into a furnished place (row 31 film)
    bool m_followInsideFound = false; // ... and has found one (until then it looks again every 2 s)
    float m_followRetry = 0.0f;
    float m_wildKillAt = -1.0f;    // KHY_WILD_KILL=<s>: that long after the wild edge stands, the followed animal is killed (row 30 film)
    glm::vec3 m_followEye{ 0.0f };
    bool m_followEyeSet = false;
    std::string m_lifeStatsFile;
    long m_lastStatsHour = -1;
    std::string m_lifeMessage;     // the last save or load

    // The wild edge.
    std::string m_unityDir;
    std::string m_wildDir; // where the manifest's animals are: the Unity packs, or the packs folder (the CC0 ones)
    WildManifest m_wildManifest;
    std::vector<Wildlife::Kind> m_wildKinds;
    WildEdge m_edge;
    Wildlife m_wild;
    bool m_wildOn = true;      // KHY_WILD=0: the town alone
    bool m_edgePlaced = false;
    float m_wildHour = 7.5f;   // its clock while the town's life is off (x30 like the town's)
    float m_wildMs = 0.0f;     // its last step, CPU time
    int m_wildDensity = 100;   // percent of every species' number (panel)
    // Row 30: kills with no death clip go limp and are dragged as ragdolls (LimpKills.h; Jolt from main.cpp's
    // RigidBodyModule, none with KHY_OPTION_CROWD_RAGDOLL_KILLS=off).
    LimpKills m_limp;
    khy::IRagdollPhysics* m_ragdolls = nullptr;
    bool m_limpAll = false;    // panel: every kill goes limp (the hunt-and-drag film), not only those with no death clip
    int m_followAnimal = -1;   // >= 0: the Follow camera follows this animal (its khy::ai id)
    // Row 31b: the profile card of whoever was clicked, from the live sim (khy/LifeProfile.h), in the panel's "Who is this?".
    struct Picked {
        enum class Kind : uint8_t { None, Person, Animal } kind = Kind::None;
        size_t person = 0;   // a resident (LifeSim and CrowdTown index)
        uint32_t animal = 0; // an animal's khy::ai id
    };
    Picked m_picked;
    std::vector<std::string> m_cardLines; // the card as the panel shows it, twice a second
    float m_cardClock = 0.0f;
    bool m_clickProfiles = true;  // KHY_OPTION_CROWD_CLICK_PROFILE=off: clicks pick nobody (as before row 31b)
    bool m_pressOk = false;       // the left button went down on the town, not on a panel
    glm::vec2 m_pressAt{ 0.0f };
    bool m_clickPending = false;
    glm::vec2 m_clickAt{ 0.0f };
    std::string m_profileAtStart; // KHY_CROWD_PROFILE=<n> (the n-th resident) or a<n> (the n-th animal): a card open from the start (films)
    void pickAt(const glm::vec2& at);  // whoever is under that window point, nearest first
    void refreshCard();                // the card's lines from the sim now (gone: closed)
    void followPicked();               // the Follow camera onto them
    std::vector<glm::vec3> m_poles; // x, z, radius: lamp posts, trees, hydrants the follow camera keeps clear of
    std::vector<glm::vec3> m_nearEdge; // walkers out at the edge, the wild's "people"
    std::vector<uint32_t> m_cottageDoors; // walkway nodes at the cottages' doors
    uint32_t m_farmYard = 0;
    std::vector<glm::vec2> m_trailPoints; // every trail node off the town (the island paints them and keeps trees off)
    int m_paddockSpot = -1;               // the farmers' post (a CrowdSpot)
    // Inside (Interiors.h): each cottage's room and its first CrowdSpot, the furnished buildings'
    // walls (hidden in the walls-off view) and the floors shown instead.
    struct CottageRoom {
        Interior room;
        int firstSpot = 0;
    };
    std::vector<CottageRoom> m_cottageRooms;
    bool m_wallsOff = false; // KHY_CROWD_WALLS=0
    bool m_wallsBeforePlans = false; // the walls as they were before the floor plans camera turned them off
    // Row 31: the walls go off by themselves while the Follow camera follows someone inside a furnished place (a shop,
    // a cottage), and come back once they are out. KHY_OPTION_CROWD_AUTO_WALLS=off: never (as before).
    khy::AutoSeeInside m_autoWalls;
    void autoWalls(float dt);
    bool planSpotsReady();
    std::vector<glm::vec3> m_planSpots; // task 156c, KHY_CROWD_VIEW=plans: the buildings with a stair, from above
    void applyWalls();

    // The modular buildings (TownKit.h, TownDresser.h): each kit role's model (POLYGON Shops'
    // piece, or a plain box of the same size when the pack isn't installed), placed by its pivot.
    TownDresser m_dresser;
    void placeFreeCamera(); // task 156i: KHY_CROWD_FREE_EYE / KHY_CROWD_FREE_LOOK
    void spawnKit(const std::vector<KitPiece>& pieces);
    void spawnKit(const std::vector<KitPiece>& pieces, size_t begin, size_t end); // pieces[begin, end) (task 217: a few a frame)
    size_t m_kitPieces = 0;
    // The walls-off view hides these: the buildings' walls, ceilings and upper storeys, the flats' furniture.
    std::vector<khy::ModelModule::InstanceId> m_wallsHide;
    // Task 156e: the floor plans' inside walls, stairs and furniture are left out past m_interiorFar
    // metres from the camera (KHY_TOWN_INTERIOR_FAR, 0: never), where through a window they are a few
    // pixels: on soucouyant (156c, idle GPU) they cost 0.6 to 0.9 ms a frame.
    struct InteriorPiece {
        khy::ModelModule::InstanceId id = 0;
        glm::vec2 at{ 0.0f };
        bool wallsHide = false; // also one of m_wallsHide
        bool shown = true;
    };
    std::vector<InteriorPiece> m_interior;
    // Task 156j: the lifts. Each car rides its shaft to the storey of whoever stands in it (the camera),
    // once its doors are shut; a storey's doors slide open while the car stands there and someone is
    // in front of them, and for 2 s after it arrives or someone steps in.
    struct LiftDoor {
        KitPiece piece;
        khy::ModelModule::InstanceId left = 0, right = 0;
        float open = 0.0f; // 0 shut .. 1 open
        int car = -1;      // m_liftCars
    };
    struct LiftCar {
        KitPiece piece;
        khy::ModelModule::InstanceId id = 0;
        glm::mat4 at{ 1.0f }; // at the shaft's foot
        float y = 0.0f, top = 0.0f; // metres over the foot: now, and the top storey's
        bool inside = false, waiting = false;
        float stoppedAt = -100.0f, enteredAt = -100.0f;
        // Task 156k: its own doors (TownDresser::carDoors), open with the landing's, shut while it rides.
        khy::ModelModule::InstanceId leftLeaf = 0, rightLeaf = 0;
        float doorsOpen = -1.0f; // as drawn (-1: not placed yet)
    };
    std::vector<LiftDoor> m_liftDoors;
    std::vector<LiftCar> m_liftCars;
    float m_liftClock = 0.0f;
    void updateLifts(float dt);
    void placeCarDoors(LiftCar& car, float open);
    // Task 156j: the town's window and shop glass, see-through (TownDresser::glassOf), one mesh;
    // KHY_TOWN_GLASS=0 leaves the panes out (open frames, as before).
    std::unique_ptr<khy::DynamicMeshRenderer> m_glass;
    std::vector<khy::Vertex> m_glassVertices;
    std::vector<uint32_t> m_glassIndices;
    size_t m_glassTriangles = 0;
    bool m_glassOn = true;
    float m_interiorFar = 70.0f;
    int m_interiorHidden = 0;
    void cullInterior();
    // Lights at night (TownLayout::lamps, khy::Lighting::manyLights): street lamps from dusk, shops while
    // open, flats in their household's evening hours.
    void makeLamps(const std::vector<glm::mat4>& pieceAt);
    void addCottageLamps(const KitRoom& room);
    void updateLamps(float dt);
    // The Shops camera: down the pavement, in through a shop's door to its counter, out and on to the
    // next (two shops of different kinds near the plaza), at walking pace, round and round.
    struct TourStop {
        glm::vec3 eye{ 0.0f }, look{ 0.0f };
        float seconds = 1.0f; // to get here from the stop before
    };
    std::vector<TourStop> m_tour;
    std::vector<int> m_tourPlaces; // the places it visits (open ones first: their lights on, their staff in)
    int m_tourStamp = -1;          // the half hour it was picked in (picked again when one of them closes)
    void makeTour();
    bool tourCamera(khy::Camera& camera);
    // View::Bench: the benchmark's fixed flight (the same path on every PC): round the town, down a street, out to the lake and the farm.
    bool benchCamera(khy::Camera& camera);
    // Task 156i, KHY_CROWD_VIEW=inside: in at an office's door, across its lobby, up in its lift to the top.
    bool insideCamera(khy::Camera& camera);
    struct InsideStop {
        glm::vec3 eye{ 0.0f }, look{ 0.0f };
        float speed = 1.3f; // metres a second to here
        float hold = 0.0f;  // seconds waited here (the lift's doors open or close, task 156j)
    };
    std::vector<InsideStop> m_insidePath;
    int m_insideLogSecond = -1; // row 156 fix 3: the inside walk's lift log, once a second
    size_t m_insideCarStop = 0;
    size_t m_insideRideStop = 0; // row 156 fix 4: the stop in the car whatever the framing (the eye rides with the car)
    int m_insideLiftUnit = -1; // row 156 fix 2: the stop in the lift's car (0: none), where the look tips down
    // Task 156k (TownWalk.h): the walk's storeys' walls, the camera kept a body's width off them.
    static constexpr float kWalkRadius = 0.3f;
    WalkPlan m_insideGuard[2];
    int m_insideGuardStorey = 0;
    bool m_insideTried = false;
    void dropLamps();
    struct Lamp {
        TownLamp::Kind kind = TownLamp::Kind::Street;
        glm::vec3 pos{ 0.0f };
        int place = -1;   // khy::LifeSim place whose hours a shop light keeps
        float on = 0.0f, off = 0.0f;
        khy::ModelModule::InstanceId bulb = 0; // a street lamp's glowing bulb
        bool lit = false;      // on now (updateLamps)
        bool shadowed = false; // lit from a key slot with shadows this frame instead of its many-light (updateLampShadows)
        // Shops, flats, cottages (task 133i): the room the light stays in (khy::Light::clipHalf), and a
        // shop's street side (world, unit), from which its inside shows (which shops get shadows).
        RoomLightBox box;
        glm::vec3 front{ 0.0f };
    };
    std::vector<Lamp> m_lamps;
    size_t m_lampFirst = 0;     // where ours start in manyLights
    int m_lampMode = 0;         // 0 at night (by the sun), 1 always on, 2 off (panel "Lights", KHY_TOWN_LIGHTS)
    float m_lampBright = 1.0f;  // times each kind's own brightness (panel)
    float m_lampGlow = 1.0f;    // times the street lamps' lens glow (panel, KHY_TOWN_LAMP_GLOW)
    bool m_lampFade = true;     // street lamps fade with the square of the distance (panel, KHY_TOWN_LAMP_FADE; task 133f)
    bool m_roomClip = true;     // shop, flat and cottage lights stay in their rooms (panel, KHY_TOWN_ROOM_CLIP; task 133i)
    float m_bulbGlowSet = 1.0f; // the glow the lens material has now
    float m_lampClock = 1.0f;   // until the next check (four a second)
    int m_lampsLit = 0;         // lit now (the panel)
    bool m_lampsDirty = true;   // a setting changed: check now
    // Street lamps without the pack's pole get one of plain shapes (lampPoleModel), so a lamp is never a
    // light hanging in the air: which layout pieces were placed from the pack (buildTown).
    std::vector<char> m_pieceSpawned;
    int m_lampPoles = 0; // poles of plain shapes placed (the log)
    khy::ModelModule::ModelId lampPoleModel();
    // The night (task 133b, docs/LIVING_TOWN.md "The night"): the nearest lit street lamps cast shadows
    // (0..4, panel "Lamp shadows", KHY_LAMP_SHADOWS; each is six more shadow passes), the moon's phase,
    // its light and the moonlit sky's glow (the engine's day/night clock, khy::DayNight).
    void updateLampShadows();
    // A room's light kept to its room (Lamp::box) while the panel says so, else free (task 133i).
    void clipLamp(khy::Light& light, const Lamp& lamp) const;
    void applyNight();
    int m_lampShadows = 2;          // 0 off, else how many of the nearest lamps
    // Task 133i: how many of the nearest lit shops whose inside the camera sees cast shadows too (0..4,
    // panel "Shop shadows", KHY_SHOP_SHADOWS). They share the engine's four point-shadow maps with the
    // street lamps (ShadowMap::kMaxPointShadows): the nearest of both kinds win.
    int m_shopShadows = 2;
    std::vector<int> m_shadowSlots; // the key light slots our shadowed lamps took this frame
    // Where the last frame was seen from: the flights and the shops tour place the camera after every
    // module's update (Application::setCameraDirector), so during updateLampShadows camera() is still
    // the orbit camera's. Task 133i: the shadowed lamps were picked near that one, not near the view.
    glm::vec3 m_shotEye{ 0.0f };
    glm::vec3 m_shotLook{ 0.0f, 0.0f, -1.0f }; // and where it looked (task 217: the drone starts there)
    float m_shotFov = 60.0f;
    glm::vec3 m_shotUp{ 0.0f, 1.0f, 0.0f }; // and its up (31b: clicks aim from the shown view)
    bool m_shotEyeSet = false;
    int m_moonChoice = 0;           // index into kMoons: full
    float m_moonLight = 0.35f;      // khy::DayNight::moonLight (G403: 1.0 made a full-moon night read as day; at 0.35 the lamps are the main light)
    float m_moonSky = 1.0f;         // khy::DayNight::moonSky
    std::vector<std::string> m_wildCensus; // the panel's, twice a second
    float m_censusClock = 0.0f;

    // The plane.
    bool m_world = true;          // a world round it (KHY_CROWD_WORLD=0: the bare checkerboard)
    bool m_worldChosen = false;
    WorldInput m_worldModels;      // the chosen models' sizes, per role
    std::map<uint32_t, float> m_unitScale; // per model: worldUnitScale
    WorldLayout m_worldLayout;
    std::vector<glm::vec3> m_dronePath; // dense, closed
    std::vector<float> m_droneLen;      // distance along it at each point
    float m_droneS = 0.0f;
    // The island and the sky round both scenes (scripts/island.lua).
    khy::ScriptModule* m_scripts = nullptr;
    bool m_island = true;          // KHY_CROWD_ISLAND=0: the flat ground of before
    bool m_depthPrepass = false;   // task 148c, the town's depth prepass (ModelModule::setDepthPrepass)
    bool m_pointShadowCull = true; // task 148c, lamp and shop shadows walk only nearby copies (ModelModule::setPointShadowCull)
    bool m_islandPending = false;  // made (or taken away) on the next frame the scripts can
    float m_islandFlat = 0.0f;     // the plain's radius (m)
    float m_islandSize = 0.0f;     // the island's side (m), 0 = none
    glm::vec3 m_islandMade{ 0.0f }; // (on, plain, side) of the island there now: the same again is kept
    bool m_skyPending = true;
    int m_weatherChoice = 1;       // index into kWeathers: partly cloudy
    int m_cloudChoice = 1;         // 0 flat, 1 3D
    int m_lightChoice = 0;         // index into kLights
    int m_skyChoice = 0;           // 0 the engine sky (weather and clouds show), 1 the light's photo sky
    int m_fpsMode = 1;            // the big frame-rate readout (khy/FpsCounter.h): on in this demo
    bool m_fpsApplied = false;
    int m_switchAt = -1;   // KHY_CROWD_SWITCH=<frame>: the other scene at that frame (the bench's town-to-plane switch, for tests)
    int m_frameNo = 0;
    int m_planeChoice = 2; // index into kPlaneCounts
    bool m_collide = true;
    int m_scenario = 0;
    float m_personalSpace = 0.5f;

    // Frame times: the last two seconds' worth.
    std::vector<float> m_frameMs, m_gpuMs;
    size_t m_frameAt = 0;

    // KHY_CROWD_BENCH=<file.csv>: every crowd size in turn, a row each.
    struct BenchRun {
        Scene scene;
        uint32_t people;
        bool collide;
        int scenario;
    };
    std::vector<BenchRun> m_bench;
    float m_friendsSeconds = 0.0f; // KHY_CROWD_BENCHMARK=<seconds>: the friends' benchmark measures this long (0: off)
    float m_friendsWait = 0.0f;    // seconds since the town stood, waiting for the wild edge
    bool m_friendsStarted = false; // its measured run has begun (Application::startMeasure)
    size_t m_benchAt = 0;
    float m_benchClock = 0.0f;
    float m_benchSeconds = 6.0f; // KHY_CROWD_BENCH_SECONDS: each row measured this long
    bool m_benchSettle = false;   // the next frame follows a scene change or island: warm-up starts after it
    std::vector<float> m_benchFrames, m_benchGpu;
    std::string m_benchFile;
    bool m_benchDone = false;
    khy::watch::Scope m_watch; // the wild edge's AI world, for the editor's Crowd panel (last: goes first)
};

} // namespace khy_crowd
