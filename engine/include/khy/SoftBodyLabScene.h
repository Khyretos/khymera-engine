#pragma once

// The soft-body lab as a FEMFX scene (task 182): N people with FEM muscle
// cages on a still skeleton, each holding a wooden shield on the left forearm;
// a sword swung by a scripted hand chips the shield or dents an arm; an arrow
// goes through a thigh with drag. Parts sleep when still and wake only where
// something touches them. The building blocks are khy/SoftBodyLab.h.
//
// Runs on any FEMFX scene through a small Host: khy::PhysicsModule in the
// physics bench (drawn, with sound: "Bodies lab"), a bare headless scene in
// `khy_physics_lab bodies` (the 1/2/4/8 bodies measurement). The Host only
// spawns and removes tet meshes; everything else here talks to FEMFX itself.
//
//   softlab::Lab lab(host, options);
//   lab.build();
//   lab.start(softlab::Case::All);
//   every tick: lab.step(dt); then step the FEMFX scene by dt.

#include "khy/Material.h"
#include "khy/SoftBodyLab.h"

#if KHY_ENABLE_FEMFX

#include "khy/SoftScene.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace khy::softlab {

// The link between the lab and the soft-body engine: it spawns and steps the bodies.
class Host {
public:
    using Handle = uint32_t;
    // How to spawn a body: fracture, plastic and the pinned vertices.
    struct SpawnOptions {
        bool fracture = false;
        bool plastic = false;
        std::vector<uint32_t> pinned;     // kinematic vertices (FM_VERT_FLAG_KINEMATIC)
        std::vector<uint16_t> tetFlags;   // empty or one FM_TET_FLAG_* set per tet
        uint32_t collisionGroup = 0;      // < 32
        // FEMFX's CG iterations per step for this object (0 = its default, 60).
        // A long stiff blade needs ~300 or its point lags the hand like a rope:
        // each iteration carries the push only about one cell further along.
        uint32_t solverIterations = 0;
        glm::vec3 color{ 0.8f };          // for a host that draws
    };
    virtual ~Host() = default;
    // `mesh` is in world space (its rest shape is where it starts).
    // 0 = failed.
    virtual Handle spawn(const TetMeshData& mesh, const Material& material, const SpawnOptions& options) = 0;
    // Removes a body and its pieces.
    virtual void remove(Handle handle) = 0;
    // The soft-body scene the bodies live in.
    virtual SoftScene* scene() = 0;
    // Every piece of the object (one until it breaks).
    virtual void forEachPiece(Handle handle, const std::function<void(SoftMesh&)>& fn) = 0;
};

// A Host on a bare FEMFX scene the caller made (no drawing): what
// PhysicsModule::spawnTetMeshInternal does, for the headless bench
// (khy_physics_lab bodies) and the tests.
class BareHost : public Host {
public:
    // A host on `scene` (the caller keeps it).
    explicit BareHost(SoftScene* scene) : m_scene(scene) {}
    ~BareHost() override;
    BareHost(const BareHost&) = delete;
    BareHost& operator=(const BareHost&) = delete;
    // Adds the body to the bare scene (0 = failed: lastError() says why).
    Handle spawn(const TetMeshData& mesh, const Material& material, const SpawnOptions& options) override;
    // Removes the body from the scene and frees it.
    void remove(Handle handle) override;
    // The scene it was made on.
    SoftScene* scene() override { return m_scene; }
    // Every piece of the body.
    void forEachPiece(Handle handle, const std::function<void(SoftMesh&)>& fn) override;
    // Why the last spawn() returned 0.
    const std::string& lastError() const { return m_lastError; }

private:
    struct Object;
    std::string m_lastError;
    SoftScene* m_scene;
    std::vector<std::pair<Handle, Object*>> m_objects;
    Handle m_next = 1;
};

// The tests of the lab: shield block, sword on arm, arrow, or all.
enum class Case : uint8_t { ShieldBlock, SwordOnArm, Arrow, All };
// The case's name.
const char* caseName(Case c);
const char* caseLabel(Case c);  // for a panel ("Sword on the shield")
// Reads a case by its name; false for an unknown one.
[[nodiscard]] bool parseCase(const std::string& text, Case& out);

// A camera position for the lab (cameraShot() below).
struct Shot {
    glm::vec3 eye{ 0.0f }, target{ 0.0f };
};

