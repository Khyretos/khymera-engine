#pragma once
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

    // Makes a placed model a tree that can be felled; 0 when it is not a model.
    TreeId add(uint32_t instance, const std::string& owner);
    // A chop at `point` by a blade moving along `blade` with `energy` J (world space). Cuts its notch (the cut model
    // is drawn in its place from the first chop on) and starts its fall when the hinge left can't hold it.
    ChopResult chop(TreeId tree, const glm::vec3& point, const glm::vec3& blade, float energy);
    // The tree (null for an unknown id).
    const Tree* tree(TreeId id) const;
    // The tree an instance is (its own copy, or one of its pieces); 0 when none.
    TreeId treeOf(uint32_t instance) const;
    // Every fixed step: the falling tops drawn where their bodies are; a hinge tipped past its tear angle lets go.
    void update(float dt);
    // Takes away `owner`'s trees (their pieces, bodies and hinges); their own copies are shown again.
    void release(const std::string& owner);
    void clear(); // every tree
    size_t size() const { return m_trees.size(); } // trees it holds

private:
    void drawCut(Tree& t);   // the cut model in place of the tree (its top made again)
    void startFall(Tree& t); // stump and top bodies, the hinge
    void drop(Tree& t);      // its pieces, bodies and hinge gone; its own copy shown

    RigidWorld& m_world;
    ModelModule& m_models;
    std::vector<Tree> m_trees;
    std::vector<TreeId> m_falls;    // trees that started to fall since the last update (onFall goes out from there)
    std::vector<uint32_t> m_unload; // cut pieces' models still drawn in frames in flight: freed once they can be
    TreeId m_next = 1;
};

} // namespace khy
