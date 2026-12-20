#pragma once
// Credit: see khy/VoronoiFracture.h.
// ScriptBreakables: Lua's breakable.* on Jolt, for builds without FEMFX (ENG-F34).
#include "khy/Dents.h"
#include "khy/MaterialLibrary.h"
#include "khy/MaterialTuning.h"
#include "khy/Mesh.h"
#include "khy/RigidBreakables.h"
#include "khy/TriangleBvh.h"
#include "khy/net/ScriptSpawns.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <array>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace khy {

class Fasteners;
struct BakedBreakable;

class ScriptVM;

// breakable.box / remove / broken / pieces / count / blast when the game
// has Jolt but no FEMFX: the box is voxelized, cut by its material's
// pattern (khy/VoronoiFracture.h) and becomes a khy::RigidBreakables
// object; ScriptModule draws its pieces in its body batch (glass and ice
// with the translucent batch). Ids are the RigidBreakables object ids.
//
// Multiplayer (ScriptModule, docs/SCRIPTING.md "Multiplayer"): every box
// is described (script_net::RigidBoxSpawn) and onMade is asked for its
// network id; a client builds the host's with make(), and NetModule keeps
// the pieces the same (rigid() is a net::BreakableLink).
// What breakable.box{ model = id } draws while the box is whole: the model's triangles (one entry per corner, three to a
// triangle) in model space, centred on the middle of its bounds, with the colour of its picture at each corner.
struct BreakableLook {
    std::vector<Vertex> corners;
    glm::vec3 size{1.0f}; // the model's bounds
    glm::vec3 centre{0.0f}; // the middle of its bounds in the model's own space (corners are around it)
    // With textured pieces (ScriptBreakables::textured): each corner's place on its picture, each triangle's picture
    // (textures index + 1, 0: none) and the tint it is drawn with (sRGB: the material's own colour).
    std::vector<glm::vec2> uv;
    std::vector<uint16_t> triangleTexture;
    std::vector<glm::vec3> triangleTint;
    std::vector<std::string> textures;
    std::string asset; // the model's name ("Pack/SM_Prop_..."), what PropMaterials names it by ("" unknown)
    // True when every corner and triangle has them: the model is drawn with its pictures.
    bool pictured() const { return !textures.empty() && uv.size() == corners.size() && triangleTexture.size() == corners.size() / 3; }
};

// A triangle of a model's own surface inside one piece of a breakable made from it (clipped to the piece, in the
// breakable's own space) and the model triangle it came from: what a broken piece is drawn with (KD 29k).
struct BreakableOwnTriangle {
    glm::vec3 p[3];
    uint32_t from = 0;
};

// G678 guard: how much of an outer face's edge (one triangle `a, b, c`, outward) the model's own triangles in the piece
// outline, 0..1: the length of their edges that lie in the face's plane (within 2 cm) over the face triangle, over the
// triangle's perimeter. A face the model is cut through or ends at (a wall cut out of a Synty shed at its part's box, a
// board whose ends the model leaves open) is outlined by the model's side surfaces (~0.5-1); a face the model barely
// touches (a tree crown's bounding box, its leaf cards meeting it at a corner) is not (~0). An uncovered face of a whole
// part's piece is filled only when this is at least kOutlinedFace: only true openings are capped.
float outlinedShare(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const std::vector<BreakableOwnTriangle>& own);
constexpr float kOutlinedFace = 0.25f;

// A piece of a capped part (breakable.structure part caps = true): its outer faces (triangle numbers) that no triangle of
// its model lies on (a board's top, bottom and ends, which a Synty wall leaves out), and the model triangle whose
// picture those faces and its broken faces wear (UINT32_MAX: none, they stay plain). KD 2026-12-04.
struct BreakableCaps {
    std::vector<uint32_t> faces;
    uint32_t from = UINT32_MAX;
};

// breakable.* on Jolt: the boxes, their pieces and how they are drawn (see the notes above BreakableLook).
class ScriptBreakables {
public:
    // Set by ScriptModule: the look of a model by the id models.load gave (null when there is no such model).
    std::function<std::shared_ptr<const BreakableLook>(long long)> modelLook;
    // The boxes' pieces live in `world`.
    explicit ScriptBreakables(RigidWorld& world);
    ~ScriptBreakables();
    ScriptBreakables(const ScriptBreakables&) = delete;
    ScriptBreakables& operator=(const ScriptBreakables&) = delete;

