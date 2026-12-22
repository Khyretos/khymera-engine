// Credit: see khy/VehicleRider.h.
#include "khy/VehicleRider.h"

#include "khy/FirstPersonBody.h"
#include "khy/InputMap.h"
#include "khy/Interactions.h"
#include "khy/VehicleRig.h"
#include "khy/ModelAsset.h"
#include "khy/RiderPose.h"
#include "khy/modules/ScriptModule.h"

#include <utility>
#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

namespace khy {

// What the seated copy is posed with each frame, shared with its pose modifier.
struct VehicleRider::Seated {
    std::unique_ptr<RiderRig> rig;
    const ModelData* data = nullptr; // the body the rig reads (rebuilt on it when the seat's clip changes)
    VehicleRiderPoints points;
    float time = 0.0f;
    FirstPersonBody fp; // the cockpit view: the head folded away (setCockpit), so the eye is not inside it
    bool cockpit = false;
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
    m_seated->points = std::move(points);
    models.setPoseModifier(m_rider, [state = m_seated](std::vector<glm::mat4>& bones, float dt) {
        state->time += dt;
        std::vector<glm::mat4> posed = state->rig->bones(state->points, state->time);
        if (bones.size() == posed.size()) bones = std::move(posed);
    });
    // G748 (BUILD r5 on c53eef97d: one frame at the mount the rider stood on the seat in the T-pose): the copy is made
    // after this frame's pose update, so it was drawn once in its bind pose. Sit it now, before it is first drawn.
    models.reposeNow(m_rider);
    glm::vec3 feet;
    update(scripts, models, feet);
    return true;
}

bool VehicleRider::startRig(ScriptModule& scripts, ModelModule& models, ModelModule::InstanceId thing, ModelModule::InstanceId body,
                            std::string* why) {
    VehicleRiderPoints points;
    if (!thing || !models.instanceModel(thing) || !scripts.rigRiderPoints(thing, points)) {
        if (why) *why = "this thing has no vehicle rig (Animation Studio, Object tab, Vehicle)";
        return false;
    }
    const ModelModule::ModelId model = body ? models.instanceModel(body) : 0;
    const ModelData* data = model ? models.model(model) : nullptr;
    if (!data) {
        if (why) *why = "the player has no body to sit";
        return false;
    }
    if (m_rider) models.remove(m_rider);
    m_vehicle = 0;
    m_thing = thing;
    m_controls.clear();
    given.clear();
    m_rider = models.spawn(model, points.seat);
    models.copyLook(body, m_rider);
    models.setSeeThrough(m_rider, false);
    models.setFeetAboveFloor(m_rider, false);
    m_seated = std::make_shared<Seated>();
    m_seated->rig = std::make_unique<RiderRig>(*data, points.clip, points.standing);
    m_seated->data = data;
    m_seated->points = std::move(points);
    (void)m_seated->fp.attach(*data); // a body with no head bone just keeps its head
    models.setPoseModifier(m_rider, [state = m_seated](std::vector<glm::mat4>& bones, float dt) {
        state->time += dt;
        std::vector<glm::mat4> posed = state->rig->bones(state->points, state->time);
        if (bones.size() == posed.size()) bones = std::move(posed);
        if (state->fp.attached()) state->fp.modify(bones, state->cockpit);
    });
    models.reposeNow(m_rider); // (G748: seated from the first frame drawn, as start() above)
    glm::vec3 feet;
    update(scripts, models, feet);
    return true;
}

void VehicleRider::setCockpit(bool on) {
    if (m_seated) m_seated->cockpit = on;
}

void VehicleRider::driveRig(ScriptModule& scripts, ModelModule& models, const InputMap& input, float dt) {
    if (!m_thing || !drives) return;
    const interact::Entry* e = scripts.interactionsOf(m_thing);
    if (!e || e->vehicle.empty()) return;
    const interact::Vehicle& v = e->vehicle;
    // Every axis the rig reads: the drive's and each stick's and joint's.
    std::set<std::string> names;
    if (v.drive == interact::DriveKind::Tank) names.insert({ v.leftInput, v.rightInput });
    if (v.drive == interact::DriveKind::Car) names.insert({ v.throttleInput, v.steerInput });
    for (const interact::VehicleControl& c : v.controls) names.insert(c.input);
    for (const interact::VehicleJoint& j : v.joints) names.insert(j.input);
    const glm::vec2 move = input.axis2("move"), look = input.axis2("look");
    std::map<std::string, float> in;
    for (const std::string& name : names) {
        if (name.empty()) continue;
        float value = input.axis(name);
        if (value == 0.0f) {
            if (name == "left_x") value = move.x;
            else if (name == "left_y") value = move.y;
            else if (name == "right_x") value = look.x;
            else if (name == "right_y") value = look.y;
        }
        if (const auto it = given.find(name); it != given.end()) value = it->second;
        in[name] = std::clamp(value, -1.0f, 1.0f);
    }
    const vehicle::RigState* state = scripts.stepObjectRig(m_thing, in, dt);
    if (!state) return;
    m_controls = state->controls;
    for (const auto& [name, degrees] : state->joints) m_controls[name] = degrees;
    // The thing moves with its drive: forward along the way its entry says it points (interactions "forward": Synty's
    // excavator has its arm along +x), else its +z; turning about up (plus is right). KHY_OPTION_RIG_FORWARD=off: +z always.
    if (state->speed != 0.0f || state->turn != 0.0f) {
        static const bool useForward = [] {
            const char* o = std::getenv("KHY_OPTION_RIG_FORWARD");
            return !(o && (std::string(o) == "off" || std::string(o) == "0"));
        }();
        glm::vec3 ahead(0.0f, 0.0f, 1.0f);
        if (useForward && glm::length(glm::vec2(e->forward.x, e->forward.z)) > 1e-3f) ahead = glm::normalize(glm::vec3(e->forward.x, 0.0f, e->forward.z));
        glm::mat4 at = models.transform(m_thing);
        at = glm::translate(at, ahead * (state->speed * dt));
        at = glm::rotate(at, glm::radians(state->turn * dt), glm::vec3(0.0f, 1.0f, 0.0f)); // +z toward +x
        models.setTransform(m_thing, at);
    }
}

bool VehicleRider::rigCameras(ScriptModule& scripts, ModelModule& models, glm::vec3& eye, glm::vec3& look, glm::vec3& chase) const {
    if (!m_thing) return false;
    const interact::Entry* e = scripts.interactionsOf(m_thing);
    if (!e || e->vehicle.empty()) return false;
    const interact::Vehicle& v = e->vehicle;
    const glm::mat4 at = models.transform(m_thing) * scripts.objectWhole(m_thing);
    eye = glm::vec3(at * glm::vec4(v.cockpitEye, 1.0f));
    look = glm::mat3(at) * v.cockpitLook;
    look = glm::length(look) > 1e-5f ? glm::normalize(look) : glm::vec3(glm::mat3(at) * glm::vec3(0.0f, 0.0f, 1.0f));
    chase = glm::vec3(at * glm::vec4(v.chaseOffset, 1.0f));
    return true;
}

bool VehicleRider::update(ScriptModule& scripts, ModelModule& models, glm::vec3& feet) {
    VehicleRiderPoints points;
    if (!m_seated) return false;
    if (m_thing ? !models.instanceModel(m_thing) || !scripts.rigRiderPoints(m_thing, points)
                : !m_vehicle || !scripts.vehicleRiderPoints(m_vehicle, points))
        return false;
    m_seated->points = points;
    // The seat's clip changed (picked in the Animation Studio, interactions.json reloaded): sit in the new one.
    if (m_seated->data && (points.clip != m_seated->rig->clipName() || points.standing != m_seated->rig->standing()))
        m_seated->rig = std::make_unique<RiderRig>(*m_seated->data, points.clip, points.standing);
    const glm::mat4 place = m_seated->rig->place(points);
    models.setTransform(m_rider, place);
    m_lastSeat = glm::vec3(points.seat[3]);
    m_right = -glm::normalize(glm::vec3(points.seat[0]));
    const glm::vec3 ahead(points.seat[2].x, 0.0f, points.seat[2].z);
    if (glm::length(ahead) > 1e-4f) m_ahead = glm::normalize(ahead);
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
    m_thing = 0; // its sticks and arm stay where they were left (interact.rig(thing, nil) lets them go back)
    m_controls.clear();
    given.clear();
    m_seated.reset();
    return m_lastSeat + m_right * 1.2f - glm::vec3(0.0f, 0.5f, 0.0f);
}

} // namespace khy
