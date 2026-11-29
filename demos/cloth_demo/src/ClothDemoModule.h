#pragma once

#include "kke/Cloth.h"
#include "kke/Garment.h"
#include "kke/HairRenderer.h"
#include "kke/Module.h"
#include "kke/RigidWorld.h"
#include "kke/SphereImpostors.h"
#include "kke/TaskPool.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kke {
class OrbitCameraModule;
}

namespace kke_cloth {

// Cloth and hair (kke/Cloth.h, kke/Hair.h, docs/CLOTH.md, docs/HAIR.md),
// seven scenes (1-7, Tab, or KKE_CLOTH_SCENE=fabrics|bed|nets|cape|stress|hair|tailor):
//  - Fabrics: silk, cotton, denim, wool, leather and satin, each dropped
//    on a little table and hanging as a banner in gusty wind.
//  - Bed: a wool blanket, a silk sheet and a denim throw dropped on a bed:
//    cloth on cloth, folding on itself, never through itself.
//  - Nets: a hammock catching balls and a net stopping shots.
//  - Cape: a runner with a cape (skinned back-stops keep it off the body)
//    running through a curtain.
//  - Stress: N sheets over balls (KKE_CLOTH_COUNT, KKE_CLOTH_RES) to
//    measure what cloth costs.
//  - Hair: a hairdresser's catalog on heads turning and nodding in the
//    wind, a page at a time (KKE_HAIR_SHOW=types34|styles|types12|classic):
//    every Andre Walker type 1A to 4C, and hairstyles (afro, puff, high-top
//    fade, twist-out, bantu knots); KKE_HAIR_GUIDES and KKE_HAIR_PER_GUIDE
//    set the cost, KKE_HAIR_STYLES=4c,afro picks the heads.
//  - Tailor: a T-shirt made from its pattern (kke/Garment.h) on a
//    mannequin: the flat front and back sewn shut before your eyes, then
//    worn, the arms going down and up. Room, sleeve, length, neckline and
//    fabric are knobs; "Sew again" makes it anew.
// KKE_CLOTH_PROTECTION=full|basic|off, KKE_CLOTH_TOUR=1 (cycles the scenes;
// on by itself under KKE_BENCHMARK), KKE_CLOTH_WIND=<m/s>.
class ClothDemoModule : public kke::Module {
public:
    const char* name() const override { return "ClothDemo"; }
    bool drawsOnGlTier() const override { return true; } // cloth meshes through DynamicMeshRenderer; no hair strands there (compute)
    void init(kke::Application& app) override;
    void fixedUpdate(const kke::FixedUpdateContext& ctx) override;
    void update(const kke::UpdateContext& ctx) override;
    void onCompute(const kke::ComputeContext& ctx) override;
    void render(const kke::RenderContext& ctx) override;
    void renderShadow(const kke::ShadowRenderContext& ctx) override;

    enum class Scene : uint8_t { Fabrics, Bed, Nets, Cape, Stress, Hair, Tailor };

private:
    struct Piece {
        kke::RigidWorld::ClothId id = 0;
        kke::Fabric fabric;
        kke::ClothMesh mesh;
        std::string label;
        std::unique_ptr<kke::DynamicMeshRenderer> mesh3d;
        std::vector<glm::vec3> pos, nrm;
        std::vector<kke::Vertex> verts;
        std::vector<uint32_t> idx; // both sides for nets' threads
        kke::ClothDrawMesh smoothed;               // drawSmooth() scratch, its own so cloths smooth in parallel
        std::vector<glm::vec3> drawPos, drawNrm;   // a garment's drawn corners, scratch
        bool upload = false;                       // verts (and smoothed.indices or idx) ready to upload
        std::vector<glm::vec3> builtPos;           // the positions its drawn mesh was last built from,
        int builtSmooth = 0;                       // and at which smoothness (0: not yet)
        std::vector<uint32_t> border;              // kke::clothBorder of smoothed.indices (drawn with thickness), and the index count it is for
        size_t borderOf = 0;
    };
    struct Solid {
        std::unique_ptr<kke::DynamicMeshRenderer> mesh;
        float roughness = 0.7f;
    };
    struct Ball {
        kke::RigidWorld::BodyId body;
        float radius;
        glm::vec3 color;
        float age = 0.0f;
    };
    struct Runner {
        std::vector<kke::RigidWorld::BodyId> proxies; // cloth-only capsules: torso, 2 legs, 2 arms
        float angle = 0.0f, phase = 0.0f, speed = 3.0f, radius = 3.0f;
        glm::mat4 torso{1.0f};
        std::unique_ptr<kke::DynamicMeshRenderer> body;
    };

    struct Head {
        kke::RigidWorld::BodyId collider{};  // the head, a sphere only cloth and hair feel
        kke::RigidWorld::HairId hair = 0;
        glm::vec3 neck{0.0f};                // it turns about here
        glm::mat4 bind{1.0f}, now{1.0f};
        float phase = 0.0f;
        std::string label;
        std::vector<glm::vec3> guides;
        std::unique_ptr<kke::HairRenderer> drawn;
        std::unique_ptr<kke::DynamicMeshRenderer> mesh; // bind pose; drawn with now * inverse(bind)
    };

