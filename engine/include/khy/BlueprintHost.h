#pragma once

// A module that keeps buildings whose inside walls the editor can edit (task 158-9b): the crowd town's houses and
// flats are made in a demo's own module, not in a Lua script, so the editor reaches them through this seam. The
// editor finds the module by looking through Application::modules() for one that is a BlueprintHost (so the engine
// knows no demo). The host owns where edits are kept and how the world is made again.
//
//   class MyTown : public khy::Module, public khy::BlueprintHost { ... };

#include "khy/Blueprint.h"
#include "khy/WalkReach.h"

#include <glm/glm.hpp>

#include <cmath>
#include <string>
#include <vector>

namespace khy {

// One building as the editor sees it: its plan as the generator made it, where the plan stands in the world,
// and the hand edits kept for it.
struct BlueprintBuilding {
    int id = 0;               // the host's own number for it (stable for the same seed)
    std::string name;         // "Building 12"
    glm::vec3 origin{ 0.0f }; // world position of the plan's cell (0, 0) corner
    float yaw = 0.0f;         // degrees about the vertical axis through that corner: the plan frame's turn
    blueprint::Document doc;  // as generated: the hand edits are not in it
    blueprint::Edits edits;   // the hand edits kept for this building
    std::string file;         // where the edits are kept (for the panel to show)
};

// A point of a building's document space (x, z, centred on its grid as Document::cellPos) in the world, and back. The
// plan's frame has cell (0, 0)'s corner at `origin`, turned by `yaw` about it, the way the town draws a building
// (glm::rotate(translate(origin), yaw, up)).
inline glm::vec2 blueprintDocToWorld(const BlueprintBuilding& b, glm::vec2 p) {
    const glm::vec2 local = p + glm::vec2(float(b.doc.width), float(b.doc.height)) * b.doc.cell * 0.5f;
    const float r = glm::radians(b.yaw), c = std::cos(r), s = std::sin(r);
    return { b.origin.x + local.x * c + local.y * s, b.origin.z - local.x * s + local.y * c };
}
// The same turned back: a world point (x, z) as the building's document space.
inline glm::vec2 blueprintWorldToDoc(const BlueprintBuilding& b, glm::vec2 w) {
    const float r = glm::radians(b.yaw), c = std::cos(r), s = std::sin(r);
    const glm::vec2 d = w - glm::vec2(b.origin.x, b.origin.z);
    const glm::vec2 local(d.x * c - d.y * s, d.x * s + d.y * c); // turned into the building's frame
    return local - glm::vec2(float(b.doc.width), float(b.doc.height)) * b.doc.cell * 0.5f;
}

// Task 156m: one storey of a building as its walk check sees it (khy/WalkReach.h): the plan and its targets (rooms, the
// places each piece is used from) in the host's own frame, x and z on the floor, and that frame in the world (x, the
// floor's height, z -> world), for the editor's walk grid over the plans and over the models in the scene.
struct BlueprintWalk {
    walkreach::Plan plan;
    std::vector<walkreach::Target> targets;
    glm::mat4 toWorld{ 1.0f };
};

// What a module implements to let the editor edit its buildings' inside walls (all four are called on the main thread).
class BlueprintHost {
public:
    virtual ~BlueprintHost() = default;
    // What the host's world is called in the editor: "Crowd town".
    virtual std::string blueprintTitle() const = 0;
    // Every building with a plan, empty while the world is still being made.
    virtual std::vector<BlueprintBuilding> blueprintBuildings() const = 0;
    // Keeps these hand edits for one building (an empty set removes its file). False (and why) when it cannot.
    virtual bool setBlueprintEdits(int id, const blueprint::Edits& edits, std::string* why = nullptr) = 0;
    // Makes the world again, with the kept edits laid over the plans. False (and why) when it cannot.
    virtual bool rebuildBlueprintWorld(std::string* why = nullptr) = 0;
    // The walk check of one storey of a building, as the host lays its rooms and furniture out. False when the host has
    // none for it (the default: a host without a walk check).
    virtual bool blueprintWalk(int id, int storey, BlueprintWalk& out) const {
        (void)id, (void)storey, (void)out;
        return false;
    }
};

} // namespace khy
