#pragma once
// RigidBreakables: pre-cut objects that break on Jolt (ENG-F34).
#include "khy/JointLibrary.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/StressSolver.h"
#include "khy/net/BreakableLink.h"

#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace khy {

// Credit: the chunk-and-bond model and its damage idea come from NVIDIA Blast, the destruction
// library inside the PhysX 5 repository (https://github.com/NVIDIA-Omniverse/PhysX, BSD-3): an
// object cut beforehand into chunks, a graph of bonds between them, damage taken by the bonds
// near a hit, and each group that still holds together a body of its own. Idea only; nothing
// copied. We changed it to run on Jolt (compound bodies), with our own contact damage and the
// stress solver in khy/StressSolver.h.
// Objects pre-cut into pieces (khy::RigidFracture) that break when hit,
// all on Jolt, the way NVIDIA Blast drives PhysX: the pieces still bonded
// together are one compound body; every hit (a contact, from the speed and
// the masses on both sides) damages the bonds near where it landed; once
// bonds break, each group that still holds together becomes a body of its
// own, starting where its part of the old body was and moving as it moved.
// Those bodies are ordinary Jolt bodies: they land on the level, knock
// crates over, pile up, and a group of pieces can be broken again by the
// next hit. Single pieces go on the debris layer (characters walk through
// them, rays don't see them) and, past `maxDebris`, the smallest at rest out of
// view is removed (never one 1 m long: debrisKeepSize). Needs no FEMFX, so it
// works in every build with Jolt.
//
//   khy::RigidBreakables breaks(world);
//   auto id = breaks.add(khy::makeRigidFracture(cut.mesh, cut.chunkOfTet, 400.0f), position, rotation, {});
//   // every frame, after the world stepped:
//   breaks.step(dt, rigidBodyModule.frameContacts());
//   glm::mat4 m = breaks.chunkTransform(id, piece); // draw piece `piece` (object space) with it
//
// Multiplayer: it is a net::BreakableLink, so NetModule can make an
// object break the same way on every machine (net.replicateBreakable(id,
// breaks), docs/NETWORKING.md "Breakables"): the host's breaks from its
// hits, a client's copy follows the bonds the host's broke. The same cut
// and the same broken bonds give the same pieces; where they then fly is
// each machine's own.
class RigidBreakables : public net::BreakableLink {
public:
    using ObjectId = uint32_t;
    using BodyId = RigidWorld::BodyId;

    // Gravity times this for the loose pieces of every breakable made from now on, on top of each one's Options::gravity
    // (1 = the world's). Lua breakable.gravity, the editor's Watch panel (a breakable's row). KD 2026-12-05: "less floaty".
    static void setPieceGravity(float times) { s_pieceGravity = times < 0.0f ? 0.0f : (times > 10.0f ? 10.0f : times); }
    // The piece-gravity multiplier now in effect (setPieceGravity).
    static float pieceGravity() { return s_pieceGravity; }

    // Row 28 (destruction sounds): a body that came apart with loose pieces, for a crumble or shatter sound. Every
    // RigidBreakables (scripts', props', 2D) adds to one queue while collectBreaks is on; AudioModule turns it on and
    // takes the queue each frame. At most 256 wait: past that the oldest go (nobody is listening).
    struct Break {
        glm::vec3 point{ 0.0f };      // where it was hit, or came apart
        std::string material;         // the fracture material of its biggest loose part ("brick", "glass"); empty: the object's own
        uint32_t audioMaterial = 0;   // the object's Options::material (the audio material its contacts report)
        uint32_t pieces = 0;          // loose bodies it came apart into
        float mass = 0.0f;            // kg, those loose bodies together
    };
    // Turn the queue of breaks on or off (AudioModule turns it on; off empties it).
    static void collectBreaks(bool on);
    // The breaks since the last call, oldest first; the queue is empty after.
    static std::vector<Break> takeBreaks();

    // How a breakable is made: density, friction and how strong.
    struct Options {
        float density = 600.0f;      // kg/m^3 (wood ~600, stone ~2400, glass ~2500)
        float friction = 0.6f, restitution = 0.1f;
        uint32_t material = 0;       // reported in contacts (sounds)
        float strength = 400.0f;     // N s per m^2 of bond: see RigidFracture::setStrength
        float radius = 0.0f;         // how far a hit reaches through the bonds (full damage in its inner half); 0 = 3 x the average piece size
        float minImpulse = 1.0f;     // N s: lighter hits do nothing
        // m/s: slower touches do nothing, however heavy (settling rubble grinding a wall is no hit; CB, Kees 2026-12-09
        // "real hits only", G480). 0 = every reported touch counts.
        float minHitSpeed = 0.0f;
        float armAfterSeconds = 0.5f;// settle after being placed before it can break
        // G450: its single pieces are debris from the start (crumbs a break let go, ScriptBreakables::crumble): counted and
        // trimmed by maxDebris. false: a single part as built (a box, a shed's roof sheet) is never counted or trimmed.
        bool debris = false;
        float kick = 0.6f;           // share of a breaking hit by a moving body given to the pieces it struck (at most its speed)
        // Share of its approach speed a moving body keeps when what it hit
        // breaks (a car through a shop window, a ball through glass). The
        // physics step has already bounced it off the unbroken object by
        // the time the hit is seen; this gives it back its way through.
        // 0 = it bounces as off something unbreakable (the default).
        float breakThrough = 0.0f;
        bool singlesAreDebris = true;
        // A single piece is falling rubble only while it falls (characters pass through it, so a
        // crumbling floor drops the player instead of throwing them). Once it has lain still for
        // solidAfter seconds (slower than restSpeed), a piece at least solidMinSize across (m, its
        // longest side) becomes solid: characters stand on it and step over it, rays and pick-ups
        // see it, like a whole object (Kees 2026-11-24: "you can't step over them or on them").
        // Smaller bits (gravel) stay walk-through. solidAfter < 0: singles stay rubble for ever.
        float solidAfter = 0.4f;
        float solidMinSize = 0.06f;
        // The least a loose piece weighs (kg) (Kees 2026-12-03: "no 0 kg pieces"); a piece of several materials gets its
        // mass to 2 decimals. 0 = mass from volume x density alone.
        float minPieceMass = 0.1f;
        // A piece that comes loose slower than solidSpeed (m/s; cracked in place, still standing in
        // the wall) is solid from the start, if it is at least solidMinSize across: a character
        // walks into a cracked wall, never through it (PC batch 30, 2026-11-24: half the body in a
        // cracked panel). Rubble at rest also counts as slow below this speed (pieces pressed
        // together in a frame jitter for ever and never got under restSpeed).
        float solidSpeed = 1.0f;
        // Gravity times this for its loose pieces (RigidWorld::BodyDesc::gravity; 1 = the world's). Above 1 the rubble
        // drops and settles faster: heavier to the eye, less floaty (KD 2026-12-05). The editor's Breakables section and
        // Lua breakable.gravity set it for every breakable at once (setPieceGravity).
        float gravity = 1.0f;

        // Weight and supports (docs/BREAKABLES.md "Weight and supports").
        // On: the object carries its own weight through its bonds down to
        // its anchored pieces (khy::StressSolver). The part still joined
        // to an anchor stands fixed in the world (a building, a bridge);
        // a bond that can't take what it carries gives, and every part
        // that loses its last path to an anchor falls. Knock out a column
        // and the slab on it snaps by bending and comes down; melt a leg
        // and what stood on it follows. Off: as before (the pieces still
        // bonded are one moving body, whatever holds it up).
        bool structural = false;
        StressLimits limits;          // for a fracture without materials of its own (RigidFracture::materials)
        // Pieces whose lowest point is within this many metres of the
        // object's lowest point are anchored (it stands on the ground);
        // < 0: only the pieces marked Chunk::anchor.
        float anchorBottom = -1.0f;
        // A bond between two materials (stone on its steel frame) is this
        // times the weaker side, against hits and weight: the stone next
        // to the frame stays stuck to it when the rest of the wall goes.
        float mixedGrip = 1.5f;
        int stressIterations = 64;    // solver budget per step; an unfinished solve carries on next step
        size_t maxStressBreaks = 4;   // bonds that may give under weight per step: the collapse runs like a crack
        float strengthScale = 1.0f;   // x every weight limit (a game's "how sturdy are buildings" knob)
        // Bending steel (RigidFracture::Material::bend, task 27). Where a bond of it is used up, the two bodies are
        // joined by a hinge that resists turning with the moment the beam carries before it yields: tension x
        // bendSection x side^3 / 4 (side: the square root of the bond area, the beam's thickness there; 1 = a solid
        // bar, about 0.15 = an I-beam of that size, mostly air). Over that it turns, so the beam kinks and sags but
        // holds; bent bendGive degrees in all, it gives (the hinge goes and the beam is in two).
        float bendSection = 0.15f;
        float bendGive = 55.0f;       // degrees