// Every knob of the lab (all tunable from the physics bench's panel).
struct LabOptions {
    int bodies = 1;
    glm::vec3 origin{ 0.0f };       // where the row of people stands (its middle, feet on y = 0)
    float spacing = 1.8f;           // m between people
    CageOptions cage;
    SwordOptions sword;
    ShieldOptions shield;
    Material flesh;                 // defaults set in the constructor of LabOptions
    Material wood;
    Material steel;
    bool swordStaysBent = false;    // plasticity on: a hard enough hit leaves the blade bent
    float swordPress = 0.08f;       // m the blade's tip is pushed past the surface it hits
    uint32_t swordIterations = 300; // FEMFX CG iterations for the blade (see SpawnOptions::solverIterations)
    // How much of the hand's (or bone's) change of motion the rest of a part
    // gets at once (0..1): 1 = the blade moves with the hand and bends only
    // where it hits something; lower = more whip and wobble. See drivePart().
    float followHeld = 1.0f;
    float handGives = 0.06f;        // m of bend at the point where the swinging hand stops (the arm is not a machine)
    float followFlesh = 0.7f;
    SleepRule sleep;
    bool allAwake = false;          // every part sways and never sleeps: the cost without "wake where hit"
    Resistance fleshArrow = fleshResistance();
    Resistance woodArrow = woodResistance();
    float arrowSpeed = 55.0f;       // m/s
    float arrowFrom = 6.0f;         // m in front of the target
    float wallZ = -2.5f;            // the back wall the arrows stop in (relative to the people)
    float armShieldAfter = 0.8f;    // s: settle, then arm the shield's fracture (khy BUG-043 rule)
    float channelPush = 1.0f;       // scale on the arrow's push on the flesh it passes
    LabOptions();
};

// The soft-body lab: people with soft muscle cages hit by a shield, sword or arrow.
class Lab {
public:
    Lab(Host& host, LabOptions options);
    ~Lab();
    Lab(const Lab&) = delete;
    Lab& operator=(const Lab&) = delete;

    // The options, to change.
    LabOptions& options() { return m_options; }
    // The options.
    const LabOptions& options() const { return m_options; }

    // Removes what was there, spawns options().bodies people with shields and swords.
    void build();
    // The same, spread over frames (task 182c: 8 people at once was one 81 ms
    // frame): beginBuild() clears and plans, then buildSome(n) spawns up to n
    // more parts a frame and returns true once everyone is there. start()
    // finishes a build still going. Parts appear in the same order as build().
    void beginBuild();
    // Spawns up to `parts` more parts; true once everyone is there.
    [[nodiscard]] bool buildSome(int parts);
    // True while a build spread over frames is not finished.
    [[nodiscard]] bool building() const { return m_buildNext < m_buildJobs; }
    // Removes every person and part, and stops the case.
    void clear();
    // Starts a case on every person (restarts it if running).
    void start(Case c);
    // True while a case runs.
    bool running() const { return m_caseTime >= 0.0f; }
    // Seconds since the case started (below 0: none running).
    float caseTime() const { return m_caseTime; }
    // The case started last.
    Case currentCase() const { return m_case; }
    // Call once per FEMFX step, before it, with the step's dt.
    void step(float dt);

    // Counts of bodies, failures and tetrahedra.
    struct Stats {
        uint32_t bodies = 0;
        uint32_t spawnFailures = 0;             // parts FEMFX refused at build() (should be 0)
        uint32_t tets = 0, awakeTets = 0;       // every lab object
        uint32_t fleshTets = 0, awakeFleshTets = 0;
        uint32_t pieces = 0, awakePieces = 0;
        uint32_t partsAwake = 0, parts = 0;     // body parts (segments)
        uint32_t shieldChips = 0;               // pieces broken off every shield
        float swordBend = 0.0f;                 // m: person 0's blade tip off its straight line now
        float swordBendMax = 0.0f;              // m: largest since the case started
        glm::vec3 swordTip{ 0.0f };             // person 0's blade point, world
        float arrowEntry = -1.0f, arrowExit = -1.0f, arrowSpeed = 0.0f; // person 0's arrow, m/s
        bool arrowStuck = false;
        std::string arrowStuckIn;               // "wall", "floor", "shield", a body part
    };
    // The counts.
    Stats stats() const;