    // Adds the breakable.* functions to a script.
    void bind(ScriptVM& vm);
    // A box from its description, owned by `source`. 0 when the world is full.
    // standing: it stands on what is under it and carries its own weight
    // (RigidBreakables::Options::structural, its bottom pieces anchored,
    // the limits of its material: a glass pane or a plank wall that stays
    // up until it's hit, then what lost its hold falls; what breaks it goes
    // on through, Options::breakThrough 0.7). Local only.
    // material: a shared material id (khy/MaterialLibrary.h, "cardboard") for its density, strength, pattern and colour,
    // and a hollow one's walls only (MaterialInfo::shell); "" = what the model's asset is made of (khy/PropMaterials.h),
    // else desc.look's. Local: other players get desc.look.
    // `tuning`: this copy's own physics on top of its material (and its asset's, PropMaterials::tuning).
    uint32_t make(const script_net::RigidBoxSpawn& desc, const std::string& source, bool standing = false,
                  const std::shared_ptr<const BreakableLook>& model = nullptr, const std::string& material = {},
                  const MaterialTuning& tuning = {});
    // The material an object breaks, dents and stops bullets by: its own tuned copy, or the library's; nullptr when
    // it has none.
    const MaterialInfo* materialOfObject(uint32_t id) const;
    // breakable.structure: boxes bonded where they touch, carrying their
    // weight (khy::makeStructure, RigidBreakables::Options::structural).
    // Local only for now: not offered to the network. 0 when the world is full.
    uint32_t makeStructure(RigidFracture fracture, const glm::vec3& position, const RigidBreakables::Options& options, std::vector<glm::vec3> chunkColors,
                           const std::string& source);
    // Takes a box away (onGone for its network id, onRemoved).
    void remove(uint32_t id);
    // Takes these away as remove() does, and what was at rest round them stays at rest: the editor's undo of Move into
    // Scene takes the scene's copy away and puts the original back in the same place (G906).
    void removeAtRest(const std::vector<uint32_t>& ids);