        // Crushed on landing (docs/BREAKABLES.md "Coming to rest"). A falling part of
        // many pieces that is stopped hard: each of its joints takes the momentum
        // of the pieces standing on it (mass above x speed lost), times this, as
        // damage. The lowest floors give first, the part above drops onto them and
        // lands again: upper floors pancake instead of landing whole. (A contact
        // alone counts only what the rubble it lands on can give, and only where
        // it touches.) 0 = off (the default).
        float landingCrush = 0.0f;
        float crushSpeed = 3.0f;      // m/s of falling speed lost in a step before it counts
        size_t crushPieces = 6;       // only parts of at least this many pieces (loose bits are debris)
        float crushKeep = 0.5f;       // share of its falling speed what broke off keeps (it goes on down)
        float crushSpread = 0.6f;     // m/s to the side, at most, each loose part (so stacks topple)

        // Settling (docs/BREAKABLES.md "Coming to rest"). A pile of hull pieces
        // shakes and creeps on the spot for ever after it has come down: an
        // implosion's rubble had 50 lumps pressed 2-10 cm into the ground
        // under tonnes of slab, 370 bodies awake 30 s on, new contacts (and
        // impact sounds) every second. When the loose pieces' mass-weighted
        // speed (sqrt(2 x kinetic energy / mass)) has stayed under
        // settleSpeed for settleAfter seconds, they are all put to sleep
        // together, all but those still faster than settleFlying (sliding
        // or falling off the heap: they land and wake only what they hit).
        // A hit or a blast wakes them; they settle again. settleAfter 0 = off.
        float settleAfter = 2.0f;     // s
        float settleSpeed = 0.15f;    // m/s
        float settleFlying = 0.75f;   // m/s
        // A heap can also rock (or chip) for ever (task 132b: on soucouyant
        // 370 bodies of the same implosion rocked at 0.2-0.4 m/s, 12 t slabs
        // on 200 kg lumps, for 83 s; in the cloud the same heap slept after
        // 6 s: which one you get is chaos). The heap is "down" once its
        // speed is under settleCalmSpeed. settleCalm seconds after that its
        // loose pieces lose their spin, their sideways and their upward
        // speed at up to settleDamping per second (reached over a second;
        // falling is left alone, so nothing floats down). settleMax seconds
        // after it came down, whatever is slower than settleFlying sleeps
        // anyway. settleCalm 0 / settleMax 0 = off.
        float settleCalm = 0.5f;      // s
        float settleCalmSpeed = 0.6f; // m/s
        float settleDamping = 8.0f;   // 1/s
        float settleMax = 2.0f;       // s

        // Real fracture (docs/BREAKABLES.md "Real fracture", task 144): a hard
        // hit cuts the pieces round it with a pattern placed on the hit, small
        // at the hit and growing away from it (Müller et al. 2013), before it
        // damages the bonds; so what breaks off is shaped by where it was hit,
        // how hard and what it is made of, not by how the object was cut when
        // it was made. The crater's size comes from Hahn and Wojtan 2016: the
        // hit's peak force from its Hertz contact time, against the material's
        // tensile strength, capped by the volume its energy can crush. Local
        // only (a networked copy keeps its own cut: turn it off there).
        struct Fracture {
            bool enabled = false;
            bool contacts = true;      // hits by moving bodies that aren't ours (a ball, a car, a wrecking ball)
            bool landing = false;      // also our own pieces landing (on the ground or each other)
            bool blasts = true;        // blast(): cut round the charge
            bool strikes = true;       // strike() with a speed (bullets, tools)
            // For objects without materials of their own (RigidFracture::materials).
            ImpactPatternKind pattern = ImpactPatternKind::Shards;
            float young = 30.0e9f, poisson = 0.2f, tensile = 1.0e6f, crushEnergy = 0.5e6f;
            float smallest = 0.04f;    // m: pieces at the hit
            float growth = 0.45f;      // m bigger per m away from it
            float reachScale = 1.0f;   // x the crater (a game's "how much breaks" knob)
            float maxReach = 0.8f;     // m
            float extent = 2.5f;       // x the crater: how far its cracks run (cells past it are big)
            float contactRadius = 0.1f;// m: the hitter's radius, when not known
            float hitterYoung = 200.0e9f; // Pa: what hits it (steel)
            size_t maxCells = 32;      // pattern cells per hit
            size_t chunksPerHit = 4;   // pieces cut per hit, nearest first
            size_t piecesPerHit = 40;  // new pieces a hit may make (the nearest are cut first): the cost of a big hit stays in a frame
            size_t perStep = 4;        // hits cut per step (the rest only damage bonds)
            size_t maxChunks = 3000;   // pieces an object may grow to (a body holds 4096)
            float smallestPiece = 0.03f; // m: pieces smaller than twice this are not cut again (Hahn 2016 §5.2)
            float splinterStretch = 3.0f;// Splinters: x longer along the grain (the piece's longest side)
            // Hahn 2016 §3: cracks start across the largest tension. For a
            // structure, the bond loads round the hit give it; pieces come
            // out this many times thinner along it (1 = off).
            float stressStretch = 1.6f;
            float cutStrength = 1.0f;  // x the material's strength for the new faces between cut pieces
            // Cut pieces smaller than this (m, the side of a cube of the same
            // volume) are dust: removed (takeDust() says where, to puff dust).
            float dust = 0.018f;
            float craterDamage = 1.25f; // x the crater: how far a cutting hit damages bonds
        };
        Fracture fracture;
    };

    // Breakables in `world`; it must outlive them.
    explicit RigidBreakables(RigidWorld& world);
    ~RigidBreakables() override; // removes every body it made
    // Not copyable: it owns bodies in the world.
    RigidBreakables(const RigidBreakables&) = delete;
    RigidBreakables& operator=(const RigidBreakables&) = delete;

    // Places an object (its pieces in object space) at position/rotation,
    // moving at `velocity`. 0 when nothing could be made.
    ObjectId add(RigidFracture fracture, const glm::vec3& position, const glm::quat& rotation, const Options& options,
                 const glm::vec3& velocity = glm::vec3(0.0f));
    // Removes an object and every body made from it.
    void remove(ObjectId object);
    // Removes every object.
    void clear();
    // Drops every object without touching the world, for when the world may
    // already be gone (its bodies go with it).
    void forget() { m_objects.clear(); }

    // Once per frame, after the world stepped, with the contacts of those
    // steps (RigidBodyModule::frameContacts, or RigidWorld::takeContacts).
    void step(float dt, const std::vector<RigidWorld::Contact>& contacts);
    // An explosion: `impulse` (N s) at a world point reaching `radius` m.
    // Bonds broken. With `push` (m/s) the pieces that came loose (and any
    // moving body of ours in reach) are thrown away from the point, that
    // fast at its centre and less towards the edge; 0 = damage only (push
    // other bodies yourself, e.g. physicsBlast).
    size_t blast(const glm::vec3& worldPoint, float impulse, float radius, float push = 0.0f);
    // Several explosions at once (charges on a building's columns): the same
    // as one blast() each, but every body is rebuilt once, after all of
    // them, not once per charge (a building of hundreds of pieces is one
    // body: rebuilding it is the costly part).
    struct Blast {
        glm::vec3 point{0.0f};
        float impulse = 0.0f, radius = 1.0f, push = 0.0f;
        // Not zero: the way the pieces it frees go (a sledgehammer's swing), spread a little
        // round it, instead of out of the object from the charge.
        glm::vec3 dir{0.0f};
        // How near (m) one of an object's pieces must be for this charge to burst it (see chargeReach);
        // below 0: chargeReach x radius.
        float reach = -1.0f;
    };
    // Breaks things with blasts; returns how many broke.
    size_t blast(const std::vector<Blast>& blasts);

