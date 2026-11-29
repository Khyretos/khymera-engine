#pragma once

#include "kke/Module.h"
#include "kke/modules/ModelModule.h"

#include <string>
#include <vector>

namespace kke_proof {

// The retargeting proof (task 46d-0): a grid, one row per clip pack (UAL2, Mixamo, Mesh2Motion), one column per body: the pack's
// own rig (the reference), the Vitruvian body and the Synty mannequin. Every cell plays the same clip, retargeted by kke::retargetBySlots,
// which maps both rigs to the humanoid slots by name and then by shape. A pack or body that is not on this machine is left out and the
// panel says so; each cell's bones paired are in the panel and the log.
//
// Where the files are: assets/animations (UAL2.fbx; a "mixamo" and a "mesh2motion" folder), assets/bodies (the Vitruvian body), assets/animations/synty
// (the mannequin). Environment: KKE_PROOF_UAL2, KKE_PROOF_MIXAMO, KKE_PROOF_M2M (a clip file each), KKE_PROOF_VITRUVIAN, KKE_PROOF_SYNTY (a body file
// each), KKE_PROOF_CLIP (part of a clip's name; else a walk, else the first).
class RetargetProofModule : public kke::Module {
public:
    const char* name() const override { return "RetargetProof"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;

private:
    // One figure: the instance, its clip as frames of local bone transforms for its own bones.
    struct Cell {
        kke::ModelModule::InstanceId instance = 0;
        std::vector<std::vector<glm::mat4>> frames;
        float sampleRate = 30.0f;
        std::string text; // what the panel says about it
    };
    struct Row {
        std::string pack;   // "UAL2"
        std::string clip;   // the clip's name
        std::string file;
        std::vector<Cell> cells; // per body column
    };

    void build();
    void buildPanel();

    kke::Application* m_app = nullptr;
    kke::ModelModule* m_models = nullptr;
    std::vector<std::string> m_bodyNames;
    std::vector<Row> m_rows;
    std::vector<std::string> m_missing; // packs and bodies not found
    float m_time = 0.0f;
    float m_speed = 1.0f;
};

} // namespace kke_proof