    // The editor's Delete: every breakable whose key (keyOf) is in `keys` is taken out of the world (not drawn, not
    // hit, not listed) and one no longer in it comes back. The breakable itself stays, so scripts keep their ids.
    void setRemoved(const std::set<std::string>& keys);
    // Deleted ones are out of the world and not drawn; hidden ones are only not drawn (a hidden one stays listed, and
    // in the physics: hiding wakes and moves nothing, the real KD check 19 Dec: hiding breakables woke 13 -> 324 bodies
    // and what stood on them fell). `moved` shifts one by its first three numbers from where it was made.
    // A key "<keyOf>/<piece>" (pieceKey) edits one piece of it alone (G943), see the pieces below.
    void setEdits(const std::set<std::string>& removed, const std::set<std::string>& hidden, const std::map<std::string, std::array<float, 7>>& moved);
    // The editor's cut-away (Kees 19 Dec: "the items inside the house are hard to reach"): pieces whose middle is higher
    // than `y` are not drawn, so a house shows its rooms from above. Only the picture: the physics keeps every piece.
    // kNoCut (the default) draws them all. Every piece is drawn again when it changes.
    static constexpr float kNoCut = 1e30f;
    void setCutAbove(float y); // the height (world y) over which pieces are not drawn, kNoCut: all drawn
    float cutAbove() const { return m_cutAbove; } // kNoCut when off
    // The editor's Isolate (G923, H): on, only the breakables in `keep` are drawn (the picture only: every one keeps its
    // physics). Off draws them all again.
    void setOnly(bool on, std::set<uint32_t> keep);
    // One piece of a breakable, for the editor (G943, Kees 19 Dec: "everything can be selected and manipulated", a wall
    // panel or a post of a house on its own): a structure's part (every bit cut from it since goes with it), else one of
    // its pieces. Its key, "<keyOf>/<piece>", goes in setEdits' sets like a whole one's:
    //  - hidden: not drawn (its physics stays, nothing wakes);
    //  - deleted: taken out (RigidBreakables::takeChunks), its bonds with it, so what it held stands or falls on its own
    //    and the rest breaks as before round the gap;
    //  - moved: its bonds to the rest break (RigidBreakables::detach) and it goes that far from where it was made, held
    //    by the world only if it stands on the ground (an anchor); otherwise it is a loose piece, asleep where it was put
    //    until something touches it.
    // Taking a delete or a move back makes the breakable again as it was before its first one (a snapshot taken then),
    // with the same id, and puts the edits still wanted on it.
    static constexpr uint32_t kNoPiece = UINT32_MAX;
    std::string pieceKey(uint32_t id, uint32_t piece) const; // "<keyOf>/<piece>", "" when it has no key
    // Splits a piece key into its breakable's key and the piece; false for a whole breakable's key.
    static bool splitPieceKey(const std::string& key, std::string& home, uint32_t& piece);
    uint32_t pieceCount(uint32_t id) const; // a structure's parts, else its pieces (0 for an unknown id)
    bool isStructure(uint32_t id) const;    // its pieces are a structure's parts (breakable.structure)
    // The drawn piece a ray meets first (nearest), kNoPiece for none; `distance` gets how far along the ray. A piece not
    // drawn (hidden, over the cut-away, isolated away) is passed through, so a click reaches what is inside.
    uint32_t pieceOnRay(uint32_t id, const glm::vec3& origin, const glm::vec3& direction, float* distance = nullptr) const;
    // Where a piece is now, a box round its bits in the world; false when it has none left (deleted or unknown).
    bool pieceBounds(uint32_t id, uint32_t piece, glm::vec3& lo, glm::vec3& hi) const;
    // What a piece is made of (its first bit's material, "" when unknown).
    std::string pieceMaterial(uint32_t id, uint32_t piece) const;
    uint32_t idOfKey(const std::string& key) const; // the breakable with that saved key, 0 for none
    // The same breakable again after a restart: the script that made it, where it was made and how many pieces it has.
    std::string keyOf(uint32_t id) const;
    // A piece breaks into smaller ones where it is (a brick hit hard, a
    // lump landing from high up): the piece goes (RigidBreakables::takeChunk)
    // and pieces about `pieceSize` wide take its place: its hull cut along
    // a Voronoi diagram (exact, well under a millisecond), each drawn as the
    // hull it collides with. They move as it moved, thrown `spread` m/s out
    // from its middle and `push` along. They are a new object (its id is
    // returned, 0 when the piece isn't there or is too small to cut), drawn
    // like their parent, gone when their last piece has gone.
    uint32_t crumble(uint32_t id, uint32_t chunk, float pieceSize, float spread = 0.0f, const glm::vec3& push = glm::vec3(0.0f));
    // Pieces on their own that hit something faster than this (m/s) crumble
    // by themselves into pieces a third their size, down to crumbleSmallest
    // (0 = never; the destruction demo uses 7). At most crumblePerUpdate a frame.
    float crumbleSpeed = 0.0f;
    float crumbleSmallest = 0.05f; // m: pieces smaller than twice this don't crumble
    size_t crumblePerUpdate = 4;
    size_t maxCrumbles = 400;      // crumbled objects at once; past it the oldest go
    // The box with this network id, 0 = none.
    uint32_t idOfNet(uint16_t netId) const;
    // A box was made (by a script or make()): return its network id, or 0
    // to keep it local. A box with a network id going away is reported to onGone.
    std::function<uint16_t(uint32_t id, const std::string& source, const std::vector<uint8_t>& desc)> onMade;
    std::function<void(uint16_t netId)> onGone;
    std::function<void(uint32_t id)> onRemoved; // any box going away (removed, released, cleared)
    // Hosting began: offer every box without a network id to onMade again.
    // Hosting ended: forget them all.
    void replicateAll();
    void forgetNetIds(); // hosting ended: every box loses its network id
    // For a client: a box built from the host's description takes its id.
    void setNetId(uint32_t id, uint16_t netId);
    // A box's description and owner (world saves); null / "" when unknown.
    const std::vector<uint8_t>* descOf(uint32_t id) const;
    std::string sourceOf(uint32_t id) const; // its owner (world saves); "" when unknown
    // What it is, for a person: its model's name (or its material), its number and the script that made it
    // ("Couch_01 (breakable 12, meteor_house.lua)"); "" when there is no such breakable.
    std::string describe(uint32_t id) const;
    // Counts as broken already: update() won't report it (a restored save).
    void setBroken(uint32_t id);
    // (id, network id) of every box that has one.
    std::vector<std::pair<uint32_t, uint16_t>> netIds() const;
    // After the world stepped this frame, with its contacts. Returns the
    // ids that broke for the first time (for the Break hook).
    std::vector<uint32_t> update(float dt, const std::vector<RigidWorld::Contact>& contacts);
    // Every piece, in world space: solid ones into (v, idx), see-through
    // ones (glass, ice) into (gv, gidx) with drawTranslucent's uv. False
    // when they are the same as last call's (nothing moved, broke or went):
    // nothing new to send to the GPU.
    bool appendMeshes(std::vector<Vertex>& v, std::vector<uint32_t>& idx, std::vector<Vertex>& gv, std::vector<uint32_t>& gidx) const;
    // The same pieces in four lists, without copying them: held (joined to
    // an anchor: a road, a standing wall), loose and moving, loose and at
    // rest (asleep, or still: RigidBreakables::restAfter), and see-through;
    // each a triangle soup (three vertices a triangle, no shared ones).
    // Returns which changed since the last call (bits kHeldBit, kLooseBit,
    // kRestBit, kGlassBit): send only those to the GPU. With a road
    // standing still under a few moving lumps only the lumps change (task
    // 132c: 130 000 vertices of street were sent every frame). Use this or
    // appendMeshes on one object, not both.
    static constexpr unsigned kHeldBit = 1u, kLooseBit = 2u, kGlassBit = 4u, kRestBit = 8u;
    // Gives the mesh lists of the pieces; returns how many.
    unsigned meshLists(const std::vector<Vertex>*& held, const std::vector<Vertex>*& loose, const std::vector<Vertex>*& resting,
                       const std::vector<Vertex>*& glass) const;
    // G472: one piece's run of a loose bucket's vertices when instancedPieces is on: the vertices are in the piece's own space
    // (made once), drawn with the piece's matrix (pieceTransform) as a push constant; no per-frame rebuild or upload while it moves.
    // chunk kWorldPiece: those vertices are already in world space (a whole model body): identity.
    static constexpr uint32_t kWorldPiece = 0xffffffffu;
    // One piece of a loose bucket: its run of vertices and the bounds of them in its own space (G472).
    struct PieceRange {
        uint32_t item = 0, chunk = 0;
        uint32_t first = 0, count = 0;       // vertices (the indices count up)
        glm::vec3 centre{ 0.0f };            // bounds of the vertices as made (the piece's own space; world for kWorldPiece)
        float radius = 0.0f;
    };
    // The same pieces in small groups ("buckets": up to kBucketPieces pieces of one breakable in one of the four
    // lists), for a renderer per bucket: a piece breaking off a standing wall rebuilds and re-sends only its own
    // bucket, not every standing wall (CB on heavy rubble 2026-11-26: one held list of 868 000 vertices was made
    // again and uploaded whole on every break, 25-100 ms). `changed` gets every bucket that changed since the last
    // call: its key, its list (kHeldBit .. kRestBit as a list number 0 loose 1 glass 2 rest 3) and its triangles
    // (a soup; empty: the bucket is gone, drop its renderer). Returns true when every renderer made from earlier
    // calls must be dropped first (everything was cleared). Use this, meshLists or appendMeshes, not two of them.
    struct BucketChange {
        const std::vector<PieceRange>* pieces = nullptr; // non-null: a loose bucket of pieces in their own spaces (instancedPieces)
        uint64_t key = 0;                        // the bucket, stable while it exists
        uint8_t list = 0;                        // 0 held, 1 loose, 2 glass (drawTranslucent), 3 resting
        const std::vector<Vertex>* verts = nullptr; // its triangles now (valid until the next call); empty: gone
        uint8_t texture = 0;                     // texturePath(texture) is drawn on them; 0: none
    };
    // On: a piece of a material with a picture (MaterialInfo::texture) has it on its outer faces, handed out by
    // meshBuckets in buckets of its own (BucketChange::texture). For a caller that draws textures (ScriptModule).
    bool textured = false;
    // Whether a piece finds its model triangles with the model's tree (G475, the default) or by looking at every
    // triangle (the way before it). Both give the same answer; KHY_PIECE_TREE=0 starts without it, for a same-build
    // before/after of a wreck (the PC bisect of n127 vs n130, coordinator 2026-12-08).
    bool pieceTrees = pieceTreesFromEnvironment();
    static bool pieceTreesFromEnvironment(); // false when KHY_PIECE_TREE=0
    // Whether a material's picture can be drawn (the file is there); unset: every one. A missing one draws the colour.
    std::function<bool(const std::string&)> textureFound;
    // G430a: the file on this machine a material's picture (as the material names it) is read from, for breakable.bakeStatic
    // to copy beside its OBJ ("" = not found); unset: the name as stored.
    std::function<std::string(const std::string&)> textureFile;
    // The picture of BucketChange::texture, as the material names it ("" for 0).
    const std::string& texturePath(uint8_t texture) const;
    // The materials (MaterialLibrary ids) of the pieces on physics body `body`, most pieces first.
    std::vector<std::string> materialsOfBody(RigidWorld::BodyId body) const;
    static constexpr uint32_t kBucketPieces = 128; // pieces in a bucket at most
    // G472 (a phone, or KHY_PIECE_INSTANCES=1): loose pieces keep their vertices in their own space and are drawn each with its matrix,
    // instead of being transformed, joined and uploaded again every frame they move. Set before the first meshBuckets; not with meshLists.
    bool instancedPieces = false;
    // The matrix of piece `chunk` of breakable `item` as last drawn (identity when unknown).
    glm::mat4 pieceTransform(uint32_t item, uint32_t chunk) const;
    // G430: the triangles of breakables `ids` (every one when empty) as they were last drawn, in world space (a triangle soup;
    // pieces in their own space are moved by their matrix). Reads only what the drawing already made, changes nothing.
    // Pictured triangles (a textured house's bricks and roof tiles) are in it too; `pictures`, when given, gets one entry per
    // triangle: the picture's file, or "" for a plain one. Returns how many pieces gave triangles.
    size_t worldTriangles(const std::vector<uint32_t>& ids, std::vector<Vertex>& out, std::vector<std::string>* pictures = nullptr) const;
    // What each piece of every modelled breakable wears, found now on worker threads (ScriptModule calls it when the
    // scripts have started, behind the load screen) rather than on the first frame they are drawn (G474: KD's first
    // frame spent 4.9 s here).
    void prepareMeshes() const;
    // Every picture the breakables' pieces will wear (their models' own the triangles use, and their materials'), as
    // textureFound is asked for them: the caller loads them behind the load screen and not on the first frame drawn
    // (PC n128 KD meteor: 2.0 s of the first frame). Slots (BucketChange::texture) are still handed out in drawing order.
    // firstItem: only the breakables made from that one on (itemCount() before them), so a caller asking after each
    // script does not go over the earlier ones again (G474c).
    std::vector<std::string> pictures(size_t firstItem = 0) const;
    size_t itemCount() const { return m_items.size(); } // breakables made so far (and not removed)
    // The buckets that changed since the last call (see above); true: drop every earlier one first.
    bool meshBuckets(std::vector<BucketChange>& changed) const;
    // Removes everything a script made.
    void release(const std::string& source);
    // Removes everything.
    void clear();
    // How many breakables there are.
    size_t count() const { return m_items.size(); }
    std::vector<uint32_t> ids() const; // every breakable it draws (crumbs too)
    RigidBreakables& rigid() { return m_rigid; } // the pieces, bodies and breaks under the drawing
    // The nails, screws, bolts, straps and glue on its pieces (fastener.*, khy/Fasteners.h).
    Fasteners& fasteners() { return *m_fasteners; }
    // What a breakable.box (or its crumbs) is made of ("glass", "stone",
    // "wood", "ice", "iron"); "" for a structure (its pieces say) or an unknown id.
    std::string materialOf(uint32_t id) const;
    // A breakable's layers (bits as physics.layer gives them): which the camera's see-through may hide
    // (Lighting::seeThroughLayers). breakable.structure{layers = ...} or breakable.setLayers. 1 (the first layer) by default.
    uint32_t layersOf(uint32_t id) const;
    const RigidBreakables& rigid() const { return m_rigid; } // the pieces, bodies and breaks under the drawing
    size_t maxPerScript = 64;

