#pragma once

#include "khy/MaterialLibrary.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace khy {

// Interactions (task 158-6, docs/EDITOR.md "Interactions"): what a thing is
// for and where a body meets it. Per asset (a pack model, a game file or a
// prefab, "prefab:<name>") in the game's interactions.json:
//   - tags: what it is to the game (pickup, sittable, garbage, openable ...),
//   - shapes in the model's own space: a grab point with a hand shape, a sit
//     area (a box, or a plane with no height), a use zone (stand here to use it).
// Any shape works on any object: a square torch can be held like a box.
// The editor draws and moves them; scripts read them (interact.*); the
// player's hold uses the first grab point when a script gives no grip. Plain
// data, read once per change: no cost while nothing asks.

namespace interact {

// What a shape is for: a place to grab, to sit or to use something.
enum class ShapeKind : uint8_t {
    Grab, // where a hand holds it, with a hand shape
    Sit,  // where a body sits: a box, or a plane when the height is 0
    Use,  // where to stand (or reach into) to use it: a door's handle side, a lever's front
    Body, // a solid box the physics keeps where each copy stands: a character's or a prop's collider (halfSize: its half extents)
    Slot, // G135: a place on a character's body where something can be worn or carried (a hip, the back): on a bone, in its space
    Count,
};

// How a hand holds something: a power grip, a pinch, two hands and so on.
enum class Hand : uint8_t {
    Power,    // the whole hand round a handle (a torch, a sword, a hammer)
    Pinch,    // thumb and finger tips (a coin, a key, a card, a cup's ear)
    TwoHands, // both palms on the sides, facing in (a box, a crate, a barrel)
    ByLeg,    // round a leg or a rung, low (dragging a chair, a ladder)
    ByHandle, // fingers hooked through a handle, thumb free (a bucket, a bag, a lantern's ring)
    Trigger,  // index finger out along the frame, the other three round the grip (a pistol, a rifle)
    Count,
};

// Which hand: either, right, left or both.
enum class Hands : uint8_t { Either, Right, Left, Both, Count };

// A collider's form (a Body shape, Kees 19 Dec 16:24 NL: "simple boxes ... or convex shapes where it does it
// automatically, or contact where it's the actual shape of the geometry"). Box, Sphere and Capsule take their size from
// halfSize (a sphere's radius is its largest half; a capsule's radius the larger of x and z, its height y); Convex wraps
// the model's own points in one hull; Exact is the model's own triangles (it never moves by itself, so a floor, a road
// tile, a wall). interactions.json "collider": "box" (left out), "sphere", "capsule", "convex", "exact".
enum class BodyForm : uint8_t { Box, Sphere, Capsule, Convex, Exact, Count };
// The collider form's name.
const char* bodyFormName(BodyForm form);
// Finds a collider form from its name; false when unknown.
bool bodyFormFromName(const std::string& name, BodyForm& out);

// The shape kind's name.
const char* kindName(ShapeKind kind);
// Finds a shape kind from its name; false when unknown.
bool kindFromName(const std::string& name, ShapeKind& out);
// The hand's name.
const char* handName(Hand hand);
// Finds a hand from its name; false when unknown.
bool handFromName(const std::string& name, Hand& out);
// The name of a choice of hands.
const char* handsName(Hands hands);
// Finds a choice of hands from its name; false when unknown.
bool handsFromName(const std::string& name, Hands& out);

// What a hand shape looks like, for the editor's ghost hand and for the IK:
// how far the fingers close (0 open .. 1 a fist round the handle), whether
// the thumb wraps the other way, and which fingers take part.
struct HandLook {
    float curl = 0.75f;     // fraction of a full turn round the shape the fingers wrap (0..1 of 270 degrees)
    bool thumbWraps = true; // the thumb closes from the other side
    int fingers = 4;        // index .. pinky that take part (2: index and middle)
    bool mirrored = false;  // a second hand on the other side (two hands)
    bool indexOut = false;  // the index finger stays straight (a trigger finger)
    const char* about = "";
};
// How a hand looks for a grip.
HandLook handLook(Hand hand);
// The grip kind items.json "hold" calls this hand ("power", "pinch", "trigger"): which fingers close round the item.
const char* gripKindName(Hand hand);

// The tag names offered first in the editor; any other word works too.
const std::vector<std::string>& suggestedTags();

// An impact point's shape (Kees 2026-11-30: "a line or small disc, a chisel edge"): a point (a hammer's face, as a
// round patch of `impactRadius`), a line (a chisel's or an axe's edge, `impactLength` long along the shape's x, its
// edge `impactRadius` thick) or a disc (a drill bit's or a jackhammer's tip, `impactRadius` across, facing the
// shape's +z). "form" in the file.
enum class ImpactForm { Point, Line, Disc };
// The impact form's name in files ("point", "line", "disc").
const char* impactFormName(ImpactForm form);
// Reads an impact form's name; false if it is none of them.
bool impactFormFromName(const std::string& name, ImpactForm& out);

// A place on a thing where something happens: its name, kind, position and size.
struct Shape {
    std::string name; // unique in its entry ("grip", "seat", "front")
    ShapeKind kind = ShapeKind::Grab;
    glm::vec3 position{ 0.0f };        // metres, model space: a grab point's centre is on the handle's axis
    glm::vec3 rotationDegrees{ 0.0f }; // pitch, yaw, roll as khy::prefab::Part (yaw, then pitch, then roll)
    // Half extents (m) in the shape's own axes. Grab: x is the handle's
    // radius (where the palm sits), y half its length along the handle.
    // Sit: the seat's half width, half height (0 = a plane) and half depth.
    glm::vec3 halfSize{ 0.02f, 0.06f, 0.02f };
    Hand hand = Hand::Power; // Grab only
    BodyForm bodyForm = BodyForm::Box; // Body only: the collider's form
    // Grab only: room (m) between the closed fingers and the handle, for a looser hold (Kees 2026-11-26: the fingers went
    // into the sledgehammer's handle). 0: they close onto it. interactions.json "room"; the ghost hand shows it.
    float fingerRoom = 0.0f;
    Hands hands = Hands::Either;
    // A slot (G135): the bone it rides on (any spelling canonicalBoneName matches: "Pelvis", "pelvis"); position and
    // rotationDegrees are then in that bone's own space. `fits`: tags an item must carry one of to go there (empty: anything).
    // A bone rotation ("bone:<bone>", kBoneRotationPrefix): the bone it turns.
    std::string bone;
    std::vector<std::string> fits;
    // Sit only: the clip a body sits in here, by name ("Driving_Loop", "Sitting_Idle_Loop", any clip the body has).
    // Empty: the rider's defaults (khy::RiderRig::kDefaultSitClips). interactions.json "clip"; the Animation Studio's
    // Pose on a thing picks it from the body's clips.
    std::string clip;
    // Its id (Kees 2026-11-29: UUID everywhere): found by it or by its name (interact.point). Given when the editor
    // makes it or the file is saved (ensureIds); "id" in the file.
    std::string uuid;
    // An impact point (Kees 2026-11-30: "the tip of the jackhammer ... the point of impact that interacts with the world
    // for destruction"): where the thing hits. A game asks interact.impacts(thing) for them, where they are now, and hits
    // the world there (breakable.hit, rigid.impulse) with this impulse (N s) over this radius (m). "impact" in the file.
    bool impact = false;
    // The mesh part it rides on ("part" in the file): it moves with that part's turn and slide (a jackhammer's tip on
    // its stroking chisel). Empty: it rides with the whole thing.
    std::string part;
    float impactImpulse = 50.0f;
    float impactRadius = 0.05f;
    ImpactForm impactForm = ImpactForm::Point;
    float impactLength = 0.04f;           // m, a line's length along the shape's x
    std::string impactMaterial = "steel"; // what the hitting part is made of (a MaterialLibrary id): steel cuts rock, wood doesn't
    float impactSpeed = 5.0f;             // m/s it lands at (with the impulse: the blow's mass and energy)
    // The round patch that touches as much as this impact's form does (m): a point's or a disc's radius, a line's
    // length times its edge as a circle (a 4 cm chisel edge 1 mm thick touches like a 4.5 mm round tip).
    float impactContactRadius() const;