    void drawSmooth(Piece& p, const std::vector<glm::vec3>& pos, const std::vector<glm::vec3>& nrm, const std::vector<glm::vec2>& uvs, const std::vector<uint32_t>& idx,
                    bool shell) const;
    void buildSurface(Piece& p) const;
    void logCost(float dt);
    // KKE_CLOTH_CHECKSUM=N: every N steps, a hash of every cloth and hair
    // vertex's position bits in the log. Two builds that log the same
    // hashes from the same seed simulate the same, bit for bit (a speed-up
    // that must not change the look, PF3).
    void logChecksum();
    int m_checksumEvery = 0, m_checksumSteps = 0;
    void setScene(Scene s);
    void clear();
    Piece& addCloth(const kke::ClothDesc& desc, const std::string& label);
    void addSolidBox(const glm::vec3& centre, const glm::vec3& half, const glm::vec3& color, float roughness = 0.7f, bool collide = true);
    void addSolidSphere(const glm::vec3& centre, float radius, const glm::vec3& color, float roughness = 0.5f);
    void dropBall(const glm::vec3& at, const glm::vec3& velocity, float radius, const glm::vec3& color);
    void buildFabrics();
    void buildBed();
    void buildNets();
    void buildCape();
    void buildStress();
    void buildHair();
    void applyHairLodEnv(); // KKE_HAIR_LOD and its settings
    void buildTailor();
    void stepTailor(float dt);
    void finishSewing();
    void stepHeads(float dt);
    void redrop();
    void stepRunner(float dt);
    void updateMeshes(const glm::vec3& cameraPos);
    void applyProtection();
    void defineInput();
    void buildPanel();

    kke::Application* m_app = nullptr;
    kke::OrbitCameraModule* m_camera = nullptr;
    std::unique_ptr<kke::RigidWorld> m_world;
    std::shared_ptr<kke::ClothGpu> m_gpu; // null: the CPU searches
    std::unique_ptr<kke::SphereImpostorRenderer> m_spheres;
    std::unique_ptr<kke::DynamicMeshRenderer> m_floor;
    std::vector<std::unique_ptr<Piece>> m_cloth;
    std::vector<Solid> m_solids;
    std::vector<Ball> m_balls;
    std::unique_ptr<Runner> m_runner;
    std::vector<std::unique_ptr<Head>> m_heads;
    int m_hairGuides = 160, m_hairsPerGuide = 0; // 0 = as many as the style draws
    float m_costLogSeconds = 0.0f; // the Cost numbers go to the log every 5 s
    int m_hairShow = 0;                          // the catalog's page (kHairPages)
    float m_headMotion = 1.0f;
    bool m_hairLodOn = false;                    // KKE_HAIR_LOD=1: far heads simulate less
    bool m_hairLodCamera = false;                // the viewer is the camera, not a point left of the row
    float m_hairLodX = -1.0f;                    // that point's x, set when the heads are made
    float m_hairMotion = 1.0f;                   // RigidWorld::setHairMotion: 1 natural .. 0 solid
    float m_hairDetail = 1.0f;                   // HairRenderer::setDetail: the share of hairs drawn
    float m_hairVolume = 0.0f, m_hairCohesion = 0.0f; // RigidWorld::setHairVolume (0 = off, as the styles ship)
    bool m_clothFocus = true;                    // RigidWorld::setClothSubstepFocus
    int m_clothSubsteps = 6;                     // RigidWorld::setClothSubsteps
    int m_clothRestSubsteps = 0;                 // RigidWorld::setClothRestSubsteps (0: off)
    int m_clothSmooth = 2;                       // drawn: each triangle as n x n (kke::clothSmooth; 1 = as simulated, KKE_CLOTH_SMOOTH)
    bool m_clothShell = true;                    // sheets drawn with their thickness (kke::clothShell; KKE_CLOTH_SHELL=0: as a surface)
    std::unique_ptr<kke::TaskPool> m_pool;
    std::vector<Piece*> m_surfaces;              // this frame's sheets and garments, updateMeshes() scratch       // smooths the cloths' drawn meshes in parallel
    float m_costLogTimer = 0.0f;                 // the Cost lines to the console every few seconds
    void applyHairSettings();
    double m_hairUploadMs = 0.0;
    // The tailor: the pattern's knobs, the sewing under way, the mannequin.
    kke::GarmentStyle m_style;
    int m_fabricIndex = -1; // clothFabricNames(); -1: cotton
    float m_sewSeconds = 1.2f;  // SewOptions::seconds (the shoulders; twice that for all)
    bool m_armsDown = true;     // once it's on, the arms go down (and up again when off)
    float m_armAngle = 0.0f;    // 0 straight out .. 1.15 rad down
    kke::GarmentBuild m_garment;
    kke::GarmentSewing m_sewing;
    std::vector<kke::RigidWorld::BodyId> m_mannequin; // torso, left arm, right arm, head
    std::unique_ptr<kke::DynamicMeshRenderer> m_mannequinMesh;
    std::string m_tailorNote;
    Scene m_scene = Scene::Fabrics;
    kke::ClothProtection m_protection = kke::ClothProtection::Full;

    float m_time = 0.0f, m_sceneTime = 0.0f, m_ballTimer = 0.0f;
    float m_tourTime = 0.0f; // since the scene was built (the tour's clock; m_sceneTime restarts on a drop)
    float m_windSpeed = 4.0f, m_windYaw = 0.35f;
    bool m_gusts = true, m_tour = false, m_rain = true;
    int m_stressCount = 16, m_stressRes = 24;
    float m_pillowFill = 300.0f; // Pa, the bed's pillows (ClothDesc::fill)
    uint32_t m_rng = 0x2545f491u;
    std::vector<kke::SphereImpostorRenderer::Sphere> m_sphereScratch;
    int m_sceneIndex = 0, m_protectionIndex = 2; // the panel's choices
    float m_windDegrees = 20.0f;
    // Measured, smoothed: whole physics step, the protection pass, the mesh rebuild.
    double m_stepMs = 0.0, m_protectMs = 0.0, m_meshMs = 0.0;
    double m_frameMs = 0.0; // smoothed frame time (the Cost panel)
    float m_pixelAngle = 0.001f; // radians per pixel (thread width)
};

} // namespace kke_cloth
