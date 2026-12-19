#pragma once
// Credit: original (written here for task 180; no outside source). The physics: khy/Felling.h.
// Trees that can be felled in a game (task 180 step 1): khy/Felling.h's notch and hinge, with the tree's own model
// cut into a stump and a top drawn in its place, and the top falling in the physics world on a hinge that tears.
//
//   khy::FellingWorld felling(world, models);
//   const auto tree = felling.add(treeInstance, "scripts/forest.lua");
//   felling.chop(tree, hitPoint, swingDirection, 60.0f);   // world space; joules
//   every fixed step: felling.update(dt);
//
// The tree's own collider (if its game gave it one) is the game's: take it away when the tree falls (onFall).
// Lua: felling.* (khy/ScriptFelling.h).
#include "khy/Felling.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy {

class ModelModule;

// The trees a game can fell: each one's notch, its cut model drawn in its place and its top falling on a hinge.
class FellingWorld {
public:
    using TreeId = uint32_t; // 0 = none
    // A tree on the way down, or down.
    struct Tree {
        TreeId id = 0;
        std::string owner;               // what added it (a script's file): release() takes its trees away
        uint32_t instance = 0;           // the tree's own copy (ModelModule::InstanceId), hidden once it is cut
        uint32_t model = 0;              // and its model
        glm::mat4 frame{ 1.0f };         // where it stands (no scale: the scale is in `scaled`)
        ModelData scaled;                // its model at its size
        TreeFelling felling;
        uint32_t stumpModel = 0, topModel = 0;       // the cut pieces' models (ModelModule::ModelId)
        uint32_t stumpInstance = 0, topInstance = 0; // and their copies
        RigidWorld::BodyId stumpBody = RigidWorld::kNoBody, topBody = RigidWorld::kNoBody;
        RigidWorld::JointId hinge = 0;   // the hinge it tips on, until it tears
        FellingCut cut;                  // the last cut (its pieces' volumes and classes)
        bool fallen = false;             // it has started to fall
        glm::vec3 upright{ 0.0f, 1.0f, 0.0f }; // its up when it stood (world)
        float tipped = 0.0f;             // degrees the top has tipped from upright
        int version = 0;                 // how many times its top was cut (the models' keys)
        // Step 2: once it is down, its top as pieces: logs (bucked by chops) and the branches that snapped off on landing.
        struct Piece {
            uint32_t model = 0, instance = 0;               // its model (ModelModule::ModelId) and copy
            RigidWorld::BodyId body = RigidWorld::kNoBody;
            bool log = false;                               // a piece of the trunk; else a branch
            float from = 0.0f, to = 0.0f;                   // a log: the trunk's heights it holds (m above the base)
            LogKerf kerf;                                   // a log: the cut across it so far
            std::string pieceClass;                         // its class (wood.pieces.json)
            float volume = 0.0f;                            // m^3 of wood
            float age = 0.0f;                               // s since it was made
            bool fades = false;                             // the last class (debris): fades after FellingWood::debrisFade
        };
        std::vector<Piece> pieces;
        BranchSplit split;                     // the top's crown taken apart (when it starts to fall)
        std::vector<glm::vec3> branchWas;      // each branch's middle (world) at the last update
        std::vector<float> branchSpeed;        // and its speed then (m/s; -1 not yet known)
        bool landed = false;                   // its top is down and in pieces (logs can be bucked)
        int pieceVersion = 0;                  // pieces made (their models' keys)
        Tree(TreeId treeId, const Trunk& trunk, const FellingWood& wood) : id(treeId), felling(trunk, wood) {}
    };

    FellingWorld(RigidWorld& world, ModelModule& models);
    ~FellingWorld();
    FellingWorld(const FellingWorld&) = delete;
    FellingWorld& operator=(const FellingWorld&) = delete;

    // The wood (wood.pieces.json): how it cuts and holds, and its classes of piece. Set it before adding trees.
    WoodPieces pieces = defaultWoodPieces();
    // Called once a tree has started to fall (from the next update()), with its stump's and top's classes ("log"...).
    std::function<void(TreeId, const Tree&)> onFall;
    // Called once its top is down (from update()): its pieces, the branches that snapped off with it.
    std::function<void(TreeId, const Tree&)> onLand;

    // Makes a placed model a tree that can be felled; 0 when it is not a model.
    TreeId add(uint32_t instance, const std::string& owner);
    // A chop at `point` by a blade moving along `blade` with `energy` J (world space). Cuts its notch (the cut model
    // is drawn in its place from the first chop on) and starts its fall when the hinge left can't hold it. On a tree
    // that is down, a chop on one of its logs cuts across it, and through, bucks it into two (step 2).
    ChopResult chop(TreeId tree, const glm::vec3& point, const glm::vec3& blade, float energy);
    // The tree (null for an unknown id).
    const Tree* tree(TreeId id) const;
    // The tree an instance is (its own copy, or one of its pieces); 0 when none.
    TreeId treeOf(uint32_t instance) const;
    // Every fixed step: the falling tops drawn where their bodies are; a hinge tipped past its tear angle lets go; a
    // top whose crown stops hard lands: the branches that stopped hardest snap off; debris fades.
    void update(float dt);
    // Takes away `owner`'s trees (their pieces, bodies and hinges); their own copies are shown again.
    void release(const std::string& owner);
    void clear(); // every tree
    size_t size() const { return m_trees.size(); } // trees it holds

private:
    void drawCut(Tree& t);   // the cut model in place of the tree (its top made again)
    void startFall(Tree& t); // stump and top bodies, the hinge
    void drop(Tree& t);      // its pieces, bodies and hinge gone; its own copy shown
    void land(Tree& t, const std::vector<uint8_t>& snapped); // the top in pieces: a log and the snapped branches
    void buck(Tree& t, size_t piece, float at);              // a log cut through at `at` m above the base
    // A piece of the top drawn and in the physics where `at` puts its model space, moving so.
    void addPiece(Tree& t, ModelData&& model, const glm::mat4& at, float mass, const glm::vec3& velocity, const glm::vec3& spin, Tree::Piece piece);
    void removePiece(Tree::Piece& p); // its body and copy gone, its model unloaded once no frame draws it
    std::vector<TreeId> m_lands;    // trees whose tops landed since the last update (onLand goes out from there)

    RigidWorld& m_world;
    ModelModule& m_models;
    std::vector<Tree> m_trees;
    std::vector<TreeId> m_falls;    // trees that started to fall since the last update (onFall goes out from there)
    std::vector<uint32_t> m_unload; // cut pieces' models still drawn in frames in flight: freed once they can be
    TreeId m_next = 1;
};

} // namespace khy