    // For drawing: every arrow's tip, direction and length.
    struct ArrowView {
        glm::vec3 tip, dir;
        float length;
    };
    // The arrows in flight, to draw.
    std::vector<ArrowView> arrows() const;
    // For drawing the scripted hands: person i's sword grip frame now.
    std::vector<glm::mat4> hands() const;
    // cameraShot() for this lab, the swinging arm and its blade in the frame too.
    Shot shot(Case c, float aspect, float fovDegrees, float leftShare = 0.0f) const;

private:
    // One soft body of the lab: a flesh segment, a shield or a sword, and what drives it.
    struct Part {
        Host::Handle handle = 0;
        int body = -1;
        int segment = -1;          // humanoidSegments() index, -1 = not flesh
        // Muscle on a bone, a shield on the forearm, or a sword in the hand.
        enum Kind : uint8_t { Flesh, Shield, Sword } kind = Flesh;
        glm::mat4 restFrame{ 1.0f };  // the part's driver at rest (bone, forearm, hand)
        glm::mat4 lastDrive{ 1.0f };
        glm::mat4 lastStep{ 1.0f };   // the driver's rigid motion over the last step
        bool driven = false;          // driven last step (kinematic verts moving)
        SleepTimer timer;
        uint32_t tets = 0;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f }; // box, refreshed while arrows fly
        // Shield arming (settle, then arm)
        std::vector<float> settlePeak;
        bool armed = false;
        // Sword: the point's rest position (mesh space = world rest)
        glm::vec3 restTip{ 0.0f };
    };
    // One person: where they stand, their parts, and their swing or arrow under way.
    struct Person {
        glm::vec3 base{ 0.0f };
        std::vector<int> parts;  // into m_parts
        int shield = -1, sword = -1;
        Swing swing;
        bool swinging = false;
        float swingTime = 0.0f;
        Arrow arrow;
        bool arrowFlying = false, arrowUsed = false;
    };

    glm::mat4 drive(const Part& p, float t) const;  // where the part's driver is at time t
    // Moves a part's pinned vertices with its driver for this step (the rest follows by followHeld / followFlesh).
    void drivePart(Part& p, float dt);
    // Puts a part to sleep once it has been still long enough (not a swinging sword, not with allAwake).
    void sleepCheck(Part& p, float dt);
    // Arms a shield's fracture once it has settled (BUG-043).
    void armShield(Part& p, float dt);
    // Moves the arrows in flight: through flesh and wood by their resistance, stuck in the wall, floor or a part.
    void flyArrows(float dt);
    // The flesh or shield at `point`: its tet, piece and weights.
    TissueHit tissueAt(const glm::vec3& point, int* tetOut, SoftMesh** pieceOut, glm::vec4* weightsOut);
    // Pushes the tissue at `point` by `impulse` (an arrow passing).
    void pushTissue(const glm::vec3& point, const glm::vec3& impulse, int part);
    // Every part's box from its pieces now (for the arrows).
    void refreshBoxes();
    // Which collision groups collide: flesh, shield, sword, debris and proxies.
    void setupGroups();
    // The sword swing a person makes for a case: back, raised and onto the target.
    Swing swingFor(const Person& person, Case c) const;
    // Spawns one muscle segment of a person (the cage mesh is made once and moved).
    void spawnFlesh(int person, size_t segment);
    // Spawns a person's shield on the forearm.
    void spawnShield(int person);
    // Spawns a person's sword in the hand.
    void spawnSword(int person);
    // Where the sword's point is now (found by its rest position).
    glm::vec3 swordTipNow(const Part& p) const;

    Host& m_host;
    LabOptions m_options;
    std::vector<Segment> m_segments;
    std::vector<Part> m_parts;
    std::vector<Person> m_people;
    Case m_case = Case::All;
    float m_caseTime = -1.0f;
    float m_time = 0.0f;       // lab clock (drives sway)
    float m_bendMax = 0.0f;
    uint32_t m_spawnFailures = 0;
    // beginBuild()/buildSome(): jobs are person 0's segments then shield, person 1's, ...,
    // then every sword. Every person's cage of a segment is the same mesh, moved: made once.
    int m_buildJobs = 0, m_buildNext = 0;
    std::vector<Cage> m_cageCache;
    std::vector<bool> m_cageCached;
};

// Where to put the camera to film a case (task 182c): the people it is about
// fill the frame, seen from where the sword or arrow shows best. Shield: the
// middle person's shield and upper body from the front right (the blade comes
// in from the front left). Arm: the middle person's right upper arm from the
// front. Arrow: the last person in the row from the side, the thigh to the
// back wall (nobody stands between). All: the whole row from the front right.
// `aspect` is width / height, `fovDegrees` the vertical field of view.
// `leftShare` of the window's width (0..0.6) is covered from the left (the
// demo's panel): the shot frames in the rest. `extra` points are framed too
// (Lab::shot adds the swordsman's arm and blade).
Shot cameraShot(const LabOptions& options, Case c, float aspect, float fovDegrees, float leftShare = 0.0f,
                const std::vector<glm::vec3>& extra = {});
// What cameraShot() frames (world space, a box); for the tests.
void shotBox(const LabOptions& options, Case c, glm::vec3& lo, glm::vec3& hi);
// Where person `i` stands in the row (feet).
glm::vec3 personBase(const LabOptions& options, int i);

} // namespace khy::softlab

#endif // KHY_ENABLE_FEMFX
