#pragma once

#include "khy/Cloth.h"
#include "khy/DistanceMap.h"
#include "khy/Garment.h"
#include "khy/HairRenderer.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"
#include "khy/SphereImpostors.h"
#include "khy/TaskPool.h"
#include "khy/WorldSigns.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class OrbitCameraModule;
}

namespace khy_cloth {

// Cloth and hair (khy/Cloth.h, khy/Hair.h, docs/CLOTH.md, docs/HAIR.md),
// seven scenes (1-7, Tab, or KHY_CLOTH_SCENE=fabrics|bed|nets|cape|stress|hair|tailor):
//  - Fabrics: silk, cotton, denim, wool, leather and satin, each dropped
//    on a little table and hanging as a banner in gusty wind.
//  - Bed: a wool blanket, a silk sheet and a denim throw dropped on a bed:
//    cloth on cloth, folding on itself, never through itself.
//  - Nets: a hammock catching balls and a net stopping shots.
//  - Cape: a runner with a cape (skinned back-stops keep it off the body)
//    running through a curtain.
//  - Stress: N sheets over balls (KHY_CLOTH_COUNT, KHY_CLOTH_RES) to
//    measure what cloth costs.
//  - Hair: a hairdresser's catalog on heads turning and nodding in the
//    wind, a page at a time (KHY_HAIR_SHOW=types34|styles|types12|classic):
//    every Andre Walker type 1A to 4C, and hairstyles (afro, puff, high-top
//    fade, twist-out, bantu knots); KHY_HAIR_GUIDES and KHY_HAIR_PER_GUIDE
//    set the cost, KHY_HAIR_STYLES=4c,afro picks the heads.
//  - Tailor: a T-shirt made from its pattern (khy/Garment.h) on a
//    mannequin: the flat front and back sewn shut before your eyes, then
//    worn, the arms going down and up. Room, sleeve, length, neckline and
//    fabric are knobs; "Sew again" makes it anew.
// KHY_CLOTH_PROTECTION=full|basic|off, KHY_CLOTH_TOUR=1 (cycles the scenes;
// on by itself under KHY_BENCHMARK), KHY_CLOTH_WIND=<m/s>.
class ClothDemoModule : public khy::Module {
public:
    const char* name() const override { return "ClothDemo"; }
    bool drawsOnGlTier() const override { return true; } // cloth meshes through DynamicMeshRenderer; no hair strands there (compute)
    void init(khy::Application& app) override;
    void shutdown() override;
    void fixedUpdate(const khy::FixedUpdateContext& ctx) override;
    void update(const khy::UpdateContext& ctx) override;
    void onCompute(const khy::ComputeContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;

    enum class Scene : uint8_t { Fabrics, Bed, Nets, Cape, Stress, Hair, Tailor, Faces, Dent, Hits, Raid };

private:
    struct Piece {
        khy::RigidWorld::ClothId id = 0;
        khy::Fabric fabric;
        khy::ClothMesh mesh;
        std::string label;
        std::unique_ptr<khy::DynamicMeshRenderer> mesh3d;
        std::vector<glm::vec3> pos, nrm;
        std::vector<khy::Vertex> verts;
        std::vector<uint32_t> idx; // both sides for nets' threads
        khy::ClothDrawMesh smoothed;               // drawSmooth() scratch, its own so cloths smooth in parallel
        std::vector<glm::vec3> drawPos, drawNrm;   // a garment's drawn corners, scratch
        bool upload = false;                       // verts (and smoothed.indices or idx) ready to upload
        std::vector<glm::vec3> builtPos;           // the positions its drawn mesh was last built from,
        int builtSmooth = 0;                       // and at which smoothness (0: not yet)
        std::vector<uint32_t> border;              // khy::clothBorder of smoothed.indices (drawn with thickness), and the index count it is for
        size_t borderOf = 0;
    };
    struct Solid {
        std::unique_ptr<khy::DynamicMeshRenderer> mesh;
        float roughness = 0.7f;
    };
    struct Ball {
        khy::RigidWorld::BodyId body;
        float radius;
        glm::vec3 color;
        float age = 0.0f;
    };
    struct Runner {
        std::vector<khy::RigidWorld::BodyId> proxies; // cloth-only capsules: torso, 2 legs, 2 arms
        float angle = 0.0f, phase = 0.0f, speed = 3.0f, radius = 3.0f;
        glm::mat4 torso{1.0f};
        std::unique_ptr<khy::DynamicMeshRenderer> body;
    };

    struct Head {
        khy::RigidWorld::BodyId collider{};  // the head, a sphere only cloth and hair feel
        khy::RigidWorld::HairId hair = 0;
        glm::vec3 neck{0.0f};                // it turns about here
        glm::mat4 bind{1.0f}, now{1.0f};
        float phase = 0.0f;
        std::string label;
        std::vector<glm::vec3> guides;
        std::unique_ptr<khy::HairRenderer> drawn;
        std::unique_ptr<khy::DynamicMeshRenderer> mesh; // bind pose; drawn with now * inverse(bind)
        // The Faces scene's two figures: a whole upper body that twists and bends at the hips.
        struct Part {
            khy::RigidWorld::BodyId body{};
            glm::vec3 at{0.0f};              // where it stands at rest
            glm::quat turn{1, 0, 0, 0};      // its own
        };
        bool figure = false;
        std::vector<Part> parts;             // what cloth and hair feel: a ball and capsules, or one exact shape
        glm::vec3 centre{0.0f};              // the head's centre at rest (the body's model is round it)
        size_t shirt = 0;                    // its shirt in m_cloth
        std::vector<char> counted;           // per guide: 0 when it grows out of an ear (starts inside)
        int perGuide = 0;                    // vertices per guide strand
        int inside = 0, mostInside = 0;      // shirt and hair points inside the drawn body now, and the most so far
        uint32_t sign = 0;                   // the sign over it (m_signs)
    };

    void drawSmooth(Piece& p, const std::vector<glm::vec3>& pos, const std::vector<glm::vec3>& nrm, const std::vector<glm::vec2>& uvs, const std::vector<uint32_t>& idx,
                    bool shell) const;
    void buildSurface(Piece& p) const;
    void logCost(float dt);
    // KHY_CLOTH_CHECKSUM=N: every N steps, a hash of every cloth and hair
    // vertex's position bits in the log. Two builds that log the same
    // hashes from the same seed simulate the same, bit for bit (a speed-up
    // that must not change the look, PF3).
    void logChecksum();
    int m_checksumEvery = 0, m_checksumSteps = 0;
    void setScene(Scene s);
    void clear();
    Piece& addCloth(const khy::ClothDesc& desc, const std::string& label);
    void addSolidBox(const glm::vec3& centre, const glm::vec3& half, const glm::vec3& color, float roughness = 0.7f, bool collide = true);
    void addSolidSphere(const glm::vec3& centre, float radius, const glm::vec3& color, float roughness = 0.5f);
    // A round tub standing on the floor at `foot`: a loose, heavy body with an exact shape (RigidWorld::Shape::DistanceMap),
    // so cloth sinks into it and lies on its real faces instead of on a lid over it.
    void addSolidTub(const glm::vec3& foot, float outer, float inner, float height, float bottom, const glm::vec3& color);
    void dropBall(const glm::vec3& at, const glm::vec3& velocity, float radius, const glm::vec3& color);
    void buildFabrics();
    void buildBed();
    void buildNets();
    void buildCape();
    void buildStress();
    void buildHair();
    void applyHairLodEnv(); // KHY_HAIR_LOD and its settings
    void buildTailor();
    void buildFaces();
    void addFigure(std::unique_ptr<Head> h, const glm::vec3& centre, bool exact, const std::vector<glm::vec3>& points, const std::vector<uint32_t>& faces, bool raid);
    void buildDent();
    void buildHits();
    void buildRaid();
    void stepRaid(float dt);
    void stepHits();
    void stepDent(float dt);
    void drawPlate(); // the plate as drawn, with its dents
    void stepFigures(float dt);
    void countInside(); // the Faces scene: which shirt and hair points are inside the drawn body
    void stepTailor(float dt);
    void finishSewing();
    void stepHeads(float dt);
    void redrop();
    void stepRunner(float dt);
    void updateMeshes(const glm::vec3& cameraPos);
    void applyProtection();
    void defineInput();
    void buildPanel();

    khy::Application* m_app = nullptr;
    khy::OrbitCameraModule* m_camera = nullptr;
    std::unique_ptr<khy::RigidWorld> m_world;
    std::shared_ptr<khy::ClothGpu> m_gpu; // null: the CPU searches
    std::unique_ptr<khy::SphereImpostorRenderer> m_spheres;
    std::unique_ptr<khy::DynamicMeshRenderer> m_floor;
    std::vector<std::unique_ptr<Piece>> m_cloth;
    std::vector<Solid> m_solids;
    std::vector<Ball> m_balls;
    std::unique_ptr<Runner> m_runner;
    std::vector<std::unique_ptr<Head>> m_heads;
    khy::DistanceMap m_figureTruth;              // the Faces scene: the drawn body, to tell what is inside it
    // The Dent scene: a steel plate with an exact shape, dents pressed into it while a silk sheet and small blocks lie on it.
    struct Block {
        khy::RigidWorld::BodyId body{};
        glm::vec3 half{0.0f};
        std::unique_ptr<khy::DynamicMeshRenderer> mesh; // round its own middle, drawn where the body is
    };
    khy::RigidWorld::BodyId m_plate{};           // the plate with its real faces
    khy::RigidWorld::BodyId m_plateWrap{};       // the same plate the usual way: one wrap, which cannot hold a dent
    khy::WorldSigns m_signs;                     // what each side of a comparison is, written over it
    float m_signTimer = 0.0f;
    std::unique_ptr<khy::DynamicMeshRenderer> m_plateMesh;
    std::vector<glm::vec4> m_dents;              // in the plate's own space: the ball's centre and radius
    std::vector<Block> m_blocks;
    // The Hits scene: the same strikes on a body of hit boxes and on the body's real faces.
    struct HitSide {
        float x = 0.0f;                          // where it stands
        int right = 0, off = 0, air = 0, through = 0;
        float worst = 0.0f;                      // m, the furthest a hit landed from the skin
        uint32_t sign = 0;
    };
    HitSide m_hitSides[2];
    std::vector<glm::vec3> m_hitPoints;          // the drawn body, to tell where a strike really lands
    std::vector<uint32_t> m_hitFaces;
    std::vector<std::pair<size_t, int>> m_hitTint; // Kontact's side: each strike's triangle (first index) and its mark
    std::unique_ptr<khy::DynamicMeshRenderer> m_hitTintMesh;
    bool m_hitTintShown = false;
    size_t m_hitExactBlock = ~size_t(0);
    std::vector<glm::vec4> m_hitMarks;           // where each strike landed; w: 0 on the skin, 1 wrong, 2 went through
    int m_hitNext = 0;                           // the next strike of the plan
    // The Raid scene: eight dressed players (four the usual way, four on their real faces) among enemies and rubble.
    struct Fighter {
        khy::RigidWorld::CharacterId id{};
        float angle = 0.0f, ring = 0.0f, speed = 0.0f;
        int head = -1;                           // a player's figure in m_heads
        std::unique_ptr<khy::DynamicMeshRenderer> mesh; // round its feet: an enemy's whole body, a player's legs
    };
    std::vector<Fighter> m_fighters;
    uint32_t m_raidSign = 0;
    uint32_t m_raidRng = 0;
    int m_raidStep = 0;
    int m_raidAtOnce[2] = { 0, 0 }; // the most points inside at one time, all players together: blue (usual), orange (Kontact)
    double m_raidMs = 0.0;                       // a physics step, smoothed
    int m_dentsMade = 0;
    float m_hammerShown = 0.0f;                  // s the ball that made the last dent is still drawn
    glm::vec3 m_hammerAt{0.0f};
    double m_dentMicros = 0.0;                   // what the last dent cost
    bool m_markInside = true;                    // red dots on the points that are inside it
    std::vector<glm::vec3> m_insideMarks, m_figureScratch;
    std::vector<glm::vec3> m_insideHair; // the hair points inside (a strand has no face to tint: a small dot)
    int m_hairGuides = 160, m_hairsPerGuide = 0; // 0 = as many as the style draws
    float m_costLogSeconds = 0.0f; // the Cost numbers go to the log every 5 s
    int m_hairShow = 0;                          // the catalog's page (kHairPages)
    float m_headMotion = 1.0f;
    bool m_hairLodOn = false;                    // KHY_HAIR_LOD=1: far heads simulate less
    bool m_hairLodCamera = false;                // the viewer is the camera, not a point left of the row
    float m_hairLodX = -1.0f;                    // that point's x, set when the heads are made
    float m_hairMotion = 1.0f;                   // RigidWorld::setHairMotion: 1 natural .. 0 solid
    float m_hairDetail = 1.0f;                   // HairRenderer::setDetail: the share of hairs drawn
    float m_hairVolume = 0.0f, m_hairCohesion = 0.0f; // RigidWorld::setHairVolume (0 = off, as the styles ship)
    bool m_clothFocus = true;                    // RigidWorld::setClothSubstepFocus
    int m_clothSubsteps = 6;                     // RigidWorld::setClothSubsteps
    int m_clothRestSubsteps = 0;                 // RigidWorld::setClothRestSubsteps (0: off)
    int m_clothSmooth = 2;                       // drawn: each triangle as n x n (khy::clothSmooth; 1 = as simulated, KHY_CLOTH_SMOOTH)
    bool m_clothShell = true;                    // sheets drawn with their thickness (khy::clothShell; KHY_CLOTH_SHELL=0: as a surface)
    std::unique_ptr<khy::TaskPool> m_pool;
    std::vector<Piece*> m_surfaces;              // this frame's sheets and garments, updateMeshes() scratch       // smooths the cloths' drawn meshes in parallel
    float m_costLogTimer = 0.0f;                 // the Cost lines to the console every few seconds
    void applyHairSettings();
    double m_hairUploadMs = 0.0;
    // The tailor: the pattern's knobs, the sewing under way, the mannequin.
    khy::GarmentStyle m_style;
    int m_fabricIndex = -1; // clothFabricNames(); -1: cotton
    float m_sewSeconds = 1.2f;  // SewOptions::seconds (the shoulders; twice that for all)
    bool m_armsDown = true;     // once it's on, the arms go down (and up again when off)
    float m_armAngle = 0.0f;    // 0 straight out .. 1.15 rad down
    khy::GarmentBuild m_garment;
    khy::GarmentSewing m_sewing;
    std::vector<khy::RigidWorld::BodyId> m_mannequin; // torso, left arm, right arm, head
    std::unique_ptr<khy::DynamicMeshRenderer> m_mannequinMesh;
    std::string m_tailorNote;
    Scene m_scene = Scene::Fabrics;
    khy::ClothProtection m_protection = khy::ClothProtection::Full;

    float m_time = 0.0f, m_sceneTime = 0.0f, m_ballTimer = 0.0f;
    float m_tourTime = 0.0f; // since the scene was built (the tour's clock; m_sceneTime restarts on a drop)
    float m_windSpeed = 4.0f, m_windYaw = 0.35f;
    bool m_gusts = true, m_tour = false, m_rain = true;
    int m_stressCount = 16, m_stressRes = 24;
    float m_pillowFill = 300.0f; // Pa, the bed's pillows (ClothDesc::fill)
    uint32_t m_rng = 0x2545f491u;
    std::vector<khy::SphereImpostorRenderer::Sphere> m_sphereScratch;
    int m_sceneIndex = 0, m_protectionIndex = 2; // the panel's choices
    float m_windDegrees = 20.0f;
    // Measured, smoothed: whole physics step, the protection pass, the mesh rebuild.
    double m_stepMs = 0.0, m_protectMs = 0.0, m_meshMs = 0.0;
    double m_frameMs = 0.0; // smoothed frame time (the Cost panel)
    float m_pixelAngle = 0.001f; // radians per pixel (thread width)
};

} // namespace khy_cloth
