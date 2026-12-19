#pragma once
// Credit: original for the goals, the neighbour grid on the GPU and the rest (task 60: no source found in the code,
// docs or notes, so written here). Related, not known as the source: the uniform-grid neighbour search of Green 2008,
// "Particle Simulation using CUDA" (NVIDIA). The shortest-path tree over the links is Dijkstra's (credit in Hearing.cpp).

// Big crowds (ENG-F73 part 2, docs/BIG_CROWDS.md): thousands to a million
// animated people, drawn by khy::BigCrowdModule.
//
// What a person costs decides how many there can be. A ModelModule instance
// is a whole character (its own pose, skinning, buffers): fine for the
// dozens a game plays with, too much for a town of thousands. Here a person
// is 32 bytes on the GPU (where it stands, which way it faces, which body,
// which colours, what it is doing and how far into it), and everything else
// is shared by every person with the same body:
//
//   - its clips baked once into skin matrices (the "palette"), read by the
//     vertex shader: no CPU pose, no skinning pass;
//   - three mesh levels of detail (full, about a third, about an eighth);
//   - a card for the far ones: pictures of the body from 25 directions in a
//     few walk poses, storing the surface's UV and normal, so the same card
//     shows any of the body's colour variants and is lit like the mesh.
//
// This file is the CPU side, and runs anywhere (unit tests): baking a body
// (bakeCrowdBody) and the town's walkers (CrowdTown). The GPU side and the
// stress plane's simulation (a compute shader) are in BigCrowdModule.

#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class TaskPool;

// Mesh levels of detail; the card is the level after them.
constexpr int kCrowdMeshLevels = 3;
constexpr int kCrowdCardLevel = kCrowdMeshLevels;
constexpr int kCrowdLevels = kCrowdMeshLevels + 1;

// What a person (or an animal) does: each is one baked clip of the body (a
// body that lacks one does Idle instead). Sixteen at most: the look packs
// the action in four bits (CrowdAgentGpu::look). The last eight are mostly
// for animals (docs/WILDLIFE.md): Trot, Eat (graze), Drink, Sleep, Look
// (alert, head up), Call (a howl, a roar), Attack, Swim.
enum class CrowdAction : uint8_t { Idle, Walk, Run, Talk, Sit, SitTalk, Dance, Cheer, Trot, Eat, Drink, Sleep, Look, Call, Attack, Swim, Count };
constexpr int kCrowdActions = static_cast<int>(CrowdAction::Count);
// The name of a crowd action.
const char* crowdActionName(CrowdAction action);
static_assert(static_cast<int>(CrowdAction::Count) <= 16, "the look packs an action in four bits");
// The clip names tried for an action, in order (case-insensitive, the part
// after any "Armature|"): Universal Animation Library names first.
const std::vector<std::string>& crowdClipNames(CrowdAction action);
// True for the actions that travel (Walk, Run, Trot, Swim): their clips get a speed.
bool crowdActionMoves(CrowdAction action);

// One vertex of a baked body (40 bytes): bone indices and weights in bytes.
struct CrowdVertex {
    glm::vec3 position{ 0.0f };
    glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
    glm::vec2 uv{ 0.0f };
    uint8_t joints[4] = { 0, 0, 0, 0 };
    uint8_t weights[4] = { 255, 0, 0, 0 }; // sum to 255
};
static_assert(sizeof(CrowdVertex) == 40, "shaders/crowd.vert reads 40-byte vertices");

// One baked clip of a crowd body: its frames, rate, length and speed.
struct CrowdClipBake {
    std::string name;        // the source clip ("" = none: the action plays Idle)
    uint32_t firstFrame = 0; // into the body's palette, in frames
    uint32_t frames = 0;
    float fps = 30.0f;
    float duration = 0.0f;
    float speed = 0.0f;      // metres per second its feet move at (walks, runs), 0 = standing
    bool loop = true;
    uint32_t cardPose = 0;   // its first pose on the card
    uint32_t cardPoses = 1;  // poses spread over the clip (walks), else 1
};

