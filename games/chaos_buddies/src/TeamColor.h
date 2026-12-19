#pragma once
// Team colours on a Chaos Buddies body (DECISIONS D15; the colours themselves are the engine's teams, data/teams.json,
// khy/modules/TeamsModule.h), the standard way: the body's own
// base colour per material (ModelModule::setMaterialColor, as Unity's MaterialPropertyBlock or Godot's
// surface override material), not a tint that multiplies the mannequin's orange (that read brown).
// The mannequin (UAL1_Standard.fbx) has two untextured materials: M_Main, the body, takes the team's
// colour; M_Joints a neutral grey. Another body without those names takes the colour on every material.
#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>

namespace chaos {

// A player's own colours from the lobby (G153): `main` on the body, `trim` on the joints. False when there is no body.
inline bool paintColours(khy::ModelModule& models, khy::ModelModule::InstanceId body, const glm::vec3& main, const glm::vec3& trim) {
    if (!body) return false;
    models.setTint(body, glm::vec3(1.0f));
    const auto model = models.instanceModel(body);
    const int mainIndex = models.materialIndex(model, "M_Main");
    if (mainIndex < 0) return models.setMaterialColor(body, -1, main);
    const int joints = models.materialIndex(model, "M_Joints");
    if (joints >= 0) models.setMaterialColor(body, joints, trim);
    return models.setMaterialColor(body, mainIndex, main);
}

} // namespace chaos