    // --- Real cracks that grow, hit by hit (Kees 2026-11-25: "hitting a spot causes a crack and repeatedly
    // hitting the same spot causes it to crack more ... if the crack reaches the other side then if you hit
    // it again the loose parts will fly out"). A sledgehammer, a pickaxe, a ram: each hit cuts the material
    // round it into real pieces (the fracture pattern of what it is made of, as Options::fracture's hits),
    // and opens the crack: the pieces inside it are pushed in and tilted a little, so their broken faces
    // show as dark splits, the crack wider and deeper with every hit on the same spot. Once a crack goes
    // all the way through, the next hit there breaks its pieces out and throws them along the swing.
    // Works on any object, with Options::fracture on or off. All of these are a game's to tune.
    struct CrackSettings {
        float spot = 0.35f;   // m: a hit this near an earlier one deepens that crack, further off it starts another
        float width = 0.16f;  // m: the crack's radius round the first hit
        float widen = 0.3f;   // each further hit on the spot makes it this share of `width` wider
        float hits = 4.0f;    // hits it takes for a crack to go all the way through (the next one breaks it out)
        float open = 0.025f;  // m: how far the cracked pieces are pushed in at the middle of the crack
        float tilt = 7.0f;    // degrees: how far they are tipped, so the splits between them catch the light
        float burst = 7.0f;   // m/s: how fast the pieces fly once the crack is through and it is hit again
        float spall = 0.45f;  // the front of the crack (its first third) bursts back out of the hit face at this share of
                              // `burst`, spread wide, the rest goes through: the hitter sees it burst (0: all go through)
        float cut = 0.1f;     // m: the smallest pieces a hit cuts at its middle (0: no cutting, the pieces it has)
        float maxThrough = 0.6f; // m: thicker than this, a crack never goes through (a dam, a bunker)
    };
    CrackSettings crack;
    // One setting of CrackSettings, for a tool or panel: its key, a label, what it does and its range.
    struct CrackField {
        const char* key;
        const char* label;
        const char* hint;
        float min, max;
        float CrackSettings::*value;
    };
    // Every crack setting, in panel order (Lua breakable.crack and the demo panel read it).
    static const std::vector<CrackField>& crackFields();
    // What a hit did.
    struct CrackHit {
        ObjectId object = 0;   // what it hit (0: nothing in reach)
        int hits = 0;          // hits on this spot so far, this one too
        float depth = 0.0f;    // 0..1: how far through the crack goes now
        bool through = false;  // it goes all the way through: the next hit breaks it out
        size_t cut = 0;        // new pieces cut by this hit
        size_t cracked = 0;    // pieces in the crack now
        size_t flew = 0;       // pieces broken out and thrown (the hit after it went through)
        size_t spalled = 0;    // of those, thrown back out of the hit face (CrackSettings::spall)
    };
    // A hit at a world point on the surface, going `dir` (into the object, need not be unit), with `impulse`
    // (N s, for the cut). The object is the one with a piece nearest the point, within `reach` m.
    CrackHit crackHit(const glm::vec3& worldPoint, const glm::vec3& dir, float impulse, float reach = 0.5f);
    // A piece pushed into a crack (crackHit): drawn moved in and tipped (chunkTransform has it), and its
    // broken faces shown even though it is still in the wall.
    bool chunkCracked(ObjectId object, uint32_t chunk) const;
    // Every crack an object has is forgotten (pieces back in place); its pieces stay cut.
    void clearCracks(ObjectId object);
    // A blow to one object (a shot, a bat): `push` (N s) at a world point
    // on it damages the bonds of the body nearest the point, and the piece
    // it lands on gets the push (the whole body if nothing broke).
    // radius 0 = the object's own reach. Bonds broken.
    // `speed` (m/s, 0 = unknown): with Options::fracture on, the hit first cuts
    // the pieces round it (fractureAt), then damages them.
    size_t strike(ObjectId object, const glm::vec3& worldPoint, const glm::vec3& push, float radius = 0.0f, float speed = 0.0f);
    // Real fracture by hand (Options::fracture): the pieces round a hit at a
    // world point, along `dir` (into the object), with `impulse` (N s) at
    // `speed` (m/s), are cut with the material's pattern. `reach` > 0 sets
    // the crater's radius (m) instead of working it out (a blast). Returns
    // how many new pieces were made (0: too weak a hit, or nothing to cut).
    // `crater` gets its radius (m) when something was cut: strike() and the
    // contacts then damage only the bonds within Fracture::craterDamage x it,
    // so what comes loose is the crater, not every fine piece in the old reach.
    size_t fractureAt(ObjectId object, const glm::vec3& worldPoint, const glm::vec3& dir, float impulse, float speed, float reach = 0.0f,
                      float contactRadius = 0.0f, float* crater = nullptr);
    size_t fracturesLastStep() const { return m_fractures; }   // hits that cut pieces, since step() began
    size_t fracturePieces() const { return m_fracturePieces; } // pieces cut, all time
    // Milliseconds the fracture work took last step.
    double fractureMsLastStep() const { return m_fractureMs; }
    // --- Flying debris (Kees 2026-11-24, Chaos Buddies: "these chunks ... fly with a certain velocity,
    // and if they hit somebody ... make them unconscious, like a full blown slap").
    // A loose piece (not held, not lying still) moving faster than `minSpeed` m/s now.
    struct Flying {
        BodyId body = RigidWorld::kNoBody;
        ObjectId object = 0;
        glm::vec3 point{0.0f};    // world: the middle of its pieces
        glm::vec3 velocity{0.0f}; // m/s
        float mass = 0.0f;        // kg
        float radius = 0.0f;      // m: a ball of its volume
    };
    // The loose pieces faster than minSpeed now; with `resting` every loose piece, lying still ones too (a pile in a bin).
    std::vector<Flying> flying(float minSpeed, bool resting = false) const;
    // A fast piece meeting a character's capsule (RigidWorld characters), found in step(): at least
    // hitSpeed m/s against the character and hitEnergy joules (half its mass x that speed squared).
    // The same piece and character again only after hitAgain seconds. hitSpeed 0 = not looked for.
    // Flying pieces are on the debris layer, which characters walk through; this is how a game
    // learns that one hit someone (ScriptModule: hook "DebrisHit").
    struct DebrisHit {
        RigidWorld::CharacterId character = 0;
        BodyId body = RigidWorld::kNoBody;
        ObjectId object = 0;
        glm::vec3 point{0.0f};    // world: the piece's middle
        glm::vec3 velocity{0.0f}; // m/s, against the character
        float mass = 0.0f, energy = 0.0f;
    };
    float hitSpeed = 4.0f;  // m/s
    float hitEnergy = 15.0f; // J: a 1 kg brick at 5.5 m/s; a fist in a hard punch is about 50-100
    float hitAgain = 0.5f;  // s
    // The hits found since the last call (and forgets them).
    std::vector<DebrisHit> takeDebrisHits() { return std::exchange(m_debrisHits, {}); }
    // Where cuts made dust (world, since the last call), and how much in all (m^3).
    std::vector<glm::vec3> takeDust() { return std::exchange(m_dust, {}); }
    // Dust made by cuts so far, in cubic metres.
    float dustVolume() const { return m_dustVolume; }
    // Loose pieces near a point are blown to dust: removed (a demolition
    // charge takes a section out of a column; cracked, it would still
    // stand on its own pieces). Bodies of at most `upTo` pieces, not held,
    // whose centre is within `radius`. Their centres go to `where` (to
    // puff dust there). Call it after blast(). Returns how many went.
    // `evenHeld`: held pieces too (a charge at a column's foot takes the
    // foot out; otherwise what fell lands on the stub).
    size_t pulverize(const glm::vec3& worldPoint, float radius, size_t upTo = 2, std::vector<glm::vec3>* where = nullptr, bool evenHeld = false);
    // Every bond goes and nothing is held any more: all of it falls apart
    // where it is (tempered glass hit hard enough dices all at once and
    // drops out of its frame). `push` (m/s) throws the pieces along `dir`
    // a little. Returns the pieces now loose.
    size_t shatter(ObjectId object, const glm::vec3& dir = glm::vec3(0.0f), float push = 0.0f);
    // Takes one piece out of an object: its bonds break and it is removed
    // (held or not). What it held up is then on its own. ScriptBreakables::crumble
    // puts smaller pieces in its place. False when it isn't there.
    bool takeChunk(ObjectId object, uint32_t chunk);
    // `made` was made from body `from` of `parent` (a thrown piece broken into crumbs): if that piece was
    // thrown by a burst, the crumbs go on as it did and can't hit `parent` as a blow (burstQuiet).
    void passOnBurst(RigidWorld::BodyId from, ObjectId parent, ObjectId made);
    // Many at once: each body they were in is split once, not once per
    // piece (a breach takes dozens). Returns how many were taken.
    size_t takeChunks(ObjectId object, const std::vector<uint32_t>& chunks);
    // The editor's move of one piece (G943): every bond between `chunks` and the rest of the object breaks, so they are
    // a body (or bodies) of their own, held by the world only where one of them is an anchor; nothing is taken out and
    // nothing is pushed. Returns the bonds broken.
    size_t detach(ObjectId object, const std::vector<uint32_t>& chunks);

