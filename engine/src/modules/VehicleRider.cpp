// Credit: see khy/VehicleRider.h.
#include "khy/VehicleRider.h"

#include "khy/InputMap.h"
#include "khy/ModelAsset.h"
#include "khy/RiderPose.h"
#include "khy/modules/ScriptModule.h"

#include <algorithm>

namespace khy {

// What the seated copy is posed with each frame, shared with its pose modifier.
struct VehicleRider::Seated {
    std::unique_ptr<RiderRig> rig;
    const ModelData* data = nullptr; // the body the rig reads (rebuilt on it when the seat's clip changes)
    VehicleRiderPoints points;
    float time = 0.0f;
};

bool VehicleRider::start(ScriptModule& scripts, ModelModule& models, int vehicle, ModelModule::InstanceId body, std::string* why) {
    VehicleRiderPoints points;
    if (!scripts.vehicleRiderPoints(vehicle, points)) {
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
    m_rider = models.spawn(model, points.seat);
    models.copyLook(body, m_rider); // the player's colours on the seat too (CB team colours, 2026-11-28 cloud: an orange rider)
    models.setSeeThrough(m_rider, false);
    models.setFeetAboveFloor(m_rider, false); // sitting: the clip's own feet
    m_seated = std::make_shared<Seated>();
    m_seated->rig = std::make_unique<RiderRig>(*data, points.clip, points.standing);
    m_seated->data = data;
    m_seated->points = points;
    models.setPoseModifier(m_rider, [state = m_seated](std::vector<glm::mat4>& bones, float dt) {
        state->time += dt;
        std::vector<glm::mat4> posed = state->rig->bones(state->points, state->time);
        if (bones.size() == posed.size()) bones = std::move(posed);
    });
    glm::vec3 feet;
    update(scripts, models, feet);
    return true;
}

bool VehicleRider::update(ScriptModule& scripts, ModelModule& models, glm::vec3& feet) {
    VehicleRiderPoints points;
    if (!m_vehicle || !m_seated || !scripts.vehicleRiderPoints(m_vehicle, points)) return false;
    m_seated->points = points;
    // The seat's clip changed (picked in the Animation Studio, interactions.json reloaded): sit in the new one.
    if (m_seated->data && (points.clip != m_seated->rig->clipName() || points.standing != m_seated->rig->standing()))
        m_seated->rig = std::make_unique<RiderRig>(*m_seated->data, points.clip, points.standing);
    const glm::mat4 place = m_seated->rig->place(points);
    models.setTransform(m_rider, place);
    m_lastSeat = glm::vec3(points.seat[3]);
    m_right = -glm::normalize(glm::vec3(points.seat[0]));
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
    m_seated.reset();
    return m_lastSeat + m_right * 1.2f - glm::vec3(0.0f, 0.5f, 0.0f);
}

} // namespace khy