    // A baked wreck (G331, khy/BreakableBake.h): the breakables `ids` and every crumb made from them, as they lie now,
    // the ids given first in their order. Unknown ids are left out.
    std::vector<BakedBreakable> bake(const std::vector<uint32_t>& ids) const;
    // Rebuilds a baked wreck for `source`, every piece moved by `offset`, all of it asleep. The new ids in the file's
    // order (0 for one that could not be made: `why` names the first).
    std::vector<uint32_t> unbake(const std::vector<BakedBreakable>& items, const glm::vec3& offset, const std::string& source,
                                 std::string* why = nullptr, const std::string& bakedFrom = {});
    // The baked wreck file a breakable was loaded from (its name, as unbake was given it), "" for one made in play.
    std::string bakedFrom(uint32_t id) const;
    // breakable.char: the pieces of `id` whose middles are within `radius` of `pos` (world) burnt up to `amount` (0..1),
    // less toward the edge; a piece keeps the most it ever had. How many pieces it darkened.
    size_t charRound(uint32_t id, const glm::vec3& pos, float radius, float amount);

    // Where breakable.save writes and breakable.load reads a name or relative path (set by ScriptModule: the project's
    // folder to write, then the game's folder to read too). Unset: the working folder.
    std::function<std::string()> writeFolder, readFolder;

