#pragma once

#include <string>
#include <vector>

// The editor's dockable windows, by their ImGui ids (the part after "###"):
// their titles carry an icon and change (the side bar says what it shows),
// the ids stay, so docking and saved layouts find them. EditorModule.cpp and
// EditorShellUi.cpp share them.
namespace khy::editor_windows {
inline constexpr const char* kSideBar = "###SideBar";
inline constexpr const char* kInspector = "###Inspector";
inline constexpr const char* kProject = "###Project"; // the game's folder, docked under the side bar
inline constexpr const char* kAssistant = "###Assistant"; // the AI assistant (227c), a tab beside the inspector
inline constexpr const char* kProblems = "###Problems";
inline constexpr const char* kOutput = "###Output";
inline constexpr const char* kAnimation = "###Animation";
inline constexpr const char* kMachine = "###StateMachine";
inline constexpr const char* kClips = "###ClipViewer";
inline constexpr const char* kStudio = "###AnimationStudio"; // EditorStudioUi.cpp (G157)
inline constexpr const char* kFaceCapture = "###FaceCapture"; // EditorFaceCaptureUi.cpp (G893)
inline constexpr const char* kLook = "###Lighting";
inline constexpr const char* kDemo = "###DemoSettings";
inline constexpr const char* kWfc = "###Wfc"; // EditorWfcUi.cpp
inline constexpr const char* kVoxels = "###Voxels"; // EditorVoxelUi.cpp
inline constexpr const char* kEvents = "###EventsGraph"; // EditorEventsUi.cpp
inline constexpr const char* kLod = "###LevelsOfDetail"; // EditorLodUi.cpp
inline constexpr const char* kPathTrace = "###PathTraced"; // EditorPathTraceUi.cpp (task 68b)
inline constexpr const char* kRagdoll = "###Ragdolls"; // EditorRagdollUi.cpp
inline constexpr const char* kWeaponStyles = "###WeaponStyles"; // EditorWeaponStyleUi.cpp
inline constexpr const char* kProceduralAnim = "###ProceduralAnimation"; // EditorProceduralAnimUi.cpp
inline constexpr const char* kEffects = "###Effects"; // EditorEffectsUi.cpp (task 158-37)
inline constexpr const char* kSound = "###SoundGraph"; // EditorSoundUi.cpp (task 158-38)
inline constexpr const char* kKit = "###Kit"; // EditorKitUi.cpp (task 171)
inline constexpr const char* kWorldBlueprint = "###WorldBlueprint"; // EditorWorldBlueprintUi.cpp
inline constexpr const char* kDependencies = "###Dependencies"; // EditorDependenciesUi.cpp (task 214)
inline constexpr const char* kProcess = "###GameProcess"; // EditorProcessUi.cpp (task 209f)
inline constexpr const char* kWorldCells = "###WorldCells"; // EditorWorldUi.cpp (task 72)
inline constexpr const char* kTwoD = "###TwoD"; // EditorTwoDUi.cpp (task 67)
inline constexpr const char* kTerrain = "###Terrain"; // EditorTerrainUi.cpp (task 63)
inline constexpr const char* kMaterials = "###Materials"; // EditorMaterialUi.cpp: the Material Editor and the shaders
inline constexpr const char* kAssetStudio = "###AssetStudio"; // EditorAssetStudioUi.cpp: the Assets view's middle
inline constexpr const char* kAsset = "###Asset"; // EditorAssetUi.cpp: the Assets view's picked model
inline constexpr const char* kTimeline = "###Timeline"; // EditorTimelineUi.cpp (task 64)
inline constexpr const char* kBehaviour = "###Behaviour"; // EditorBehaviourUi.cpp (task 65)
inline constexpr const char* kCityPlans = "###CityPlans"; // EditorCityPlansUi.cpp (task 158-9b)
inline constexpr const char* kCity = "###City"; // EditorCityUi.cpp (task 93)
inline constexpr const char* kCloth = "###Cloth";
inline constexpr const char* kHair = "###Hair";
inline constexpr const char* kCrowd = "###Crowd";
inline constexpr const char* kThings = "###Things"; // EditorThingsUi.cpp (tasks 99-101)
inline constexpr const char* kHealth = "###ProjectHealth"; // EditorProjectUi.cpp (task 233)
inline constexpr const char* kHistory = "###History"; // EditorProjectUi.cpp (task 233)
inline constexpr const char* kLevel = "###Level"; // EditorLevelUi.cpp (task 78)
inline constexpr const char* kWires = "###Wires"; // EditorWiresUi.cpp (task 77)
inline constexpr const char* kZones = "###Zones"; // EditorZonesUi.cpp (task 98)
inline constexpr const char* kSurf = "###SurfSpot"; // EditorSurfUi.cpp (G369)
inline constexpr const char* kHouse = "###HouseKit"; // EditorHouseUi.cpp (G433)
inline constexpr const char* kTown = "###TownLayout"; // EditorTownUi.cpp (G899 follow-up: a town's houses by lot)
inline constexpr const char* kPaths = "###Paths"; // EditorPathsUi.cpp (G781: roads and tracks drawn as curves)
inline constexpr const char* kDocs = "###Docs"; // EditorDocsUi.cpp (task 62)
} // namespace khy::editor_windows

namespace khy::editor {
// The engine's mark (the reduced isotipo), drawn at the cursor in a `size` square (EditorShellUi.cpp).
void engineLogo(float size);
// The whole vertical logo, `width` wide (120 at least), at the cursor (EditorShellUi.cpp).
void engineLogoFull(float width);
// The Kreative Kompas signature picture, `width` wide, at the cursor (EditorShellUi.cpp).
void kompasSignature(float width);
// The collision layers table, "Is on" / "Collides with" by the game's layer names (EditorAddUi.cpp, G43). True when changed.
bool collisionLayersPicker(const std::vector<std::string>& names, std::vector<std::string>& layers, std::vector<std::string>& collidesWith);
} // namespace khy::editor