// How to bake a crowd body: frame rate and how many triangles each level keeps.
struct CrowdBakeOptions {
    float fps = 30.0f;                         // palette frames per second (the shader blends neighbours)
    std::array<float, kCrowdMeshLevels> ratios{ 1.0f, 0.35f, 0.12f }; // triangles kept per level
    std::array<float, kCrowdMeshLevels> maxError{ 0.0f, 0.04f, 0.12f }; // of the body's size
    bool cards = true;
    int cardViews = 5;     // views per side over the upper half sphere (5 x 5)
    int cardSize = 40;     // pixels per view
    int cardWalkPoses = 8; // walk poses on the card
    int supersample = 2;
    // Per action, clip names tried before crowdClipNames (an animal's own:
    // "Wolfr_Idle", "C_Eat"): the same rules, empty = only the defaults.
    // A name ending "@end" or "@start" is that clip's last or first frame
    // held as a still pose ("IdleToLay@end": lying down), turned to lie
    // head to -Z, its middle on the spot, its lowest point on the ground.
    std::array<std::vector<std::string>, kCrowdActions> clipNames{};
    // Per action, metres a second its feet move at when the clip can't tell
    // (in place, and no human feet to measure): 0 = measure, or standing.
    std::array<float, kCrowdActions> speeds{};
    // > 0: the body is scaled to stand this tall (metres, its idle's first
    // frame): an animal whose file is in centimetres or the wrong size.
    float height = 0.0f;
};

// `body` with the clips of every one of `sources` added (each retargeted by
// bone name onto the body's skeleton; a source that matches fewer than 8
// bones is skipped): an animal whose clips come one file an action
// (Malbers' "Bear Idle.FBX", "Bear Walk.FBX", ...). Clips keep their names.
ModelData withClipsFrom(const ModelData& body, const std::vector<const ModelData*>& sources);

// A body drawn in its materials' flat colours (no part has a texture, e.g. Quaternius' farm animals) gets
// CrowdBodyBake::albedo "palette:RRGGBB,...": one column a material, its vertices' UVs on it. This is that picture
// (RGBA8, sRGB as ModelMaterial::baseColor is drawn). False for any other name.
bool crowdPalette(const std::string& albedo, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height);

// A body ready for the GPU. Faces +Z with its feet at y = 0, in metres.
struct CrowdBodyBake {
    std::string name;
    std::vector<CrowdVertex> vertices;
    std::vector<uint32_t> indices; // every level's triangles one after another
    // A first index and a count.
    struct Range {
        uint32_t first = 0, count = 0;
    };
    std::array<Range, kCrowdMeshLevels> levels;
    uint32_t bones = 0;
    // Skin matrices, frame after frame, bone after bone: three vec4 rows each
    // (row r of the 3x4 matrix: x' = dot(row0, vec4(p, 1)) ...).
    std::vector<glm::vec4> palette;
    std::array<CrowdClipBake, kCrowdActions> clips;
    std::string albedo;   // the body's texture as the file names it ("" = none), or crowdPalette()'s "palette:..." name
    float height = 1.8f;  // standing, metres
    float radius = 1.0f;  // a sphere round (0, height / 2, 0) holding every pose (culling)
    // The card: views x views directions, cardPoses poses side by side.
    glm::vec3 cardCentre{ 0.0f, 0.9f, 0.0f };
    float cardRadius = 1.0f;
    int cardViews = 0, cardSize = 0, cardPoses = 0;
    std::vector<uint8_t> cardNormal; // RGBA8: normal * 0.5 + 0.5, alpha = coverage
    std::vector<uint8_t> cardUv;     // RGBA8: u as 16 bits (R high, G low), v the same in B, A
    // The width of the impostor card.
    int cardWidth() const { return cardPoses * cardViews * cardSize; }
    // The height of the impostor card.
    int cardHeight() const { return cardViews * cardSize; }
    // How many triangles a level has.
    size_t triangleCount(int level) const { return levels[static_cast<size_t>(level)].count / 3; }
};

// Bakes `body` (a skinned model) with the clips of `clips` (any skeleton:
// retargeted by bone name; pass the body itself when it has its own).
// Throws std::runtime_error when the body has no skin or too many bones (255).
CrowdBodyBake bakeCrowdBody(const ModelData& body, const ModelData& clips, const CrowdBakeOptions& options = {});

// The skin matrix rows of `bake` for an action at `seconds` (nearest frame), as the shader reads them.
const glm::vec4* crowdPaletteFrame(const CrowdBodyBake& bake, CrowdAction action, float seconds);
// A vertex posed as the shader does (nearest frame): for tests and the card baker.
glm::vec3 crowdSkinPosition(const CrowdBodyBake& bake, const glm::vec4* frame, const CrowdVertex& v);

// The 16-bit UV pair a card texel stores, and back.
void crowdPackUv(const glm::vec2& uv, uint8_t out[4]);
// The UV pair back from a card texel's 4 bytes.
glm::vec2 crowdUnpackUv(const uint8_t in[4]);

