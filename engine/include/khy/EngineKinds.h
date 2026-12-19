#pragma once
// The engine's own objects described as parts (task 99, G627 for the camera, mood, body, probes, portal and material; docs/PARTS.md "The engine's objects"): a light and a placed
// model say their fields ONCE here (name, label, kind, range, unit, tip, default) and the editor's inspector is made from
// that description (editor::fieldProp) instead of a hand-written row per value. The values themselves stay where the
// engine keeps them (Light in Application, a model's transform in ModelModule); lightValue / setLightValue read and
// write a Light by field name.
#include "khy/Parts.h"
#include "khy/RigidWorld.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace khy {
struct Camera;
struct Light;
struct LightPortal;
struct Lighting;
class LightProbeGrid;
struct MaterialInfo;
struct MaterialLook;
struct ModelData;
struct Mood;
struct Wire;
struct ZoneDesc;
namespace prefab {
struct Part;
} // namespace prefab
} // namespace khy

namespace khy::parts {

// A light (Application::lighting): on, position or travels, colour, strength, range, shadows, shadow reach.
const KindDesc& lightKind();
// A model copy in the scene: position, turn (scripts place them upright) or rotation, scale, tint, shown.
const KindDesc& placedModelKind();

// A light's value of `field` (a name lightKind() describes); an empty string for a name it doesn't.
Value lightValue(const Light& light, std::string_view field);
// Sets a light's `field` to `value` made to fit the field (clamped to its range). False: no such field, or it can't fit.
bool setLightValue(Light& light, std::string_view field, const Value& value);

// The game camera (Application::gameCamera): position, looks at, field of view, near, far.
const KindDesc& cameraKind();
// A camera's value of `field` (a name cameraKind() describes); an empty string for a name it doesn't.
Value cameraValue(const Camera& camera, std::string_view field);
// Sets a camera's `field` to `value` made to fit the field. False: no such field, or it can't fit.
bool setCameraValue(Camera& camera, std::string_view field, const Value& value);

// The scene's mood (khy/Mood.h, G627): sky clouds, exposure, sun, fill light, fog and colour grade, each saved with the
// mood. The sun's height and colour are optional in a mood: unset, moodValue gives the field's default (the inspector
// shows the live light's instead).
const KindDesc& moodKind();
// A mood's value of `field`; an empty string for a name moodKind() doesn't describe.
Value moodValue(const Mood& mood, std::string_view field);
// Sets a mood's `field` to `value` made to fit the field. False: no such field, or it can't fit.
bool setMoodValue(Mood& mood, std::string_view field, const Value& value);

// A physics body (RigidWorld, G627): how it moves, centre, half size, velocity, spin and mass (the physics world's, read
// only), its surface (friction, bounce, surface number) and collision layer, which can be changed, and the layers it
// collides with (read only: the script's physics.box collidesWith, or a prefab's Collision layers).
const KindDesc& bodyKind();
// A body's value of `field` from its box and its surface; an empty string for a name bodyKind() doesn't describe.
// `layerNames` (the game's, ScriptModule::collisionLayerNames) name the layers in "collidesWith"; a layer without a name
// is "layer N".
Value bodyValue(const RigidWorld::BodyBox& box, const RigidWorld::Surface& surface, std::string_view field,
                const std::vector<std::string>& layerNames = {});
// Sets a surface field of a body (friction, bounce, surface, layer) to `value` made to fit. False: not a surface field,
// or it can't fit. A layer puts the body on that one layer.
bool setBodySurfaceValue(RigidWorld::Surface& surface, std::string_view field, const Value& value);
// bodyKind()'s "layer" as a list of the game's layer names (an Enum; the value is still the layer's number, as the list's
// position), for the inspector. No names: the plain number field.
FieldDesc bodyLayerChoice(const std::vector<std::string>& layerNames);
// The layers in `bits` by name: "every layer", "nothing", or "ground, players" (a layer without a name is "layer N").
std::string layerListText(uint32_t bits, const std::vector<std::string>& layerNames);

// The scene's exposure, tone curve and ambient colour (Application::lighting, G696), live: the game's code sets them
// again when it runs (a mood's exposure is the mood's: moodKind).
const KindDesc& sceneToneKind();
// The lighting's value of `field`; an empty string for a name sceneToneKind() doesn't describe.
Value sceneToneValue(const Lighting& lighting, std::string_view field);
// Sets the lighting's `field` to `value` made to fit. False: no such field, or it can't fit.
bool setSceneToneValue(Lighting& lighting, std::string_view field, const Value& value);

// A model file's numbers (G696), read only: meshes, triangles at full detail, materials, bones and clips.
const KindDesc& modelFileKind();
// The file's value of `field` (0 for every field when `model` is null, a model not loaded); an empty string for a name
// modelFileKind() doesn't describe.
Value modelFileValue(const ModelData* model, std::string_view field);

// The level's light probe grid (G627), read only: how many probes, from, to, spacing and how much is baked.
const KindDesc& probeGridKind();
// The grid's value of `field`; `bakeProgress` is Application::lightProbeBakeProgress() (below 0: finished).
Value probeGridValue(const LightProbeGrid& probes, float bakeProgress, std::string_view field);

// A light portal (a window letting sky light into a room, G627): centre, size and direction (placed by code) and its
// tint and strength.
const KindDesc& portalKind();
// A portal's value of `field`; an empty string for a name portalKind() doesn't describe.
Value portalValue(const LightPortal& portal, std::string_view field);
// Sets a portal's tint or strength to `value` made to fit. False: not one of those, or it can't fit.
bool setPortalValue(LightPortal& portal, std::string_view field, const Value& value);

// A shared material (MaterialLibrary, G627): density, strengths, how it breaks, piece size, grain, dents, tearing,
// bending and folding. The ranges are the ones a materials file allows, so an edit can always be saved.
const KindDesc& materialKind();
// A material's value of `field`; an empty string for a name materialKind() doesn't describe.
Value materialValue(const MaterialInfo& material, std::string_view field);
// Sets a material's `field` to `value` made to fit. False: no such field, or it can't fit.
bool setMaterialValue(MaterialInfo& material, std::string_view field, const Value& value);

// A shared material's look on breakables (G696; material_looks.json): its picture, how many metres one repeat covers
// and the picture's tint (linear light here; MaterialInfo keeps it as sRGB, as the file writes colours).
const KindDesc& materialLookKind();
// The material's look value of `field`; an empty string for a name materialLookKind() doesn't describe.
Value materialLookValue(const MaterialInfo& material, std::string_view field);
// A look change of `field` to `value` made to fit, for ScriptModule::setMaterialLook (only that field set in `out`).
// False: no such field, or it can't fit. The texture is taken as given (the caller stores it relative to the game).
bool materialLookChange(std::string_view field, const Value& value, MaterialLook& out);

// A trigger area (G696; khy/Zones.h, the editor's Zones panel): its shape, centre, size and turn (a box), radius (a sphere
// or capsule), height (a capsule) and which kinds of things count. The turn is in degrees here; ZoneDesc keeps radians.
const KindDesc& zoneKind();
// The zone's value of `field`; an empty string for a name zoneKind() doesn't describe.
Value zoneValue(const ZoneDesc& zone, std::string_view field);
// Sets the zone's `field` to `value` made to fit. False: no such field, or it can't fit.
bool setZoneValue(ZoneDesc& zone, std::string_view field, const Value& value);
// Does the zone's shape use `field`? Size and turn are a box's, radius a sphere's and a capsule's, height a capsule's.
bool zoneUsesField(const ZoneDesc& zone, std::string_view field);

// A wire (G696; khy/Wires.h, the editor's Wires panel): under "When" the thing that fires and its output, under "Send" the
// thing it drives, its input, the argument sent along, the delay and whether it works once. The four names are words here;
// which names exist is the running game's (WireBus), so the panel offers them as a list.
const KindDesc& wireKind();
// The wire's value of `field`; an empty string for a name wireKind() doesn't describe.
Value wireValue(const Wire& wire, std::string_view field);
// Sets the wire's `field` to `value` made to fit. False: no such field, or it can't fit.
bool setWireValue(Wire& wire, std::string_view field, const Value& value);

// A prefab's part (G696; khy/Prefab.h, the Inspector's Prefab section): its place and turn, a light's colour,
// intensity, range, shadows and fall-off (inverse square), what an effect, sound, model or prefab part is (one field each, as each has its own
// meaning), its scale or volume, and its name. prefabPartUsesField says which rows a kind of part has.
const KindDesc& prefabPartKind();
// The part's value of `field`; an empty string for a name prefabPartKind() doesn't describe.
Value prefabPartValue(const prefab::Part& part, std::string_view field);
// Sets the part's `field` to `value` made to fit. False: no such field, or it can't fit. A name is taken as given (the
// prefab keeps names unique, not the part).
bool setPrefabPartValue(prefab::Part& part, std::string_view field, const Value& value);
// Does `part` (by its kind) have `field`? Every part has a place, turn and name; a light its colour, intensity, range,
// shadows and fall-off; an effect, sound, model or prefab its own "what" field; an effect, model and prefab a scale, a sound a volume.
bool prefabPartUsesField(const prefab::Part& part, std::string_view field);

} // namespace khy::parts