    glm::mat4 local() const; // place and turn in the model's space (no size)
    // Grab: y runs along the handle, the palm comes from +z (it faces -z, toward the object).
    // Sit: y is up, the sitter faces +z. Use: the user stands in it facing +z.
};

// A shape's turn (pitch, yaw, roll in degrees, as Shape::rotationDegrees keeps it) from a frame's axes
// (scale ignored): the inverse of the turn local() makes.
glm::vec3 turnOfFrame(glm::mat4 frame);

// Bone rotation: a shape named "bone:<bone>" (kind Use, `bone` set) keeps one bone's turn, its rotationDegrees, for a
// body posed on the thing (a rider on a vehicle, anyone on a chair): any bone of any skeleton, by canonical name.
inline constexpr const char* kBoneRotationPrefix = "bone:";

// A new shape's usual name: "grip", "seat", "front", "body".
const char* defaultName(ShapeKind kind);
// Put a new shape where it usually goes on a thing whose model-space box is lo..hi: a grip a third of the way up,
// a seat on top, a use zone in front, a collider a little inside the box. character: a body with bones, whose box is
// wide from its arms: its collider keeps to the torso (at most 0.25 m each way across, its full height).
void placeDefault(Shape& shape, const glm::vec3& lo, const glm::vec3& hi, bool character = false);

// A solid block a hand's fingers stop on, in the thing's own space (a pistol's grip, a flat plate): not a round handle.
struct GripBlock {
    glm::vec3 centre{ 0.0f };
    glm::vec3 half{ 0.02f }; // half sizes (m), above 0
};

// The ghost hand's finger `finger` (0 index .. 3 pinky) for a grab shape, as points in the shape's own space: wrapped round the handle as far as
// the hand's curl allows, and stopping where it would go into a grip block (blocks are in the item's space, the shape's turn takes a
// point there). Empty when the hand shape has no such finger. -1: the thumb.
std::vector<glm::vec3> ghostFinger(const Shape& shape, int finger, const std::vector<GripBlock>& blocks);

// One mesh part of a thing as the editor's Animations screen marks it (G157 A, Kees 2026-11-30: "see the parts that are
// physical or animated like the wheels"): fixed with the body, physical (it turns on its own, a wheel on its axle), or
// animated (an object animation turns it, a kickstand, a door, a lever). It turns about `pivot` along `axis`, model space.
enum class PartKind { Fixed, Physical, Animated };
// The part kind's name in files ("fixed", "physical", "animated").
const char* partKindName(PartKind kind);
// Reads a part kind's name; false if it is none of them.
bool partKindFromName(const std::string& name, PartKind& out);
// A part's own motion while its motor runs (Kees 2026-11-30: a drill's bit spins, a jackhammer's chisel goes back and
// forth, a wheelbarrow's wheel spins): none, spin (turns about its axis, `rate` turns a second) or stroke (slides along
// its axis and back, `rate` strokes a second, `travel` metres). A game runs it with interact.motor(thing, part, true).
enum class PartMotion { None, Spin, Stroke };
// The part motion's name in files ("none", "spin", "stroke").
const char* partMotionName(PartMotion motion);
// Reads a part motion's name; false if it is none of them.
bool partMotionFromName(const std::string& name, PartMotion& out);
// One moving or fixed part of an object: its mesh, kind, motion and pivot.
struct Part {
    std::string mesh; // the model's mesh part (its node name: "SM_Veh_Motorbike_01_Wheel_Front")
    PartKind kind = PartKind::Fixed;
    glm::vec3 pivot{ 0.0f }; // metres, model space
    glm::vec3 axis{ 1.0f, 0.0f, 0.0f };
    PartMotion motion = PartMotion::None;
    float rate = 0.0f;   // turns or strokes a second
    float travel = 0.0f; // m, a stroke's length
    std::string uuid;    // its id ("id" in the file): found by it or by its mesh part's name
    // The part it hangs from (its mesh part's name, "" for the body): it moves with that part first, then turns about its
    // own pivot (an excavator's stick on its boom, the bucket on the stick, a lever on its console). "parent".
    std::string parent;
};

// A vehicle's rig (KD gap 3, Kees 2026-12-06: drive a boom lift, a road roller, a skid loader, an excavator from its seat):
// the driver's seat, the cockpit and chase cameras, the sticks and levers the hands hold, the arm joints the sticks
// move, and how it drives. Set in the editor (Animation Studio, Object tab, Vehicle); "vehicle" in interactions.json.
// Input names are the game's own axes (a game maps its pad and keys onto them: "left_y", "right_x", "boom"...).
enum class DriveKind { None, Tank, Car };
// The drive kind's name in files ("none", "tank", "car").
const char* driveKindName(DriveKind kind);
// Reads a drive kind's name; false if it is none of them.
bool driveKindFromName(const std::string& name, DriveKind& out);
// A stick or lever: its mesh part (turned between minDegrees and maxDegrees about its axis as the input goes from -1 to
// 1; the part's own pivot and axis from its mark), and the hand shape that holds it (a Grab shape: "hand_l").
struct VehicleControl {
    std::string name;            // "left stick"
    std::string uuid;            // "id"
    std::string part;            // the lever's mesh part ("" for none: a control seen only on the HUD)
    std::string hand;            // the Grab shape the driver's hand goes to
    std::string input;           // the game's input axis that moves it ("left_y")
    float minDegrees = -25.0f, maxDegrees = 25.0f;
    bool operator==(const VehicleControl&) const = default;
};
// An arm joint (boom, stick, bucket, drill head): its mesh part turned at up to `speed` degrees a second while its
// input is held (-1..1), kept between minDegrees and maxDegrees; `spin`: it turns on and on instead (a drill head).
struct VehicleJoint {
    std::string name;            // "boom"
    std::string uuid;            // "id"
    std::string part;            // the mesh part (marked animated, with its pivot, axis and parent)
    std::string input;
    float minDegrees = -30.0f, maxDegrees = 45.0f;
    float speed = 30.0f;         // degrees a second at full input (a spinning joint: turns a second x 360)
    bool spin = false;
    bool operator==(const VehicleJoint&) const = default;
};
// A model made into a vehicle (KD gap 3): the seat, the cameras, how it drives, its sticks and moving joints. Saved as
// "vehicle" in interactions.json, edited in Animation Studio > Object > Vehicle.
struct Vehicle {
    std::string seat;            // the Sit shape the driver sits on
    glm::vec3 cockpitEye{ 0.0f, 1.6f, 0.0f };      // first person: the eye, model space
    glm::vec3 cockpitLook{ 0.0f, 0.0f, 1.0f };     // and where it looks
    glm::vec3 chaseOffset{ 0.0f, 3.0f, -7.0f };    // third person: the camera behind and above, model space
    DriveKind drive = DriveKind::None;
    float maxSpeed = 3.0f;       // m/s at full input
    float turnRate = 40.0f;      // degrees a second at full turn
    std::string leftInput = "left_y", rightInput = "right_y";   // tank: each track
    std::string throttleInput = "left_y", steerInput = "left_x"; // car
    std::vector<VehicleControl> controls;
    std::vector<VehicleJoint> joints;
    bool hud = true;             // the game shows the sticks moving
    bool operator==(const Vehicle&) const = default;
    // No seat, sticks, joints or drive: not a vehicle.
    bool empty() const { return seat.empty() && controls.empty() && joints.empty() && drive == DriveKind::None; }
    // A stick by its name or uuid, nullptr when none.
    const VehicleControl* control(const std::string& nameOrId) const;
    // A joint by its name or uuid, nullptr when none.
    const VehicleJoint* joint(const std::string& nameOrId) const;
};

// An object animation (G157 B): keys over time, each turning the whole thing about `pivot` and parts about their own
// pivots (degrees about the part's axis). "for": who plays it with the thing ("player", "npc"), and the rider's pose on
// the thing at each key comes from the thing's points (the shapes) as they are at that key.
struct ObjectKey {
    float time = 0.0f;                     // seconds
    glm::vec3 turnDegrees{ 0.0f };         // the whole thing: pitch, yaw, roll about the animation's pivot
    glm::vec3 move{ 0.0f };                // and moved, metres
    std::map<std::string, float> parts;    // mesh part -> degrees about its axis
    std::map<std::string, float> slides;   // mesh part -> metres along its axis (a stroking part's motor)
};
// One object animation of a thing: its keys, who plays it with the thing, and whether it loops.
struct ObjectAnim {
    std::string name;                      // "get_on", "idle", "tip"
    std::vector<std::string> forWhom;      // "player", "npc"
    glm::vec3 pivot{ 0.0f };               // the whole thing turns about this (a wheel's ground contact)
    bool loop = false;
    std::vector<ObjectKey> keys;           // by time
    // Seconds to the last key (0 without keys).
    float length() const { return keys.empty() ? 0.0f : keys.back().time; }
    // The pose at `t`: keys blended linearly (whole turn, move and each part's angle).
    ObjectKey at(float t) const;
};

// A named key pose of an interaction (Kees 2026-11-30: idle, aim with both hands, a wheelbarrow's dump_end): the
// body's points as they were when it was kept (the seat or stand, hands, feet, elbows, knees and "bone:" turns; see
// isPosePoint). The Animation Studio keeps and loads them; code finds one by name or id (interact.pose in Lua) and
// makes the in-betweens from them. "poses" in the file.
struct KeyPose {
    std::string name; // unique in its entry ("idle", "aim", "dump_end")
    std::string uuid; // "id" in the file
    std::vector<Shape> shapes;
};
// True for the shapes a key pose holds: seat, stand, hand_l/_r, foot_l/_r, elbow_l/_r, knee_l/_r and bone rotations.
bool isPosePoint(const std::string& shapeName);
// The body between two key poses at `t` (0: `from`, 1: `to`), the in-betweens Kees asked for (2026-11-30: "Claude builds
// the in-betweens"). Limbs lead and the body follows: hands, feet, elbows and knees ease ahead, the seat or stand and
// the bone turns ease after them. Turns take the short way. A hand or elbow whose straight path would pass closer to
// the body's upright line (through the seat or stand) than it is at either end bows out around the body instead. Each
// end is exactly its pose: a point only one of them has is there for the half of the move nearer that pose (a bone's
// turn grows from none, or fades to none, instead). Name and id of the result are empty.
KeyPose inBetween(const KeyPose& from, const KeyPose& to, float t);
// How a hand's path between two key poses bends out round the body (BUILD's PC check: a chest lifted from low to high
// took the hands straight up through the sitter's thighs): `way` (in the thing's own space, as the poses' points) at
// full between `from` and `to` (how far along the path, 0..1), easing in from the start and out to the end, so each end
// is still exactly its pose. RiderRig::planBetween finds them against the body's own clipping check.
struct HandDetour {
    bool on = false;
    float from = 0.15f, to = 0.85f;
    glm::vec3 way{ 0.0f };
    // How much of `way` at `u` along the path (0 at both ends).
    float at(float u) const;
};
// hand_l's (0) and hand_r's (1).
struct HandDetours {
    HandDetour hand[2];
};
// The same, with each hand's path bent out by its detour.
KeyPose inBetween(const KeyPose& from, const KeyPose& to, float t, const HandDetours& detours);

// What a thing is for: its tags, its shapes, its parts and its object animations.
// How a body carries the thing when it is in the hand but not in use ("carry" in the file; Kees 2026-12-06: "visibly see
// where the hand will be placed when you equip the item and what the idle pose is"). Each field is optional: unset, the
// game's own value holds (a script's player.hold options). Set in the editor (Animation Studio > Holding).
struct Carry {
    std::optional<bool> low;          // at the side, the arm hanging (else held up in front)
    std::optional<float> restTilt;    // degrees the handle leans forward from upright while low (125 = forward and down)
    std::optional<bool> leftHand;     // carried in the left hand
    std::optional<bool> twoHands;     // both hands on it (the upper at the grab point, the lower at `support`)
    std::optional<float> support;     // 0..1 of its length: where the second hand goes without a "bottom" grab shape
    std::optional<float> kg;          // how heavy it feels in the hand (the arm's sag, the swing's pace)
    // True when nothing is set (the game's own values hold).
    bool empty() const { return !low && !restTilt && !leftHand && !twoHands && !support && !kg; }
    bool operator==(const Carry&) const = default;
};

// Where the thing goes when the hands are needed ("worn" in the file): a hip or the back, and on a hip how it hangs and
// swings like keys on a ring. Optional fields as Carry. Set in the editor (Animation Studio > Holding).
struct Worn {
    std::optional<std::string> slot;  // "hip_right", "hip_left" or "back"
    std::optional<bool> swing;        // on a hip: it swings with the body
    std::optional<float> spring;      // 1/s^2: how hard it swings back to hanging straight
    std::optional<float> damping;     // 1/s: how fast the swinging dies down
    std::optional<float> maxAngle;    // degrees it swings at most
    std::optional<float> tiltOut;     // degrees its bottom hangs out from the leg
    std::optional<float> loopBelowTop; // m: the belt loop under the thing's top
    std::optional<float> out;         // m: the loop out from the hip
    // True when nothing is set (the game's own values hold).
    bool empty() const { return !slot && !swing && !spring && !damping && !maxAngle && !tiltOut && !loopBelowTop && !out; }
    bool operator==(const Worn&) const = default;
};

// Everything interactions.json says about one asset: its tags, shapes, grips, hold, carry and worn, parts and poses.
struct Entry {
    std::vector<std::string> tags;
    std::vector<Shape> shapes;
    // Which way the thing points in its own space: a sword's blade tip, a gun's muzzle (unit, one of +-x, +-y, +-z),
    // and its top. Zero: not said (code that needs it guesses, as khy::fitGun does). Set in the editor's Assets view.
    glm::vec3 forward{ 0.0f };
    glm::vec3 up{ 0.0f };
    std::vector<GripBlock> gripBlocks; // blocks the fingers stop on, besides the first grab point's handle
    // Bones that keep still while the thing is held ("still" in the file, Kees 2026-11-30: running with a hammer made the
    // arm fling about): they keep the holder's standing pose instead of the walk's and run's swing. Bone names as the
    // rig names them (any spelling canonicalBoneName matches). Set in the editor (Animation Studio, Hold).
    std::vector<std::string> stillBones;
    // The holder's arm as it holds this (Kees 2026-11-30: "edit the hammer's idle in the pose editor"): per bone (any
    // spelling boneOfKey reads), a turn in degrees (pitch, yaw, roll) on top of how the body holds it, in the bone's own
    // axes. The Animation Studio's Hold in hand sets them; the game's player turns the bones the same. "hold_pose".
    std::map<std::string, glm::vec3> holdPose;
    Carry carry;                      // how it is carried at rest ("carry")
    Worn worn;                        // where it hangs when the hands are needed ("worn")
    std::vector<Part> parts;          // the Animations screen's marks ("parts")
    std::vector<ObjectAnim> anims;    // its object animations ("anims")
    std::vector<KeyPose> poses;       // its named key poses ("poses")
    Vehicle vehicle;                  // its vehicle rig ("vehicle"; empty for a thing that isn't driven)
    // The key pose with that name or id, or null.
    const KeyPose* keyPose(const std::string& nameOrId) const;
    // The body's points now as a key pose called `name` (no id yet: ensureIds gives one).
    KeyPose takePose(const std::string& name) const;
    // Puts a key pose's points in place of the body's points now (the other shapes stay).
    void applyPose(const KeyPose& pose);
    // The mark on mesh part `mesh` (or with that id), or null when it has none.
    const Part* part(const std::string& mesh) const;
    // The shape with that name or id, or null.
    const Shape* shape(const std::string& nameOrId) const;
    // Gives every shape, part and key pose (and its shapes) without an id a new one; true when any was given.
    bool ensureIds();
    // The object animation called `name`, or null.
    const ObjectAnim* anim(const std::string& name) const;

