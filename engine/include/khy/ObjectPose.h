#pragma once
// A thing's parts posed by an object animation (G157 A/B, khy/Interactions.h ObjectAnim): the Animations screen's
// preview and interact.play turn each marked part about its pivot and the whole thing about the animation's pivot,
// by moving the model's own vertices (ModelModule::setDeformedVertices in model space), so any model with its parts
// as separate meshes animates without bones. "Suggest parts" reads the mesh names for the usual moving pieces.
#include "khy/Interactions.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy::interact {

// One mesh part's box in model space (static meshes: their vertices are already there). False for no vertices.
bool partBounds(const ModelMesh& mesh, glm::vec3& lo, glm::vec3& hi);
// A part by its name: every static mesh called that (a file splits one object by material into several meshes of the
// same name: a wheel's tyre and rim), their boxes together. False when none has vertices.
bool partBounds(const ModelData& model, const std::string& name, glm::vec3& lo, glm::vec3& hi);
// The model's part names, each once, in the order the meshes first have them.
std::vector<std::string> partNames(const ModelData& model);

// What the mesh names suggest, one Part per mesh: a wheel, tyre or tire turns by itself about its thinnest axis
// through its middle (physical); a door, gate, lid, hatch, lever, pedal or kickstand swings (animated) about the edge
// a hinge usually is on, and so does a small handle (under 0.5 m: a door's, a crank's; a wheelbarrow's long handles stay
// fixed); the rest stays fixed. Offered on a button, never applied by itself.
std::vector<Part> suggestParts(const ModelData& model);

// The whole thing's move for `key`: turned (pitch, yaw, roll) about `pivot`, then moved; model space. A body on the
// thing (its slots, a rider) follows this, so a bike leaning onto its stand leans its rider too.
glm::mat4 wholeOf(const ObjectKey& key, const glm::vec3& pivot);

// Where mesh part `mesh` is moved to by `key` (its turn and slide about its pivot, then the whole thing's), model space;
// the whole thing's move alone for a part without a mark (a shape on it then rides with the thing).
glm::mat4 partOf(const Entry& entry, const ObjectKey& key, const glm::vec3& pivot, const std::string& mesh);

// Adds the running motors to `key` at `seconds` since they started: a spinning part turns rate x 360 degrees a second
// about its axis (on top of the key's own turn), a stroking part slides travel metres along its axis and back rate
// times a second (smooth, starting at rest). `running`: the parts (mesh names or ids) whose motor is on.
void addMotors(const Entry& entry, const std::vector<std::string>& running, float seconds, ObjectKey& key);

// The model's vertices in its own space with `key` applied: each part the entry marks (not Fixed) turned by the key's
// degrees about its pivot and axis, then everything turned about `pivot` (pitch, yaw, roll) and moved. Positions and
// normals one vector per mesh, in ModelData::meshes order. Skinned meshes are left as they are. False if the model has
// no static mesh to move.
bool poseObject(const ModelData& model, const Entry& entry, const ObjectKey& key, const glm::vec3& pivot,
                std::vector<std::vector<glm::vec3>>& positions, std::vector<std::vector<glm::vec3>>& normals);

} // namespace khy::interact