    // breakable.plate: a plate that dents where it is hit and stays dented (khy::Dents), by what it is made of
    // (MaterialInfo::impact, physics research 8.2: the dent's depth and width from the blow, the metal's yield and the
    // plate's thickness; it tears where a blow stretches it too far). Hits are what lands on it (a contact faster than
    // plateSpeed, the other body's mass and size) and bullets (bullet.fire). A static box body; drawn by meshBuckets.
    // size.z is its thickness. Returns its body.
    RigidWorld::BodyId addPlate(const glm::vec3& centre, const glm::vec3& size, const glm::quat& rotation, const std::string& material,
                                const glm::vec3& color, const std::string& source);
    // Dents the whole model breakable `id` (breakable.box{model} of a creasing material, Item::dents) as a blow of
    // `mass` kg, `radius` m at `velocity` landing at `point` would; false when it has none or nothing moved.
    bool dentBreakable(uint32_t id, const glm::vec3& point, const glm::vec3& velocity, float mass, float radius);
    // A blow on a plate (its body): `mass` kg of `radius` m at `velocity`, at `point`. Returns the response (Blow::None
    // when `body` is no plate).
    MaterialInfo::Response hitPlate(RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& velocity, float mass, float radius);
    // What a plate (its body) is made of, a materials id; "" for no plate. Bullets read it.
    std::string plateMaterial(RigidWorld::BodyId body) const;
    // How deep a plate is dented at its deepest (m); 0 for no plate.
    float plateDeepest(RigidWorld::BodyId body) const;
    float plateSpeed = 1.0f;        // m/s: slower contacts don't dent (something resting on it)
    float plateHitEvery = 0.15f;    // s: one blow per body per plate in this long (a bouncing ball, not every step)

private:
    // G943: the editor's edits of single pieces of one breakable, by piece number (pieceKey).
    struct PieceEdits {
        std::set<uint32_t> removed, hidden;
        std::map<uint32_t, glm::vec3> moved; // how far from where it was made
        bool operator==(const PieceEdits& o) const { return removed == o.removed && hidden == o.hidden && moved == o.moved; }
    };
    // One box (or structure, or model with dents): its pieces in m_rigid plus what the script gave it.
    struct Item {
        uint32_t id = 0;
        std::string source;
        std::string home;                   // keyOf: fixed when it was made
        bool takenOut = false;              // setEdits: not drawn (deleted or hidden)
        bool physicsOut = false;            // setEdits: out of the physics (deleted only)
        bool sleptOut = false;              // setEdits: it was at rest when it was taken out of the physics (put back asleep)
        bool gone = false;                  // deleted: not listed either
        glm::vec3 shifted{0.0f};            // the move already applied
        glm::vec3 color{1.0f};
        bool glass = false;
        bool broken = false;
        std::vector<uint8_t> netDesc;
        uint16_t netId = 0;
        std::vector<glm::vec3> chunkColors; // breakable.structure: per piece (its material's)
        bool crumbs = false;                 // made by crumble(): goes when its last piece has
        std::string material;                // breakable.box's look name (materialOf)
        std::shared_ptr<const BreakableLook> model; // drawn instead of the box while it is whole (breakable.box{model=})
        glm::vec3 modelScale{1.0f};                // fits the model's bounds to the box
        // breakable.structure parts with their own model (part.model): 1 per given part that has one. Its pieces draw only
        // the model's own triangles inside them and their broken faces, never the part's box (what you see is what breaks).
        std::vector<uint8_t> partModelled;
        uint32_t layers = 1u;                      // layersOf
        std::string baked;                         // bakedFrom
        // A model of a material that creases (cardboard, plastic: MaterialInfo::crease, shell): its surface, dented and
        // folded where it is hit while it is whole (khy::Dents keeps the triangles in order, so its picture stays on).
        std::shared_ptr<Dents> dents;
        uint64_t dentStamp = 0;                    // counts its dents (the drawn model is made again)
        // breakable.char: how burnt each piece is, 0 clean .. 1 charcoal, drawn into its colour (no decal: a phone with
        // decals off shows it too). Per piece as numbered when it was charred; a piece cut since takes its parent's.
        std::vector<float> chunkChar;
        uint64_t charStamp = 0;                    // counts the charrings (its pieces are drawn again)
        std::shared_ptr<const MaterialInfo> tuned; // its material with its own tuning (khy::MaterialTuning), when it has one
        std::unordered_map<RigidWorld::BodyId, float> lastBlow; // plateHitEvery, per body that hit it
        PieceEdits pieces;                                      // G943: the piece edits on it now
        std::shared_ptr<RigidBreakables::Snapshot> beforePieces; // as it was before its first deleted or moved piece
        glm::vec3 beforeShift{0.0f};                             // its whole move (shifted) when that was taken
        std::vector<uint8_t> chunkHidden;                        // per bit: a hidden or deleted piece's, not drawn
    };
    // The bits (chunks) of piece `piece` of an item now: a structure's part's, else that one piece.
    std::vector<uint32_t> chunksOfPiece(const Item& item, uint32_t piece) const;
    // Puts `want` on an item: hidden ones by the picture only, deletes and moves in the physics (made again from
    // beforePieces first when one is taken back). ScriptBreakablesPieces.cpp.
    void applyPieceEdits(Item& item, const PieceEdits& want);
    void redrawItem(uint32_t id); // every bit of one breakable drawn again (or dropped) on the next meshes
    // A blow on a whole model with dents (Item::dents): a dent, and past the material's crease a fold through the
    // hit. `point` and `velocity` in the world. True when it moved.
    bool dentItem(Item& item, const glm::vec3& point, const glm::vec3& velocity, float mass, float radius);
    void offer(Item& item); // hands a box to the network (onMade) once; structures stay local
    // How burnt a piece is (0..1), its parent's when it was cut after the charring.
    float charOf(const Item& item, const RigidFracture& f, uint32_t chunk) const;
    static std::string homeKey(const std::string& source, const glm::vec3& at, const RigidFracture* f); // "break:<script>@<cm x,y,z>:<pieces>": its saved key
    RigidBreakables m_rigid;
    std::unique_ptr<Fasteners> m_fasteners;
    std::vector<Item> m_items;
    // appendMeshes' / meshLists' last world-space triangles, per piece (see there).
    static constexpr uint8_t kHeldList = 0, kLooseList = 1, kGlassList = 2, kRestList = 3, kLists = 4, kNoList = 255;
    static constexpr unsigned kAllLists = 15u;
    static_assert(kHeldBit == 1u << kHeldList && kLooseBit == 1u << kLooseList && kGlassBit == 1u << kGlassList && kRestBit == 1u << kRestList);
    unsigned refreshMeshes() const; // the pieces that moved or opened made again; returns the lists that changed (bits)
    // A box's pieces as last drawn, kept so only what moved, opened or was dented is made again: each piece's place,
    // triangles (plain and with pictures), the model's own triangles inside it, its caps and the list it is drawn in.
    struct ItemMesh {
        uint64_t version = 0;
        std::vector<glm::mat4> at;
        std::vector<std::vector<Vertex>> verts;
        // textured: piece c's triangles with pictures on them, per picture (m_textures index + 1)
        std::vector<std::vector<std::pair<uint8_t, std::vector<Vertex>>>> tex;
        std::vector<std::vector<uint32_t>> source; // a model's pieces: each outer face's nearest model triangle
        // A model's pieces: the model's own triangles inside each piece (clipped to it, in the item's space), with the
        // model triangle each came from, so a broken shed's boards and door keep the model's look (KD 29k).
        std::vector<std::vector<BreakableOwnTriangle>> own;
        std::vector<uint8_t> ownDone;
        // A part-model piece's outer faces that none of its model's triangles lie on (a Synty board's ends and edges,
        // the wood between a wall's two skins), found with own: drawn as its broken faces are, so it is solid wood all
        // round instead of an open shell (KD 2026-12: "when i break pieces they look hollow").
        std::vector<std::vector<glm::vec3>> caps;
        std::vector<uint64_t> open; // per piece: hash of which crack faces were open
        std::vector<uint8_t> local; // per piece: its vertices are in its own space (instancedPieces, loose list)
        std::vector<uint8_t> list;  // per piece: the list it is drawn in (kNoList: gone)
        bool wasModel = false;      // the whole box was drawn as its model last time
        bool awake = true;          // a body of it was awake last time: look at its pieces again this time
        uint64_t dentStamp = 0;     // Item::dentStamp it was drawn with
        uint64_t charStamp = 0;     // Item::charStamp it was drawn with
    };
    mutable std::unordered_map<uint32_t, ItemMesh> m_meshes;
    float m_cutAbove = kNoCut; // setCutAbove: pieces higher than this are not drawn
    bool m_onlyOn = false;     // setOnly: only m_only's breakables drawn
    std::set<uint32_t> m_only;
    void redrawAll(); // every piece looked at and drawn again (after the cut or Isolate changed)
    // What the lists were last made from (each box's id and version), so only a change remakes them.
    struct Drawn {
        std::vector<std::pair<uint32_t, uint64_t>> items; // id, version
        std::vector<Vertex> lists[kLists];                 // held, loose, glass, resting
        bool fresh = true; // nothing handed out yet (or cleared since)
    };
    mutable Drawn m_drawn;
    // meshBuckets: which buckets changed (keys, see bucketKey), their triangles, the keys each breakable has.
    static uint64_t bucketKey(uint32_t id, uint8_t list, uint32_t piece, uint8_t texture = 0) {
        return (uint64_t(id) << 32) | (uint64_t(list) << 24) | (uint64_t(texture) << 16) | uint64_t((piece / kBucketPieces) & 0xffffu);
    }
    // The slot of picture `path` (added when new); 0 when it can't be drawn.
    uint8_t textureSlot(const std::string& path) const;
    // What piece c of an item is made of.
    std::string materialOfPiece(const Item& item, const RigidFracture& f, uint32_t c) const;
    mutable std::vector<std::string> m_textures; // the pictures in use, slot - 1
    // A model's triangles in a tree, at the size a breakable has it: which model triangle a piece's face wears and which
    // lie inside a piece are found through it (G475). Kept while a breakable uses the model.
    struct ModelTree {
        std::shared_ptr<const BreakableLook> look;
        glm::vec3 fit{ 1.0f };
        std::unique_ptr<TriangleBvh> tree;
    };
    mutable std::vector<ModelTree> m_modelTrees;
    // The tree of `look`'s triangles scaled by `fit`: made the first time it is asked for, kept while a breakable uses it.
    const TriangleBvh& modelTree(const std::shared_ptr<const BreakableLook>& look, const glm::vec3& fit) const;
    // A piece of a model: which model triangle each outer face wears and the model's own triangles inside it (G474/G475).
    // prepareLooks finds them for every new piece of an item on worker threads (when there are kLookWorkerMin or more).
    static constexpr size_t kLookWorkerMin = 16;
    // Piece c's part kind in a structure with part models: 0 none (or no part models), 1 a modelled part, 2 a plain part.
    static uint8_t partKindOf(const Item& item, const RigidFracture& f, uint32_t c);
    // Piece c's face triangles (im.source) and own model triangles (im.own, im.caps), where not found yet; safe on a
    // worker when no two calls share a piece. trees: with the model's tree (pieceTrees) or every triangle in turn.
    static void findPieceLook(const Item& item, const RigidFracture& f, ItemMesh& im, uint32_t c, const TriangleBvh& model, bool trees);
    // findPieceLook for every piece of the item that has none yet, on worker threads (kLookWorkerMin or more pieces).
    void prepareLooks(const Item& item, const RigidFracture& f, ItemMesh& im) const;
    mutable uint64_t m_materialsSeen = 0;        // MaterialLibrary::revision() the meshes were made with
    mutable uint64_t m_madeStamp = 0;            // materialsOfBody's answers, and what they were made from
    mutable std::unordered_map<RigidWorld::BodyId, std::vector<std::string>> m_made;
    mutable bool m_listsUsed = false;   // meshLists / appendMeshes asked: keep the four whole lists too
    mutable bool m_bucketsUsed = false; // meshBuckets asked: note which buckets change
    mutable bool m_bucketsReset = true; // the next meshBuckets says "drop every renderer"
    mutable std::unordered_set<uint64_t> m_bucketDirty;
    mutable std::unordered_map<uint64_t, std::vector<PieceRange>> m_bucketPieces; // instancedPieces: the pieces' runs of a loose bucket
    mutable std::unordered_map<uint64_t, std::vector<Vertex>> m_buckets;
    // A metal plate that dents where something hits it fast enough (plateSpeed).
    struct Plate {
        Dents dents;
        RigidWorld::BodyId body = RigidWorld::kNoBody;
        glm::mat4 transform{ 1.0f };
        std::string material, source;
        glm::vec3 size{ 1.0f }, color{ 0.5f };
        mutable bool dirty = true;
        bool gone = false;
        std::unordered_map<RigidWorld::BodyId, float> lastHit; // plateHitEvery
    };
    std::vector<Plate> m_plates;
    float m_time = 0.0f;
    static constexpr uint32_t kPlateIds = 0xffff0000u; // bucket ids of plates: kPlateIds + index
    void platesFromContacts(const std::vector<RigidWorld::Contact>& contacts); // the step's fast contacts dent the plates they touch
};

} // namespace khy
