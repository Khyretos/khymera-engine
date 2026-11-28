// Credit: see kke/VehicleRider.h.
#include "kke/VehicleRider.h"

#include "kke/AnimRig.h"
#include "kke/InputMap.h"
#include "kke/ModelAsset.h"
#include "kke/modules/ScriptModule.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

namespace kke {
namespace {

int clipNamed(const ModelData& m, const char* want) {
    for (size_t i = 0; i < m.animations.size(); ++i)
        if (m.animations[i].name.find(want) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// True when the body's rest pose faces -Z (its toes point back from its ankles): it is turned round to face the
// vehicle's front.
bool facesBackwards(const ModelData& m) {
    std::vector<glm::mat4> world(m.bones.size(), glm::mat4(1.0f));
    glm::vec3 toes(0.0f);
    bool found = false;
    for (size_t i = 0; i < m.bones.size(); ++i) {
        const int parent = m.bones[i].parent;
        world[i] = parent >= 0 ? world[size_t(parent)] * m.bones[i].localRest : m.bones[i].localRest;
        const std::string name = canonicalBoneName(m.bones[i].name);
        if (name == "ball_l" && parent >= 0) {
            toes = glm::vec3(world[i][3]) - glm::vec3(world[size_t(parent)][3]);
            found = true;
        }
    }
    return found && toes.z < 0.0f;
}

} // namespace

bool VehicleRider::start(ScriptModule& scripts, ModelModule& models, int vehicle, ModelModule::InstanceId body, std::string* why) {
    glm::mat4 seat(1.0f);
    if (!scripts.vehicleSeat(vehicle, seat)) {
        if (why) *why = "there is no vehicle " + std::to_string(vehicle);
        return false;
    }
    const ModelModule::ModelId model = body ? models.instanceModel(body) : 0;
    const ModelData* data = model ? models.model(model) : nullptr;
    if (!data) {
        if (why) *why = "the player has no body to sit";
        return false;
    }
    if (m_rider) models.remove(m_rider);
    m_vehicle = vehicle;
    m_rider = models.spawn(model, seat);
    models.setSeeThrough(m_rider, false);
    models.setFeetAboveFloor(m_rider, false); // sitting: the clip's own feet
    int clip = clipNamed(*data, "Driving_Loop");
    if (clip < 0) clip = clipNamed(*data, "Sitting_Idle_Loop");
    if (clip >= 0) models.playAnimation(m_rider, clip);
    m_haveHips = false;
    m_turn = facesBackwards(*data);
    return true;
}

bool VehicleRider::update(ScriptModule& scripts, ModelModule& models, glm::vec3& feet) {
    glm::mat4 seat(1.0f);
    if (!m_vehicle || !scripts.vehicleSeat(m_vehicle, seat)) return false;
    // The clip's hips, read once it has posed the copy (they sit still in a sitting clip).
    if (!m_haveHips) {
        const ModelData* data = models.model(models.instanceModel(m_rider));
        const std::vector<glm::mat4> bones = models.boneWorld(m_rider);
        if (data && !bones.empty()) {
            for (size_t i = 0; i < data->bones.size() && i < bones.size(); ++i)
                if (canonicalBoneName(data->bones[i].name) == "pelvis") {
                    m_hips = glm::vec3(bones[i][3]);
                    m_haveHips = true;
                    break;
                }
        }
    }
    // The hips a little over the seat's top (the pelvis joint is above what sits), the body facing the vehicle's front.
    const glm::mat4 turn = m_turn ? glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f)) : glm::mat4(1.0f);
    const glm::vec3 hips = glm::vec3(turn * glm::vec4(m_hips, 1.0f));
    const glm::mat4 place = seat * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.14f, 0.0f) - hips) * turn;
    models.setTransform(m_rider, place);
    m_lastSeat = glm::vec3(seat[3]);
    m_right = -glm::normalize(glm::vec3(seat[0]));
    feet = glm::vec3(place[3]);
    return true;
}

void VehicleRider::drive(ScriptModule& scripts, const InputMap& input) const {
    if (!m_vehicle || !drives) return;
    const glm::vec2 move = input.axis2("move");
    VehicleInput in;
    in.throttle = std::clamp(move.y, -1.0f, 1.0f);
    in.steer = std::clamp(move.x, -1.0f, 1.0f);
    in.handBrake = input.held("jump") ? 1.0f : 0.0f;
    scripts.driveVehicle(m_vehicle, in);
}

glm::vec3 VehicleRider::stop(ScriptModule& scripts, ModelModule& models) {
    if (m_vehicle && drives) scripts.driveVehicle(m_vehicle, VehicleInput{ 0.0f, 0.0f, 0.0f, 1.0f, 0 });
    if (m_rider) models.remove(m_rider);
    m_rider = 0;
    m_vehicle = 0;
    return m_lastSeat + m_right * 1.2f - glm::vec3(0.0f, 0.5f, 0.0f);
}

} // namespace kke