    // True when the object is breakable here.
    bool has(ObjectId object) const { return m_objects.count(object) != 0; }
    // The physics world.
    RigidWorld& world() { return m_world; }
    // The physics world (read only).
    const RigidWorld& world() const { return m_world; }
    // The pieces of an object, or null.
    const RigidFracture* fracture(ObjectId object) const;
    // Object space -> world for one piece (where to draw it).
    glm::mat4 chunkTransform(ObjectId object, uint32_t chunk) const;
    // False once the debris budget took the piece away.
    bool chunkPresent(ObjectId object, uint32_t chunk) const;
    // True while the piece stands held by the world: in a static body joined to an anchor (not a loose piece lying
    // still, which is kinematic but not held).
    bool chunkHeld(ObjectId object, uint32_t chunk) const;
    // A body that light bumps don't damage (a piece someone carries: KD 2026-11-30, a held plank bumping the hut at
    // 0.5 m/s took 12 N·s, over the hut's 1 N·s, and split out of the hands). Contacts on it, or by it on another
    // breakable, below `minImpulse` N·s break nothing. 0 takes the guard off; it goes with the body.
    void guardBody(BodyId body, float minImpulse);
    // A body nothing breaks while it is on (a piece in someone's hands: KD 2026-12-03, switching grips fast broke a held
    // piece; Kees: "invulnerable while held, breakable again the moment you let go"). Its own contacts damage nothing of
    // it; what it bumps still follows guardBody. Off again with false; it goes with the body.
    void protectBody(BodyId body, bool on);
    // True while protectBody is on for `body`.
    bool isProtected(BodyId body) const { return m_protected.count(body) != 0; }
    // True when any of its bodies is awake (moving, or able to). None awake and the same version: no piece of it can
    // have moved since (fixed bodies never move, asleep ones only once woken).
    bool anyAwake(ObjectId object) const;
    // How many bodies an object is in now (1 until it breaks; 0 for an unknown object).
    size_t bodyCount(ObjectId object) const;
    // Puts every piece of it (and of the crumbs made from it) to sleep now, where it lies: a wreck set up by a
    // simulated blow stays as it settled until something touches it, and the weight solver leaves it as it is
    // until a bond breaks again (it was put to sleep weakened). Returns how many bodies it stopped. A piece put to sleep
    // so has its wakes with nothing under it (supportedSleep) counted again from 0: once the game stops putting it to
    // sleep, one left in the air is woken at once.
    size_t sleep(ObjectId object);
    // Bending steel (Options::bendGive): how many places are bent and holding now, how many gave, and the most any
    // one place is bent (degrees).
    struct Bends {
        size_t holding = 0, gave = 0;
        float most = 0.0f;
    };
    // The bends of one object now (all zero for an unknown object).
    Bends bends(ObjectId object) const;
    // The body a piece is in now (RigidWorld::kNoBody once removed).
    BodyId bodyOf(ObjectId object, uint32_t chunk) const;
    // Changes whenever the object splits or loses pieces.
    uint64_t version(ObjectId object) const;
    // Every body of it asleep (nothing to redraw).
    bool asleep(ObjectId object) const;
    // G487: how many bodies of it, and of the crumbs made from it, are awake (moving, or not settled yet); 0 = all of it at
    // rest, so a wrecked house may go back to its static stand-in.
    size_t awakeBodies(ObjectId object) const;
    // The object a body belongs to (0 = none of ours).
    ObjectId ownerOf(BodyId body) const;

    // --- net::BreakableLink (NetModule; handles are ObjectIds)
    // A hash of how the object is cut (its pieces and their bonds), never
    // 0 for an object: equal on two machines only for the same cut.
    uint32_t breakableSeed(uint32_t object) const override;
    size_t brokenBorderCount(uint32_t object) const override; // broken bonds
    std::vector<std::pair<uint32_t, uint32_t>> brokenBorders(uint32_t object) const override; // (a, b) of each broken bond, a < b
    // A follower takes no damage from hits, blasts or strikes (a strike
    // still pushes it): it only breaks in applyBrokenBorders().
    void setBreakableFollower(uint32_t object, bool follow) override;
    // True when the piece follows its parent.
    bool follower(ObjectId object) const;
    // A parked object is out of the world for now (an editor delete, or Move into Scene's original while the scene's
    // copy stands in for it): nothing breaks it, it is not stressed, settled or hung, as for a follower, and it is not
    // pushed. Without this a blast or the weight solver broke the original while it was out, and an undo put it back
    // in pieces (G1014: 15 more bodies after Move into Scene and its undo in a running editor).
    void setParked(ObjectId object, bool parked);
    bool parked(ObjectId object) const; // true while setParked(object, true) holds
    // Breaks those bonds and splits every body that came apart, its parts
    // moving as they moved. Pairs that aren't bonds are skipped.
    size_t applyBrokenBorders(uint32_t object, const std::vector<std::pair<uint32_t, uint32_t>>& borders) override;
    // A structure's part comes off whole (Kreative Destruction: the last nail out frees the plank): every bond between
    // the pieces of part `part` (its index in the parts makeStructure was given) and the other parts breaks, its own
    // pieces stay bonded to each other, it is no longer held by the world, and its bodies get `push` (m/s). Returns
    // the bodies it is now (none for an unknown object or part).
    std::vector<BodyId> releasePart(ObjectId object, uint32_t part, const glm::vec3& push = glm::vec3(0.0f));
    // Joints (khy/JointLibrary.h): ties between two parts of a structure, a type from jointTypes() each. A joint adds
    // its strength to the bond between the parts it ties: a point joint (nail, screw) its N spread over the bond it
    // sits at, a surface joint (plaster, glue) its Pa over every bond the parts share. When that bond is overloaded the
    // joints on it let go first (reason "overload") and the bond only gives if it is still over what is left, so a
    // board held by three nails drops when they pull out, not before. A part that is only StructurePart::touching its
    // neighbours holds by joints alone. A joint also lets go when a bond it sits on breaks some other way (reason
    // "broken": a blast, releasePart). The types are data: see jointTypes().
    using JointId = uint64_t;
    // What addJoint takes: the type, the two parts, where a point joint sits and how many.
    struct JointDesc {
        std::string type = "nail";              // a name in jointTypes()
        uint32_t partA = 0, partB = 0;          // the parts it ties (indices into the parts makeStructure was given)
        glm::vec3 point{0.0f};                  // world: where a point joint sits (the nearest bond between the parts); a surface joint ignores it
        float count = 1.0f;                     // how many of the type (a row of nails: 6; fractions scale the strength)
    };
    // What a joint is now: its type, parts, strength and whether it is a surface joint.
    struct JointInfo {
        JointId id = 0;
        ObjectId object = 0;
        std::string type;
        uint32_t partA = 0, partB = 0;
        glm::vec3 point{0.0f};                  // world: a point joint's, on the contact face under the point given (G822); a surface joint's, as given
        float count = 1.0f;
        float pull = 0.0f, shear = 0.0f;        // N it adds against pulling / sliding (a surface joint: Pa x the face it covers)
        bool surface = false;
    };
    // The joint types (the seven standard ones, plus what a game loads); edit them any time: a type's new strength
    // applies to the joints already made from it at the next jointTypesChanged().
    JointLibrary& jointTypes() { return *m_jointTypesUsed; }
    // The joint types this object set uses (the standard ones plus loaded rows).
    const JointLibrary& jointTypes() const { return *m_jointTypesUsed; }
    // Use `library` (owned by the caller, outliving this) instead of the built-in one: the game's list, which the editor
    // edits before any structure exists. nullptr: the built-in one again.
    void useJointTypes(JointLibrary* library) { m_jointTypesUsed = library ? library : &m_jointTypes; }
    // Ties parts partA and partB of `object`. 0 when there is no such structure, type or parts, or they share no bond.
    JointId addJoint(ObjectId object, const JointDesc& desc);
    // Why addJoint(object, desc) would make no joint, in words a game author or an editor user can act on ("a and b are
    // the same part", "parts 4 and 3 share no face that still holds ..."); empty when it would make one. breakable.joint
    // and the editor's Add a joint both say this.
    std::string whyNoJoint(ObjectId object, const JointDesc& desc) const;
    // Lets it go with `reason`; false when it is not there.
    bool removeJoint(JointId id, const std::string& reason = "removed");
    // The undo motion of its type ("pull", "twist", "pry", "cut") lets it go; another motion does nothing. False
    // when it is not there or the motion is the wrong one (`force` lets any motion do it: a game's own rule).
    bool unjoint(JointId id, const std::string& motion, bool force = false);
    // Fills `out` with the joint called `id`; false when there is none.
    bool joint(JointId id, JointInfo& out) const;
    // The joints still holding on `object` (only those on `part` when given), oldest first.
    std::vector<JointInfo> joints(ObjectId object, uint32_t part = UINT32_MAX) const;
    // Where a joint sits now: the middle of the bond it ties (a surface joint: the middle of the faces it covers) in world
    // space, which follows the piece as it moves, and the face's normal (from the first part towards the second). False
    // when the joint is gone or both its pieces are.
    struct JointAnchor {
        glm::vec3 position{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        float area = 0.0f; // m^2 of the face it covers (a point joint: the bond it sits on)
        // position: a point joint, where it was driven (carried with its piece); a surface joint, the middle of its face.
    };
    // Fills `out` with where joint `id` sits now (following its piece); false when it is gone.
    bool jointAnchor(JointId id, JointAnchor& out) const;
    // After editing jointTypes(): recompute every bond's joint strength from the types as they are now.
    void jointTypesChanged();
    // Called for each joint that lets go: by overload, by its undo motion, because its bond broke. Not for removeJoint
    // with reason "quiet". Runs after the step (or the call) that did it, never inside the solver.
    std::function<void(const JointInfo&, const std::string& reason)> onJointLetGo;