    // True when the entry has the tag.
    bool hasTag(const std::string& tag) const;
    int find(const std::string& shapeName) const; // -1: none
    std::string uniqueName(const std::string& base) const; // `base`, or base2, base3... when taken
    const Shape* firstOf(ShapeKind kind) const;            // the first shape of that kind, or null
    // Nothing set at all: no tags, shapes, directions, poses, parts or vehicle (a Table drops such an entry).
    bool empty() const { return tags.empty() && shapes.empty() && forward == glm::vec3(0.0f) && up == glm::vec3(0.0f) && gripBlocks.empty() && stillBones.empty() && holdPose.empty() && carry.empty() && worn.empty() && parts.empty() && anims.empty() && poses.empty() && vehicle.empty(); }
};

// Tags of one copy (task 158-10): filed as "copy:<key>" with this marker as the first tag, so an own list that is
// empty (this copy has no tags, though its asset has) still counts. ownTags: true (and the list) for such an entry.
inline constexpr const char* kOwnTagsMarker = "=";
// An entry made from a thing's own tags.
Entry ownTagsEntry(const std::vector<std::string>& tags);
// Reads a thing's own tags; false when it has none.
bool ownTags(const Entry& entry, std::vector<std::string>* out = nullptr);

// What one blow of a thing's impact point does to a material (Kees 2026-11-30: "destruction reads it against the
// target's material: can it cut rock"): the hitting part's material must be at least as hard (compression strength)
// as the target's to cut it; softer, the blow glances off (Blow::None, `cuts` false). Otherwise
// MaterialInfo::impact with the impact's contact patch, its mass (impulse / speed) and speed. `thickness` and `size`
// are the target's (MaterialInfo::Impact). False when either material is unknown.
bool impactBlow(const Shape& tool, const std::string& targetMaterial, float thickness, float size, MaterialInfo::Response& out,
                bool* cuts = nullptr);

// Where a shape is in the world, from the thing's matrix.
inline glm::mat4 shapeWorld(const glm::mat4& instance, const Shape& shape) { return instance * shape.local(); }
// True when a world point is inside the shape of a thing standing at `instance`
// (a plane sit area: within 0.3 m above it).
bool inside(const glm::mat4& instance, const Shape& shape, const glm::vec3& worldPoint);

// The whole file: asset -> entry. Unknown keys are skipped, a bad shape is
// refused with the reason (the file then loads nothing, so nothing half-works).
[[nodiscard]] bool fromJson(const std::string& text, std::map<std::string, Entry>& out, std::string* error = nullptr);
// The whole file, written one line per shape so an editor change is a one-line diff (empty entries left out).
std::string toJson(const std::map<std::string, Entry>& entries);

// <game>/interactions.json, read on first use and again when it changes.
class Table {
public:
    void setFile(const std::filesystem::path& file); // a new file forgets the entries until it is read
    const std::filesystem::path& file() const { return m_file; }
    bool refresh(); // re-reads a changed file; true when anything changed
    const Entry* get(const std::string& asset) const; // null when the asset has none
    void put(const std::string& asset, const Entry& entry); // empty entry: removed
    const std::map<std::string, Entry>& all() const { return m_entries; } // every entry, by asset
    const std::string& problem() const { return m_problem; } // why the file did not load ("" = fine)
    uint64_t generation() const { return m_generation; } // goes up on every change (a put, a changed file read again)
    [[nodiscard]] bool save(std::string* error = nullptr); // writes the file (folders made); false with `error`

private:
    std::filesystem::path m_file;
    std::map<std::string, Entry> m_entries;
    std::filesystem::file_time_type m_time{};
    uint64_t m_generation = 1;
    bool m_read = false;
    std::string m_problem;
};

// The tags that count for a copy: its own entry's ("copy:<copyKey>") when it has one, else its asset's.
std::vector<std::string> tagsFor(const Table& table, const std::string& asset, const std::string& copyKey, bool* own = nullptr);

} // namespace interact
} // namespace khy