// One person, as the GPU reads them (32 bytes; engine/shaders/crowd_common.glsl).
struct CrowdAgentGpu {
    glm::vec4 posYaw{ 0.0f }; // feet, yaw in radians (0 = facing +Z, turning towards +X)
    uint32_t look = 0;        // body | layer << 8 | action << 16 | fromAction << 20 | blend << 24
    float phase = 0.0f;       // seconds into the action's clip
    float fromPhase = 0.0f;   // the action it's fading out of: seconds into its clip
    float spare = 0.0f;       // below 0: not drawn (indoors); 2..4: drawn at spare - 2 times its size (crowdSpareScale); the plane keeps a random 0..1 here
};
static_assert(sizeof(CrowdAgentGpu) == 32, "shaders/crowd_common.glsl's Agent");
// CrowdAgentGpu::spare for a body drawn `scale` times its baked size (0..2: a young animal).
inline float crowdSpareScale(float scale) { return 2.0f + (scale < 0.0f ? 0.0f : scale > 1.999f ? 1.999f : scale); }
// CrowdAgentGpu::look from its parts (blend 0..1 to 0..255).
uint32_t crowdPackLook(uint32_t body, uint32_t layer, CrowdAction action, CrowdAction from, float blend);

// ---------------------------------------------------------------- the town's walkers

// Where a town's people can walk: points on the pavement joined by links.
// A link over a road is a crossing: it opens when its light is green.
struct CrowdWalkMap {
    // A walkway point and how wide the walkway is there.
    struct Node {
        glm::vec3 pos{ 0.0f };
        float width = 2.0f; // of the walkway here: walkers spread over it
    };
    // A link between two walkway nodes: a pavement or a crossing.
    struct Link {
        uint32_t a = 0, b = 0;
        int crossing = -1; // -1 a pavement; else the light group (0 or 1) it crosses with
    };
    std::vector<Node> nodes;
    std::vector<Link> links;
    // Adds a walkway node; returns its number.
    uint32_t addNode(const glm::vec3& pos, float width = 2.0f);
    // Links two nodes.
    void link(uint32_t a, uint32_t b, int crossing = -1);
};

// A place people stop at: a bench to sit on, a corner to chat at, a
// busker's audience, a shop window.
struct CrowdSpot {
    glm::vec3 pos{ 0.0f };
    float yaw = 0.0f;           // which way people there face (radians), for benches
    CrowdAction action = CrowdAction::Idle;
    float spread = 0.0f;        // people stand within this radius (0: on the point, a seat)
    // > 0: they stand side by side in a line across `yaw` instead, this many metres between
    // neighbours' middles, centred on pos (the staff behind a counter, task 133i: two clerks in a
    // 0.25 m spread stood 0.32 m apart, inside each other). Overrides spread.
    float row = 0.0f;
    int capacity = 1;
    float minStay = 8.0f, maxStay = 25.0f; // seconds
    glm::vec3 lookAt{ 0.0f };   // spread > 0: they face it (a busker), when set
    bool faceCentre = false;    // spread > 0: they face the middle (a chat circle)
    // Only someone sent there takes it (CrowdTown::claimSpot: the busker's pitch, behind the
    // hot dog stand); passers-by never stop at it.
    bool staffOnly = false;
    // >= 0: passers-by stop here only while someone is at that spot (the busker's audience
    // when the busker is playing, the queue when the stand has someone serving).
    int needs = -1;
    // In a building (a bed, a chair at the cafe's table, behind the counter): whoever claims it is
    // there at once (in through the door, no walk across the floor), facing `yaw`, drawn at pos.y
    // (the floor, the bed's top) and not on the ground outside. Use with staffOnly.
    bool inside = false;
};

// How the town's people walk: speed, how much it varies, how many jog, and how often they stop.
struct CrowdTownSettings {
    float walkSpeed = 1.05f;     // m/s, the middle of the walkers' speeds (a brisk 120 steps a minute on the library walk)
    float speedSpread = 0.25f;   // +- this fraction
    float runnerShare = 0.03f;   // of the walkers who jog
    float stopChance = 0.35f;    // at the end of a walk: to a spot near there instead of walking on
    float chatChance = 0.06f;    // two walkers meeting stop to chat, per second they're close
    float avoidance = 1.0f;      // how hard they keep apart (0 = walk through each other)
    float personalSpace = 0.55f; // metres between two people's middles they keep
    float lightSeconds = 18.0f;  // each crossing light's green
    float fadeSeconds = 0.25f;   // between two clips
};