    // A breakable as it lies now, to bake a wreck into a file and rebuild it later (G331, khy/BreakableBake.h): its
    // pieces with every cut since it was made, each bond's health, the bodies its pieces are in and where they are,
    // which are held by the world, and the joints still holding. Not kept: bent steel's hinges (Options::bendGive)
    // and the shift of pieces in a crack (crackHit), which a baked wreck does not have.
    struct Snapshot {
        RigidFracture fracture;
        Options options;
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; // as placed
        glm::vec3 placedAt{0.0f};                    // where add() put it (load moves everything by pos - placedAt)
        float strengthScale = 1.0f;
        uint32_t roots = 0, rootBonds = 0;
        std::vector<uint32_t> rootOf;
        uint32_t fractureSeed = 1;
        // One per body: its pieces, where it is (object space -> world) and whether the world holds it.
        struct Body {
            std::vector<uint32_t> chunks;
            glm::vec3 position{0.0f};
            glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
            bool fixed = false;
            // G450: a part as built (Piece::asBuilt), not debris: a saved wreck's standing shed keeps its roof under the cap.
            bool asBuilt = false;
        };
        std::vector<Body> bodies;
        // The joints still holding (JointInfo::id and object are not kept) and the root bonds each adds strength to.
        std::vector<JointInfo> joints;
        std::vector<std::vector<uint32_t>> jointBonds;
    };
    // The object as it lies now. False for an unknown object. keepJointIds: its joints keep their ids (JointInfo::id),
    // for a restore() in its own place (the editor taking a piece edit back, G943); a file never keeps them.
    bool snapshot(ObjectId object, Snapshot& out, bool keepJointIds = false) const;
    // Makes an object from a snapshot, every body where it was plus `offset`, all of them asleep (the weight solver
    // leaves it as it lies until a bond breaks: sleep()). `from`: the object it was crumbled from (crumbs), 0 none.
    // 0 when the snapshot does not hold together (a body names a piece it does not have) or the world is full; `why` says.
    // `as`: made again in that object's place (it is removed first), keeping its id and its joints' kept ids, so whoever
    // holds them (a script, the editor's selection) still has it (G943: a deleted or moved piece put back).
    ObjectId restore(const Snapshot& snapshot, const glm::vec3& offset, ObjectId from = 0, std::string* why = nullptr, ObjectId as = 0);
    // The object it was crumbled from (ScriptBreakables::crumble), 0: none or unknown.
    ObjectId madeFrom(ObjectId object) const;

    // The part (index into the parts given) a body's piece nearest `point` came from; UINT32_MAX when it isn't a
    // structure's piece.
    uint32_t partOfBody(ObjectId object, BodyId body, const glm::vec3& point) const;
    // Whether `body` is one of the object's pieces held up (a static body joined to an anchor, as standing() counts).
    bool bodyHeld(ObjectId object, BodyId body) const;

    // blast() with a push, a charge within blastContact m of a piece (stuck on, or lying against it):
    // what it throws goes out of the object away from it, in a cone: as if from blastCone m behind the
    // charge (a piece 1 m to the side of it leaves at about 22 degrees). 0 = straight out round the charge.
    float blastContact = 0.6f; // m
    float blastCone = 2.5f;    // m
    // A blast with a direction (Blast::dir, a hammer's last hit) breaks every bond within this share
    // of its radius: the middle of the hit goes out as a hole. 0 = only as its impulse breaks them.
    float burstCore = 1.0f;
    // A charge with a push against an object (within blastContact m of a piece, a C4 stuck on a wall)
    // breaks every bond within this share of its radius and throws all of that at its full push, so the
    // middle bursts out as pieces instead of a puncture of the few its impulse broke (PC batch 34: at most
    // 5 flew). 0 = only as its impulse breaks them, slower the further out.
    float chargeCore = 0.6f;
    // ... and of that core this share goes back out of the charge's own face (toward whoever set it), the rest
    // out the far face, all of it lifted by chargeLift (up, per unit out) so it flies further: pieces everywhere.
    float chargeBack = 0.4f;
    // A charge counts as against an object when one of its pieces is within this share of the charge's radius
    // (a C4, radius 2.4 m: 1.56 m; a grenade, 1.4 m: 0.91 m): a C4 that landed on the ground by a wall still
    // bursts it, its core round the wall's nearest piece, shrinking to half at the edge of the reach.
    // Blast::reach sets it per charge in metres. Never less than blastContact.
    float chargeReach = 0.65f;
    // A charge against an object breaks bonds only within chargeRim x its radius round its core (at least the core),
    // plus how far it stands off the object (up to blastContact), not its whole blast radius; 0: the whole radius
    // (before 2026-11-25). Its push still reaches the whole radius.
    float chargeRim = 0.6f;
    // A charge with a push against an object first cuts the pieces of its core to about this size (m), as a
    // sledge's crack does, whether the object has real fracture on or not: a C4 on a CB wall (pieces 0.45 m)
    // threw about ten big slabs, now a spray of rubble (cloud film 2026-11-26). 0: it throws the pieces it has.
    float chargeCut = 0.15f;
    float chargeLift = 0.35f;
    // ... and keeps what it throws going its way for this long (s), so the neighbours it leaves can't
    // hold it by friction where it stood. 0 = only the push.
    float burstHold = 0.2f;
    // ... and for this long (s) what it throws can't hit the rest of its own object as a blow: a piece that
    // stays rubbing the rim of its hole after the push ends broke 80 bonds and freed half a panel (PC b39).
    float burstQuiet = 1.5f;
    // A part let go whole (releasePart: a plank whose last nail is out, a layer peeled off) leaves touching what it
    // was bonded to, face to face. For this long (s) its rubbing on the rest of its own object is no blow either
    // way: counted as hits, a brick leaf pushed out at 1.5 m/s broke the bonds of the studs and boards behind it
    // in the same step, and their joints let go with it (G275, KD house_layers 5d4b9a34d). Short, so a part let go
    // to fall (a caved roof) still hits what it lands on: 0.25 s is 0.37 m at 1.5 m/s, 0.3 m of free fall.
    // 0 = they are blows.
    float releaseQuiet = 0.25f;
    // ... and it stays quiet past that while it still rubs its object (touched in the last 0.1 s), up to this long (s):
    // a peeled brick leaf's brick over a window slid along the lintel and dropped off it 0.43 s after it was let go, and
    // that rub broke the lintel's screws and brackets (G275, 9f0c6592f).
    float releaseQuietMax = 1.0f;
    // ... and, up to releaseQuietMax, while it is still within this many metres of where it was let go (G275,
    // 1b71ea8cb: the rub above is seen only when a contact is added, never while it persists (JoltWorld reports added
    // contacts only), so a brick sliding down the lintel went unseen after its first 0.1 s; at 0.43 s it dropped off
    // and its blow broke 22 joints of the studs and lintel and 12 of the boards). A part let go to fall (a caved roof)
    // has dropped 0.6 m 0.35 s after it was let go and hits what it lands on.
    float releaseQuietReach = 0.6f;
    size_t maxDebris = 600;           // single pieces across all objects
    // G1029 (KD phone P41, Kees's alpha: a wreck's roof slab vanished between two frames during a sledge hit and its skylight
    // panes stayed in the air): the caps (maxDebris, maxBodiesPerObject) took the oldest resting piece whatever its size, and a
    // baked wreck starts near the phone's 250 with every piece as old as the bake. Now they never take a piece whose longest
    // side is at least this many metres (it stays, over the cap if it must), and of the rest they take resting before moving,
    // out of view (setTrimView) before in view, then small before big (by halvings of volume), then old before new. 0: any
    // size may go. KHY_TRIM_BY_SIZE=0 = the oldest resting piece, as before (A/B).
    float debrisKeepSize = 1.0f;
    // G1029: where the player looks from, for the caps (out of view goes first): eye, unit view direction, cosine of the
    // half angle that counts as in view. Set every frame by the game (ScriptModule, from the camera shown); unset, no piece is
    // in view.
    void setTrimView(const glm::vec3& eye, const glm::vec3& forward, float cosHalfAngle) {
        m_trimEye = eye;
        m_trimForward = forward;
        m_trimCos = cosHalfAngle;
        m_trimViewSet = true;
    }
    size_t keptForSize() const { return m_keptForSize; } // G1029: times a cap passed over a piece too big to take
    // G542: loose pieces move as their material's rubble says (MaterialInfo::rubble*: concrete grips, barely bounces and
    // stops tumbling). -1: KHY_RUBBLE_FEEL (on unless it is 0); 0: every piece the breakable's own friction and bounce,
    // spin loss automatic (as before G542); 1: on. Tests of other things that were measured on the old feel set 0.
    int rubbleFeel = -1;
    // Bodies one object may have at once (task 218-12, Kees 2026-11-16: "max 300-500 pieces per
    // breakable parent"). Past it single pieces go (dust) in debrisKeepSize's order (G1029): resting, out of
    // view, small, old first; never one debrisKeepSize long. Whole held parts are never removed. 0 = no cap.
    size_t maxBodiesPerObject = 500;
    // Each loose piece on its own: slower than restSpeed (m/s, and turning
    // slower than 1 rad/s) for restAfter seconds, it goes still: it stops
    // being simulated (kinematic, at rest) and lies where it is, something
    // to land on, until a hit near it (strike, blast, thaw) makes it a
    // moving piece again. Settling (Options::settleAfter) waits for the
    // whole heap, and Jolt only sleeps a pile that is still as a whole;
    // under a jackhammer the pile under the chisel never is, and every bit
    // lying in the holes touching it stayed awake with it: on soucouyant's
    // 132b run hundreds, in the cloud about 170 of 200 (task 132c). A
    // still piece wakes nothing and nothing wakes it. 0 = off (the default).
    float restAfter = 0.0f;
    float restSpeed = 0.1f;
    // Still pieces (restAfter) within `radius` of a point move again: what a
    // blow lands next to. strike() and blast() do it themselves. Returns how many.
    size_t thaw(const glm::vec3& worldPoint, float radius);
    size_t stillPieces() const; // bodies made still by restAfter, now
    // Loose pieces below this height (world y, m) have fallen out of the
    // world (through a thin floor, off the edge): removed, so they don't
    // fall, awake, for ever. Off by default.
    float removeBelow = -std::numeric_limits<float>::infinity();
    size_t removedBelow() const { return m_removedBelow; } // how many so far
    size_t restsLastStep() const { return m_restsLastStep; } // pieces made still by restAfter last step
    // Loose single pieces (not anchored) now.
    size_t debrisCount() const { return m_debris; }
    size_t solidifiedPieces() const { return m_solidified; } // rubble made solid at rest (Options::solidAfter), so far
    // Bodies that split last step.
    size_t splitsLastStep() const { return m_splitsLastStep; }

