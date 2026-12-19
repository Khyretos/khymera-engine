#pragma once
// Credit: original (written here for G331; no outside source: the file keeps the engine's own breakable state).
// BreakableBake: a baked wreck, breakables kept in a file as they lie and rebuilt from it (G331, Kees's KD house:
// the meteorite's aftermath was simulated at every start; now the editor's "Bake wreck" or Lua breakable.save
// writes it once and breakable.load puts it back, asleep, piece for piece).
//
// The file is JSON (levels/<name>.json by default): a list of breakables, each with its pieces and every cut made
// since (RigidFracture, hulls and faces as base64 floats), each bond's health, the bodies its pieces are in and where
// they are, which the world holds, the joints still holding and how it is drawn (colours, model pictures).
#include "khy/RigidBreakables.h"
#include "khy/ScriptBreakables.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// One breakable in a baked file: its physics as it lies (RigidBreakables::Snapshot) and how ScriptBreakables draws it.
struct BakedBreakable {
    RigidBreakables::Snapshot rigid;
    int from = -1;            // crumbs: the index in the file of the breakable it was crumbled from (-1: none)
    std::string material;     // breakable.box's look name ("" for a structure)
    glm::vec3 color{1.0f};
    bool glass = false;
    bool crumbs = false;
    uint32_t layers = 1u;
    std::vector<glm::vec3> chunkColors;          // a structure's colour per piece
    std::vector<float> chunkChar;                // how burnt each piece is (breakable.char), empty: none
    std::shared_ptr<const BreakableLook> model;  // what it is drawn as / its pieces wear (null: plain)
    glm::vec3 modelScale{1.0f};
    std::vector<uint8_t> partModelled;
};

// The current version of the file (bumped when the layout changes; older files still read).
constexpr int kBakedBreakablesVersion = 1;

// The file's text. `name` is written into it (what the editor shows).
std::string bakedBreakablesJson(const std::vector<BakedBreakable>& items, const std::string& name = {});
// Reads the file's text; false with `why` when it isn't one.
bool readBakedBreakables(const std::string& text, std::vector<BakedBreakable>& out, std::string* why = nullptr);

// Bytes <-> base64 (RFC 4648, with padding): how the file keeps its long lists of numbers small.
std::string bakeBase64(const void* data, size_t size);
bool bakeUnbase64(const std::string& text, std::vector<uint8_t>& out); // false when it is not whole base64

// Writes the breakables `ids` (and their crumbs: ScriptBreakables::bake) as they lie into `file`, its folder made if
// need be. How many breakables were written; 0 with `why` when none could be.
size_t saveWreckFile(const ScriptBreakables& breakables, const std::vector<uint32_t>& ids, const std::string& file, std::string* why = nullptr);
// Puts the wreck in `file` back for `source` (ScriptBreakables::unbake), asleep; with `pos` its first breakable goes
// there and the rest keep their places round it. The new ids in the file's order (empty with `why` when none came).
std::vector<uint32_t> loadWreckFile(ScriptBreakables& breakables, const std::string& file, const glm::vec3* pos, const std::string& source,
                                    std::string* why = nullptr);
// Where a name or path given to breakable.save / breakable.load lands: a bare name is <folder>/levels/<name>.json,
// a relative path is under `folder`, an absolute one stays as it is.
std::string wreckFilePath(const std::string& folder, const std::string& name);

class ScriptVM;
// Lua's breakable.save(ids, file) and breakable.load(file, pos) (docs/api/lua/breakable.yaml).
void bindBreakableBake(ScriptVM& vm, ScriptBreakables& breakables);

} // namespace khy