// The walkers of a town: a fixed-tick simulation on the CPU, every walker
// in two phases (decide in parallel from last tick's state, then apply), so
// worker threads never race and the result doesn't depend on how many there
// are. Same seed, same map, same ticks: the same town (docs/DETERMINISM.md).
class CrowdTown {
public:
    // One walker's state: where, how fast, its body and look, where it is going, what it is doing.
    struct Walker {
        glm::vec3 pos{ 0.0f }, prevPos{ 0.0f };
        glm::vec2 vel{ 0.0f };
        float yaw = 0.0f, prevYaw = 0.0f;
        float speed = 1.3f;       // its own walking speed
        float lane = 0.0f;        // -1..1 across the walkway
        uint32_t body = 0, layer = 0;
        uint32_t node = 0;        // the node it walks to next
        uint32_t from = 0;        // the node it came from
        uint32_t goal = 0;        // the node it's going to in the end
        int spot = -1;            // the spot it's going to or at
        int seat = -1;            // its place at the spot
        int partner = -1;         // chatting with
        glm::vec3 target{ 0.0f }; // where it walks now (a lane on the way to `node`, or its place)
        uint8_t state = 0;        // CrowdTown::State
        float timer = 0.0f;       // seconds left of a stop
        CrowdAction action = CrowdAction::Idle, fromAction = CrowdAction::Idle;
        float phase = 0.0f, fromPhase = 0.0f, blend = 1.0f;
        float clipRate = 1.0f;
        bool waiting = false;     // at a red light
        bool runner = false;
        bool seated = false;      // arrived at its spot
        bool hidden = false;      // indoors (khy::LifeSim): not moved, not drawn
        bool directed = false;    // sent somewhere (sendTo, claimSpot): no wandering on
    };

    // Gives the town its map.
    void setMap(CrowdWalkMap map);
    // A map and its places made ready without a town: the routes are every node's shortest way to every
    // other (hundreds of milliseconds for a town of a thousand nodes), so a game makes them on a worker
    // thread and puts them in with use() in one quick step (task 217c: the crowd town's 650 ms frame).
    struct Prepared {
        CrowdWalkMap map;
        std::vector<CrowdSpot> spots;
        std::vector<std::vector<uint32_t>> adjacent;
        std::vector<uint16_t> next;
        std::vector<uint32_t> spotNode;
        std::vector<std::vector<uint32_t>> spotsNear;
        glm::vec2 gridMin{ 0.0f };
        glm::ivec2 gridSize{ 1 };
    };
    // Safe on any thread: touches no town.
    static Prepared prepare(CrowdWalkMap map, std::vector<CrowdSpot> spots);
    // The same as setMap(p.map) then setSpots(p.spots), without the work.
    void use(Prepared p);
    // Ground under the walkers off the town's flat pavements (a trail over the hills to a
    // cottage): true and its height at (x, z), or false to keep the height they have. Called
    // from step's worker threads: it must be safe to call from several at once.
    void setGround(std::function<bool(float x, float z, float& y)> ground) { m_ground = std::move(ground); }
    // The walkways.
    const CrowdWalkMap& map() const { return m_map; }
    // The places people stop at; each is joined to its nearest pavement node.
    void setSpots(std::vector<CrowdSpot> spots);
    // Those places.
    const std::vector<CrowdSpot>& spots() const { return m_spots; }
    // Moves a spot (a cottage's bed once the cottage stands on the island), and whoever is at it.
    void moveSpot(int spot, const glm::vec3& pos);
    // How they walk, to change.
    CrowdTownSettings& settings() { return m_settings; }
    // How they walk.
    const CrowdTownSettings& settings() const { return m_settings; }
    // Per body, per action: its clip's (seconds long, metres per second its
    // feet move at): walks play at the speed the walker goes, so feet don't slide.
    using BodyClips = std::array<glm::vec2, kCrowdActions>;
    // Gives the town the clips of each body.
    void setBodyClips(std::vector<BodyClips> clips) { m_bodyClips = std::move(clips); }
    // The clips of a baked body.
    static BodyClips clipsOf(const CrowdBodyBake& bake);

    // `count` walkers with bodies 0..bodies-1 and their `layers` colour
    // variants (per body), placed along the pavements.
    void populate(uint32_t count, const std::vector<uint32_t>& layersPerBody, uint64_t seed);
    // Removes every walker.
    void clear() { m_walkers.clear(); }
    // How many walkers there are.
    size_t size() const { return m_walkers.size(); }
    // The walkers.
    const std::vector<Walker>& walkers() const { return m_walkers; }

    // One tick. `pool` may be null (one thread).
    void step(float dt, TaskPool* pool = nullptr);
    // The walkers as the GPU reads them, `alpha` of the way from the last tick to this one.
    void write(std::vector<CrowdAgentGpu>& out, float alpha) const;
    // The light of crossing group 0 is green (group 1 is green when it isn't).
    bool lightGreen(int group) const;
    // Ticks run so far.
    uint64_t ticks() const { return m_ticks; }
    // A hash of every walker's state (determinism tests).
    uint64_t stateHash() const;