    // --- Weight and supports (Options::structural)
    // Held by the world (an anchor piece, or still joined to one): fixed.
    bool anchored(ObjectId object, uint32_t chunk) const;
    // How close each piece's worst bond is to giving under weight (load
    // over limit; >= 1 gives), for a stress view; empty when not structural.
    std::vector<float> chunkStress(ObjectId object) const;
    // The solver (its bonds are the fracture's, same order), null when not structural.
    const StressSolver* stress(ObjectId object) const;
    // The weight solvers' work in one step, all objects together: bond-iterations (a solve of 64 iterations on a
    // house of 3 800 bonds is 243 200). A solve that needs more carries on next step, the objects taking turns, so a
    // blast's re-check is spread over more frames instead of a few long ones (CB 2026-11-26: four houses' solves were
    // 17-25 ms a frame in the cloud, about 45 frames for a house after a blast). Always at least one iteration per
    // pending object. 0 = no limit. Fewer: shorter frames, but a weakened wall gives later. 80 000 (was 160 000): in
    // CB's c4throw (cloud) the breakables steps over 6 ms went 14 -> 2, the slowest 13.8 -> 8.9 ms, the same bonds
    // breaking up to 10 steps later.
    size_t stressWorkPerStep = 80000;
    // Changes the weight limits of a structural object (a game's knob,
    // a fire weakening a beam): x its own limits. Rechecked next step.
    void setStrengthScale(ObjectId object, float scale);
    // Options::minHitSpeed of an object made already (a game's live knob); 0 = every reported touch counts.
    void setMinHitSpeed(ObjectId object, float metresPerSecond);
    float minHitSpeed(ObjectId object) const; // its Options::minHitSpeed now (m/s)
    size_t stressBreaksLastStep() const { return m_stressBreaks; } // bonds that gave under weight
    // When the rubble is put to sleep, loose bodies that are not ours but lie on it (a plank, a barrel) and are as
    // slow sleep with it; left awake they creep on the spot and wake the whole heap again on the next step.
    bool settleWhatLiesOnIt = true;
    size_t neighboursSlept() const { return m_neighboursSlept; } // such bodies put to sleep so far
    // G298 (KD, Kees 2026-12-03: "small pieces stay hanging in the air"): settling counted anything within 2 cm of a
    // piece as its support, so a crumb that came loose beside a wall (or beside another falling crumb) was put to
    // sleep where it was, in the air, and a sleeper whose support went without waking it (carried off, trimmed)
    // stayed up too. On: a piece sleeps only with something under it (a body whose top is below its middle, or a
    // ray down from its middle or near its corners), and each step a few sleeping loose pieces are checked again;
    // one with nothing under it is woken and falls (at most 3 times a piece, so one wedged between two walls does
    // not wake for ever). Off (the default): as before. Lua breakable.supportedSleep.
    bool supportedSleep = false;
    size_t hangingWoken() const { return m_hangingWoken; } // sleeping pieces woken with nothing under them, so far
    // Sleeping loose pieces with nothing under them now (every piece checked: for logs and tests, not each frame).
    size_t hangingNow() const;
    size_t settles() const { return m_settles; } // times the rubble was put to sleep (Options::settleAfter)
    size_t forcedSettles() const { return m_forcedSettles; } // of those, by Options::settleMax (still rocking)
    bool calming() const { return m_calming > 0.0f; } // Options::settleCalm is taking the rocking out of the rubble
    float rubbleSpeed() const { return m_settleSpeedNow; } // m/s, the awake loose pieces' mass-weighted speed
    double stressMsLastStep() const { return m_stressMs; }          // time the solver took
    // The stress solver's iterations last step.
    int stressIterationsLastStep() const { return m_stressIterations; }
    // When a weight solve is done: no supported piece left moving faster than this share of g at any bond (StressSolver::solve's
    // tolerance). 0.03% of g: in CB's C4 run the node-form solve (StressSolver::nodeSpace) breaks exactly the bonds an exact
    // (0.01%) solve does, the house and the whole outer-wall cascade, with 17 steps over 6 ms (the bond form at 1%: 312).
    // Looser stops sooner but moves when the breaks land, and a cascade follows them; smaller is more exact and slower.
    float stressTolerance = 3e-4f;
    // G1019 (KD, Kees 2026-12-21: "I saw some columns explode, but I didn't see the house collapse"): a joint gave under
    // weight only once a solve had settled to stressTolerance, and every break starts a new solve, so a house that loses
    // its ground floor came down one or two joints at a time, a few seconds apart (KD house: first weight break 4 s after
    // the blast, about 20 steps between breaks after that). Two things let it come down in time:
    // - An unsettled solve breaks what is clearly over: once no supported piece moves faster than stressEarlyResidual
    //   x g, a bond carrying more than stressEarlyMargin x its limit gives at once (the same worst-first, at most
    //   Options::maxStressBreaks, joints first). Bonds just over their limit still wait for the settled solve.
    //   stressEarlyMargin 0 = only settled solves break (before G1019).
    float stressEarlyMargin = 1.5f;
    // The settling an early break needs, as a share of g (0.02: 66 times stressTolerance).
    float stressEarlyResidual = 0.02f;
    // - While a structure is coming down (a bond of it broke in the last stressBurstSeconds, by a blast, a hit or its
    //   weight) the weight solves get this many times stressWorkPerStep and Options::stressIterations a step; quiet
    //   houses cost what they did. 1 = as before G1019. KHY_WEIGHT_FAST=0 turns both off (A/B).
    float stressBurst = 2.0f;
    // Seconds after a structure's last break that its solve keeps the burst.
    float stressBurstSeconds = 1.5f;
    // The longest one burst lasts, seconds from the break that started it: a damaged house that keeps losing a joint
    // now and then (it sags, it does not fall) goes back to stressWorkPerStep (cloud model: +74% solve time over 10 s)
    // until it has been still for stressBurstSeconds.
    float stressBurstLongest = 5.0f;
    // Weight breaks so far that an unsettled solve made (stressEarlyMargin), all objects.
    size_t earlyStressBreaks() const { return m_earlyStressBreaks; }
    // G697: steady pushes count, not only hits and the structure's own weight. A body at least this heavy (kg) resting on
    // or leaning on a fixed piece of a structural object pushes on it as long as it touches, with what Jolt holds it up
    // with (RigidWorld::contactLoads: a vehicle's wheel impulses, any other body's contact impulses), carried by the
    // weight solve like the piece's own weight: an 8 t roller drum standing on a wooden floor, a truck leaning on a wall.
    // A bond gives when weight + push beats it. 0: off (as before). Set before add(): the pieces made then are watched.
    // KHY_CONTACT_LOADS=0 turns it off too (the before for A/B runs).
    float sustainedLoadMass = 100.0f;
    // s for a piece's push to reach what the world reports now (a bounce that comes and goes in a frame does little).
    float sustainedLoadEase = 0.15f;
    // N: pushes that changed less than this since the last weight solve start none of their own.
    float sustainedLoadStep = 500.0f;
    // Pieces (weight-solve nodes) under a steady push after the last step, and the largest push (N).
    size_t sustainedLoadsLastStep() const { return m_loadsNow; }
    // The largest steady push on one piece after the last step (N).
    float sustainedLoadMostLastStep() const { return m_loadMost; }

private:
    // One body of an object: its chunks, when it was made, and its rest state.
    struct Piece {
        BodyId body = RigidWorld::kNoBody;
        std::vector<uint32_t> chunks;
        double born = 0.0;
        bool fixed = false; // static: joined to an anchor
        float slow = 0.0f;  // s it has been slower than restSpeed (restAfter)
        bool still = false; // made still (kinematic) by restAfter
        bool rubble = false; // on the debris layer now (Options::singlesAreDebris), until solidAfter
        float lain = 0.0f;   // s it has lain still as rubble (Options::solidAfter)
        uint8_t hangWakes = 0; // times woken with nothing under it (supportedSleep)
        double hangWokeAt = 0.0; // m_time it was last woken so (after 3, it waits 10 s before the count starts again)
        // G450: a part that was its own body when the object was made (a shed's roof sheet, a box): part of what was built,
        // so never counted in maxDebris nor trimmed by it. Pieces a break made are debris.
        bool asBuilt = false;
    };
    // G450: a single loose piece a break made, the kind maxDebris counts and trims.
    static bool countsAsDebris(const Piece& p) { return p.chunks.size() == 1 && !p.fixed && !p.asBuilt; }
    // A number no other object of any RigidBreakables has had (makeBody's hull keys).
    static uint64_t nextHullSerial();
    // One breakable: its fracture, options, bodies and the stress and landing state.
    struct Object {
        RigidFracture fracture;
        uint64_t hullSerial = nextHullSerial(); // its pieces' hulls' keys in the world (RigidWorld::BodyDesc::partKeys)
        Options options;
        std::vector<Piece> bodies;
        std::vector<int> bodyOfChunk; // index into bodies, -1 = gone
        float age = 0.0f;
        float radius = 0.1f;
        ObjectId from = 0; // made from a piece of this object (passOnBurst), 0: none
        uint64_t version = 1;
        bool follower = false;
        bool parked = false; // setParked
        bool frozen() const { return follower || parked; } // takes no damage here (a follower is still pushed)
        // Options::structural
        StressSolver stress;
        size_t stressBroken = 0;     // broken bonds the solver knows about
        bool stressDirty = true;     // bonds broke: prepare and solve again
        bool stressPending = false;  // a solve is under way
        double burstUntil = -1.0;    // G1019: its weight solve gets stressBurst until then (a bond broke)
        double burstFrom = -1e9;     // G1019: when that burst started (stressBurstLongest)
        double lastBreakAt = -1e9;   // G1019: when a bond of it last broke
        // sleep(): the broken-bond count it was put to sleep at. The weight solver leaves it as it lies until a bond
        // breaks again (a hit): a wreck frozen mid-settle would otherwise keep giving under its own weight (KD 2026-11-30:
        // 383 -> 393 pieces in the 3 s after the meteorite house was put to sleep).
        size_t stressHeldAt = SIZE_MAX;
        // G697: the steady pushes (by weight-solve node, object space) as the last weight solve started with them; the
        // pushes now are in stress.loads.
        std::vector<glm::vec3> loadsSolved;
        float strengthScale = 1.0f;
        // Options::landingCrush: each piece's velocity last step (y = NaN: not moving), by piece so a
        // body split by the very hit it lands with still knows how fast it came down.
        std::vector<glm::vec3> lastVelocity;
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; // as placed (structures: the fixed part never turns)
        // Real fracture: the weight solver keeps working on the pieces the
        // object came with (its roots); a piece cut from one carries for it.
        // Cutting adds no solver nodes, so the solve costs what it did.
        uint32_t roots = 0, rootBonds = 0;
        std::vector<uint32_t> rootOf;                    // per piece: the piece it was first cut from
        std::unordered_map<uint64_t, uint32_t> rootBond; // (root a, root b) -> solver bond
        uint32_t fractureSeed = 1;   // patterns: the same hits, the same cuts
        glm::vec3 placedAt{0.0f};    // the position add() was given (Snapshot::placedAt)
        // crackHit: the spots hit (object space), and per piece how it is moved in the crack (identity: not).
        struct CrackSpot {
            glm::vec3 point{0.0f}, dir{0.0f};
            int hits = 0;
            float depth = 0.0f; // m into the object
            float thick = 0.0f; // m: the object's thickness along dir there, from the first hit
        };
        std::vector<CrackSpot> cracks;
        std::vector<glm::mat4> crackMove;
        std::vector<uint8_t> cracked;
        // Bending steel (Options::bendGive): the hinges where it is bent (one per pair of bodies) with the bonds they
        // stand for, how far bonds were bent in hinges that are gone (their body split again: the new hinge carries
        // on from there), and the bonds that gave.
        struct Hinge {
            RigidWorld::JointId joint = 0;
            std::vector<uint32_t> bonds;
            float before = 0.0f, last = 0.0f; // degrees: bent before this hinge, and in it at the last step
            RigidWorld::BodyId a = RigidWorld::kNoBody, b = RigidWorld::kNoBody; // what it joins (kNoBody: a fixed piece)
        };
        std::vector<Hinge> hinges;
        std::unordered_map<uint32_t, float> bentBefore;
        // Joints (addJoint): each with the root bonds it adds strength to.
        struct Joint {
            JointInfo info;
            std::vector<uint32_t> bonds;
            // A point joint: where it was driven, in the frame of each of its bond's two pieces, so the marker rides along.
            bool placed = false;
            glm::vec3 localA{0.0f}, localB{0.0f};
            bool dead = false; // let go: kept in `joints` until compactJoints so the indexes below stay valid
        };
        std::vector<Joint> joints;
        // The joints at each root bond (indexes into `joints`) and by id, so a bond's joint strength, the overload and a
        // lookup never walk every joint of a town (70,000 joints at 50 houses). liveJoints counts the ones not dead.
        std::unordered_map<uint32_t, std::vector<uint32_t>> jointsAtBond;
        std::unordered_map<JointId, uint32_t> jointIndex;
        size_t liveJoints = 0;
        size_t jointsCheckedAt = SIZE_MAX; // brokenCount when stepStress last looked for joints whose bond broke
        std::vector<uint32_t> gaveBonds;
        size_t gave = 0;
        // Each piece's box in object space (lo, hi), worked out once: a piece's hull never changes, and finding the
        // piece a hit lands on looked at every corner of every piece of every house (CB soak: 3.4 ms a sledge hit).
        std::vector<std::pair<glm::vec3, glm::vec3>> chunkBox;
        // chunkBox[chunk], filled in for any pieces cut since.
        const std::pair<glm::vec3, glm::vec3>& boxOf(uint32_t chunk);
    };
    void settle(float dt); // Options::settleAfter: the rubble put to sleep once it has slowed
    // G697: the world's steady pushes on fixed pieces into the weight solvers' loads (sustainedLoadMass).
    void gatherLoads(float dt);
    // sustainedLoadMass > 0 and not KHY_CONTACT_LOADS=0.
    bool sustainedLoadsOn() const;
    void restPieces(float dt); // restAfter: slow loose pieces made still one by one
    void removeFallen();       // removeBelow
    void solidifyRubble(float dt); // Options::solidAfter: rubble at rest becomes solid
    bool supported(const Object& o, const Piece& p) const; // supportedSleep: something under the piece
    void wakeHanging();            // supportedSleep: a few sleepers checked each step, the ones in the air woken
    void cutRoundCharges(ObjectId id, Object& o, const std::vector<Blast>& blasts); // chargeCut
    size_t fractureBody(ObjectId id, Object& o, size_t body, const glm::vec3& local, const glm::vec3& localDir, float impulse, float speed, float reach,
                        float contactRadius, float hitterYoung, float* crater = nullptr);
    // Cuts one chunk along an impact pattern into new chunks (their ids returned), adding the cut's dust.
    std::vector<uint32_t> cutChunk(Object& o, uint32_t chunk, const ImpactPattern& pattern, std::vector<glm::vec3>& dust);
    // Breaks pieces (of at least crushPieces chunks) that landed hard enough (Options::landingCrush).
    void crushOnLanding(ObjectId id, Object& o);
    // Whether a group of chunks holds an anchor (a structural object's fixed part).
    bool isFixed(const Object& o, const std::vector<uint32_t>& chunks) const;
    // Builds the object's stress graph: a node per original chunk, the bonds between them.
    JointLibrary m_jointTypes;
    JointLibrary* m_jointTypesUsed = &m_jointTypes;
    JointId m_nextJoint = 1;
    std::unordered_map<JointId, ObjectId> m_jointObject; // which object holds a joint (removeJoint, joint, unjoint)
    // Adds a joint to its object's per-bond joint index.
    static void indexJoint(Object& o, uint32_t index);
    // Drops the joints marked dead, keeping the index valid.
    static void compactJoints(Object& o);
    std::vector<std::pair<JointInfo, std::string>> m_jointEvents;
    // The strength joints add to root bond k of o (Pa), and what a bond holds without them.
    StressLimits jointExtra(const Object& o, uint32_t bond) const;
    // A bond's own stress limits, before its joints add to them.
    StressLimits baseLimits(const Object& o, uint32_t bond) const;
    // Works out a bond's limits again after its joints changed.
    void refreshBond(Object& o, uint32_t bond);
    // Lets go of a joint (it broke or was pulled), saying why in its event.
    void dropJoint(Object& o, size_t index, const std::string& reason);
    // Sends the joint events gathered this step to the listeners.
    void flushJointEvents();
    // Builds an object's stress graph for its pieces at that rotation.
    void buildStress(Object& o, const glm::quat& rotation);
    // Updates the stress graph after breaks and cuts, solves it, and breaks the bonds overloaded.
    size_t stepStress(ObjectId id, Object& o, size_t work); // the bond-iterations it used
    // These pieces' hulls built now where not yet known, on worker threads when there are many (G468): the bodies made
    // next take them by key.
    void prepareHulls(const Object& o, const std::vector<uint32_t>& chunks);
    BodyId makeBody(const Object& o, const std::vector<uint32_t>& chunks, const glm::vec3& position, const glm::quat& rotation,
                    const glm::vec3& velocity, const glm::vec3& spin, bool fixed);
    static float s_pieceGravity; // setPieceGravity
    static void addBreak(Break b); // collectBreaks
    // Rebuilds which body each chunk is in.
    void reindex(Object& o);
    bool m_forceCut = false; // crackHit cuts even with Options::fracture off
    void burst(Object& o, const std::vector<uint32_t>& chunks); // burst materials let go all at once
    void hangLaminated(Object& o, size_t firstNew); // laminated pieces stay joined where they broke
    void bendHinges(Object& o, size_t firstNew, const glm::vec3& push); // bent steel stays joined where it bent
    void checkHinges(Object& o); // a hinge bent past Options::bendGive gives
    // Splits a body into its connected groups of chunks, each moving as its part of the body did; false when it is still one piece.
    bool split(ObjectId id, Object& o, size_t body, const glm::vec3& hitWorld, const glm::vec3& kick, float hitSpeed);
    // Keeps objects and the scene under their piece limits: the oldest single pieces (resting first) go.
    void trimDebris();
    // G1029: how the caps rank a loose piece: a smaller key goes first; keep = never (too big).
    struct TrimKey {
        bool keep = false;
        bool moving = false;
        bool inView = false;
        int sizeClass = 0;
        double born = 0.0;
        // Whether this piece goes before `o`: resting, out of view, smaller class, older.
        bool before(const TrimKey& o) const;
    };
    // A loose piece's TrimKey: its size from its chunks' hulls, in view from setTrimView.
    TrimKey trimKey(const Object& o, const Piece& p) const;
    void findDebrisHits(); // hitSpeed: fast pieces meeting characters
    RigidWorld& m_world;
    std::map<ObjectId, Object> m_objects;
    ObjectId m_stressTurn = 0; // the weight solve starts after this object next step (stressWorkPerStep)
    std::unordered_map<BodyId, ObjectId> m_owner;
    std::unordered_map<BodyId, float> m_guarded; // guardBody: the least impulse that damages, per body
    std::unordered_set<BodyId> m_protected;      // protectBody: bodies nothing breaks
    ObjectId m_next = 1;
    double m_time = 0.0;
    size_t m_earlyStressBreaks = 0; // G1019
    // G1029: the caps' view (setTrimView) and how often a piece was kept for its size.
    bool m_trimViewSet = false;
    glm::vec3 m_trimEye{0.0f};
    glm::vec3 m_trimForward{0.0f, 0.0f, -1.0f};
    float m_trimCos = 1.0f;
    size_t m_keptForSize = 0;
    double m_burstUntil = -1.0;     // G1019: the latest Object::burstUntil (the step's work gets stressBurst until then)
    size_t m_hangingWoken = 0, m_hangCursor = 0, m_hangUnlogged = 0; // supportedSleep
    double m_hangLogAt = -1.0;
    size_t m_solidified = 0;
    size_t m_debris = 0, m_splitsLastStep = 0, m_stressBreaks = 0, m_settles = 0;
    float m_settled = 0.0f, m_settleSpeedNow = 0.0f; // s the rubble has been slow; its speed now (settle)
    float m_sinceBreak = 0.0f, m_calming = 0.0f, m_down = 0.0f, m_sinceSettle = 1e6f; // s since anything broke; s calmed; s since the heap came down (settle)
    size_t m_forcedSettles = 0, m_restsLastStep = 0, m_removedBelow = 0;
    size_t m_neighboursSlept = 0;
    size_t m_fractures = 0, m_fracturePieces = 0;
    struct Bursting { // a piece of a directed burst, kept going (burstHold), no blow to its own object (burstQuiet)
        BodyId body;
        glm::vec3 dir;
        float speed, left;
        float quiet = 0.0f;
        bool whole = false; // a part let go whole (releasePart): its own hits on its object are no blows either
        double touched = 0.0; // a whole part: when it last rubbed its own object (m_time)
        glm::vec3 from{ 0.0f }; // a whole part: where it was when it was let go (releaseQuietReach)
    };
    std::vector<Bursting> m_bursting;
    std::vector<DebrisHit> m_debrisHits;
    std::unordered_map<uint64_t, double> m_hitAt; // (body << 32 | character) -> when it last hit
    double m_fractureMs = 0.0;
    std::vector<glm::vec3> m_dust;
    float m_dustVolume = 0.0f;
    double m_stressMs = 0.0;
    size_t m_loadsNow = 0;  // sustainedLoadsLastStep
    float m_loadMost = 0.0f; // sustainedLoadMostLastStep
    double m_loadLogAt = 0.0; // KHY_BLAST_LOG: m_time of the last steady-loads line
    int m_stressIterations = 0;
};

} // namespace khy