    // Directing walkers from outside (khy::LifeSim, docs/LIVING_TOWN.md): a
    // walker can go into a building (hidden: not moved, not drawn, skipped by
    // everyone's avoidance), come out at a node, be sent to a node (it walks
    // there by the shortest way, waits at the lights, and stands there:
    // Arrived), or take a place at a spot until released. A walker nobody
    // directs wanders as before. Call these between steps.
    bool hidden(size_t i) const { return i < m_walkers.size() && m_walkers[i].hidden; }
    // Into a building: off its spot or chat, not moved, not drawn, nobody's avoidance (see above).
    void hide(size_t i);
    // Out at `node` (its door), standing; the next sendTo or release says where to.
    void show(size_t i, uint32_t node);
    // Walks to `node` by the shortest way and stands there (Arrived); a hidden walker comes out at its nearest node first.
    void sendTo(size_t i, uint32_t node);
    // Walks to a free place at `spot` and stays until released; false when the spot is full.
    bool claimSpot(size_t i, int spot);
    // Where the one at place `seat` of `seats` at spot `sp` stands: in a line (CrowdSpot::row), round
    // the spot (spread, a sunflower pattern) or on the point itself. Indoors nobody's avoidance moves
    // them, so this alone keeps two people apart (task 133i).
    static glm::vec3 seatPoint(const CrowdSpot& sp, int seat, int seats);
    // Lets go of a directed walker: it leaves its spot and wanders on.
    void release(size_t i);
    // Whether a walker sent somewhere has arrived.
    bool arrived(size_t i) const { return i < m_walkers.size() && m_walkers[i].state == Arrived; }
    // Whether someone has a place at `spot` now (taken or on the way).
    bool spotTaken(int spot) const;
    // Metres along the walkways from one node to another (the way walkers take; 0 when there is none),
    // and how many crossings with lights it takes.
    float routeLength(uint32_t from, uint32_t to, int* crossings = nullptr) const;
    // The node nearest `pos` on the ground plane.
    uint32_t nearestNode(const glm::vec3& pos) const;

    // What a walker is doing: walking, waiting, going to a spot, at a spot, chatting or arrived.
    enum State : uint8_t { Walking, Waiting, ToSpot, AtSpot, Chatting, Arrived };

private:
    // The walker's target: `node`, in its lane across the walkway.
    void aimAtNode(Walker& w) const;
    // The walker's body's clip length for `a`, seconds (1 without clips).
    float clipDuration(const Walker& w, CrowdAction a) const;
    // The node after `from` on the shortest way to `goal` (`from` when there is none).
    uint32_t nextHop(uint32_t from, uint32_t goal) const;
    // A reachable node at random as the walker's goal (its own node after 8 misses).
    void pickGoal(Walker& w, uint64_t& rng);
    // Starts action `a`, fading from the last; walks start at a lane-based point of their loop.
    void setAction(Walker& w, CrowdAction a);
    // Sorts the shown walkers into grid cells for the neighbour search.
    void buildGrid();
    // Calls `f` with each shown walker in the grid cells within `radius` of `p`.
    template <class F> void forNeighbours(const glm::vec3& p, float radius, F&& f) const;

    CrowdWalkMap m_map;
    std::vector<CrowdSpot> m_spots;
    std::vector<std::vector<int32_t>> m_seats; // per spot, per place: the walker there or on the way (-1 free)
    std::vector<uint32_t> m_spotNode; // per spot: the pavement node it is reached from
    std::vector<std::vector<uint32_t>> m_spotsNear; // per node: spots within reach
    std::vector<std::vector<uint32_t>> m_adjacent;  // per node: links
    std::vector<uint16_t> m_next;   // nodes x nodes: the next node on the shortest way (0xFFFF = none)
    CrowdTownSettings m_settings;
    std::vector<BodyClips> m_bodyClips;
    std::vector<int32_t> m_chat; // phase 1: the walker each would stop to chat with (-1 none)
    std::vector<Walker> m_walkers;
    std::function<bool(float, float, float&)> m_ground;
    std::vector<glm::vec2> m_steer; // phase 1's result per walker
    // A grid of who stands where (counting sort, rebuilt each tick).
    float m_cell = 2.0f;
    glm::vec2 m_gridMin{ 0.0f };
    glm::ivec2 m_gridSize{ 1 };
    std::vector<uint32_t> m_cellStart, m_cellItems;
    double m_time = 0.0;
    uint64_t m_ticks = 0;
    uint64_t m_seed = 1;
};

} // namespace khy
