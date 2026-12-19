#pragma once

#include "khy/Animator.h"
#include "khy/Hair.h"
#include "khy/Human.h"
#include "khy/HumanLook.h"
#include "khy/HumanPack.h"
#include "khy/Module.h"
#include "khy/Random.h"
#include "khy/Vrm.h"
#include "khy/VrmClothes.h"
#include "khy/modules/ModelModule.h"


#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class AnimeRenderer;
class HairRenderer;
class OrbitCameraModule;
class RigidWorld;
class UiModule;
namespace ui {
class Page;
class Value;
}
class VrmSprings;

// A character creator screen (docs/HUMANS.md "The creator screen"): a
// MakeHuman body in the middle, tabs of sliders on the right (body type,
// shape, torso, arms and legs, head, eyes, nose, mouth, ears, skin,
// hair: strands grown from the body's own scalp, simulated by the engine's
// hair physics against the body; clothes: tops, shorts, trousers, socks
// and shoes that fit any body, skirts as the engine's cloth),
// mirror, undo and redo, randomise, camera views, save, load and the
// share code other players need to see this character.
//
// Any game can add it: it needs a UiModule and a ModelModule (and uses an
// OrbitCameraModule when there is one). The screen's files are
// assets/ui/character_creator/ (khy_use_character_creator(TARGET) in
// CMake copies them and the human pack next to the game). A game shows it
// with open(), hears onDone() and reads look() or shareCode().
//
// While a slider moves only the vertices move (ModelModule's deformed
// vertices); bakeSkinned() gives the game the finished, animatable model.
class CharacterCreatorModule : public Module {
public:
    // saveName: the file in the game's save folder ("character" ->
    // character.kkhuman).
    explicit CharacterCreatorModule(std::string saveName = "character");
    ~CharacterCreatorModule() override;
    const char* name() const override { return "CharacterCreator"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs

    void init(Application& app) override;                 // needs UiModule and ModelModule added before it
    void update(const UpdateContext& ctx) override;        // slider drags, reshaping, hair and clothes once sliders rest
    void fixedUpdate(const FixedUpdateContext& ctx) override; // turntable, the hair's world
    void onCompute(const ComputeContext& ctx) override;    // the hair strands' points
    void render(const RenderContext& ctx) override;        // hair, cloth, or the anime avatar
    void renderShadow(const ShadowRenderContext& ctx) override; // their shadows
    void shutdown() override;                              // frees hair, avatar, clothes and the page

    // Opens the creator.
    void open();
    // Closes it.
    void close();
    // True when it is open.
    bool isOpen() const { return m_open; }

    // The finished character: called by the screen's Done button.
    using DoneFn = std::function<void(const HumanLook&)>;
    // Sets what is called when the player is done.
    void onDone(DoneFn fn) { m_onDone = std::move(fn); }

    // The look as other players will see it (rounded like the share code).
    HumanLook look() const;
    // The same look as a short code to paste or share.
    std::string shareCode() const;
    // Puts a look on the figure (shape, colours, hair and clothes are rebuilt).
    void setLook(const HumanLook& look);
    // The body pack the sliders come from.
    const HumanPack* pack() const { return m_pack.get(); }
    // The current body, dressed, as a skinned model (bones and weights), for a game
    // to add to its ModelModule and animate.
    ModelData bakeSkinned() const;

    // Where the save goes (empty when the platform has no save folder).
    std::string savePath() const;

    // The view the camera keeps to: "body", "face", "profile" or "back".
    void setView(const std::string& view);

private:
    // A tab of the creator page.
    struct TabView {
        std::string id, label;
    };
    // A slider as the page shows it.
    struct SliderView {
        std::string name, label, pair; // pair: the other side's slider while mirrored
        float value = 0.0f, min = 0.0f, max = 1.0f;
        float shown = 0.0f; // what the screen showed last frame, to spot drags
    };
    // A colour button: its name, its CSS colour and the colour itself.
    struct SwatchView {
        std::string name, css;
        float r = 0, g = 0, b = 0;
    };
    // A hairstyle button.
    struct HairChoice {
        std::string id, label; // id "" = no hair
    };
    // A garment button on the Clothes tab.
    struct GarmentView {
        std::string id, label, slot, thumb; // slot: where it is worn; thumb: its picture
        bool worn = false;                  // on the figure now
    };
    struct WornPiece; // a garment on the figure: a model, or cloth and its renderer

    void buildModel();     // the creator page's bound values and its events (ui::Page)
    void loadDocument();   // creator.rml into the page
    void fillSliders();    // m_sliders for the open tab
    void pushUndo();       // the slider values now onto the undo list (100 at most)
    void restore(const std::map<std::string, float>& values); // undo/redo: every slider back
    void reshape();        // the baked body and parts follow the sliders
    void spawnBody();      // bakes the body and its parts and adds them as models
    void setStatus(const std::string& text); // the status line for 4 s (and the log)
    void applyColours();   // skin, eye, brow and clothes colours onto the models
    void applyStyle();     // m_anime on every model of the figure
    void randomise(bool everything); // a believable stranger: the open tab (or every tab), a third of the sliders moved a little
    // A body type: "Average", "Slim", "Athletic", "Strong", "Curvy",
    // "Heavy" (the build sliders only: gender, age and face stay).
    void applyPreset(const std::string& preset);
    void setBodyType(const std::string& name); // the build sliders and the archetype's extras, no undo step
    void applyArchetype(bool male);          // Female / Male: the gender, with the body type cut for it
    void save();           // the look to savePath()
    void load();           // the look from savePath()
    void buildWorld();     // the physics world: the body as a collider
    void buildHair();      // m_look's hairstyle on the body as it is now
    void placeFigure();    // the body, its collider and the hair's head at m_yaw
    void moveCap();        // the scalp cap onto the body as it is now
    void moveIrises();     // the pupils and irises onto the eyes as they are now
    void moveBrows();      // the brows and lashes onto the face as it is now
    void dressUp();        // m_look's clothes on the body as it is now
    void moveClothes();    // the fitted clothes onto the body as it is now (a drag)
    void undress();        // every worn piece off the figure and out of the world
    void fillClothes();    // the Clothes tab's buttons
    void wear(const std::string& id); // on, taking off what was in its slot; off if it was on

    Application* m_app = nullptr;          // set in init()
    UiModule* m_ui = nullptr;              // draws the page
    ModelModule* m_models = nullptr;       // draws the body, parts and clothes
    OrbitCameraModule* m_orbit = nullptr;  // the camera setView() moves (may be null)
    std::string m_saveName;                // the save file's name, without .kkhuman
    std::unique_ptr<HumanPack> m_pack;     // the body pack: base mesh and sliders
    std::string m_humansDir; // assets/humans: the pack and the skin maps
    std::string m_skinPrefix; // "vitruvian_" for the Vitruvian body's maps, "" for MakeHuman's
    void skinMaterial(ModelData& model) const; // the skin maps on "Human_body"
    std::unique_ptr<Human> m_human;        // the body being edited
    HumanLook m_look;                      // colours, hair and clothes (the shape lives in m_human)
    Human::Bake m_bodyBake, m_partsBake;   // the body, and the eyes/teeth/tongue parts
    ModelModule::InstanceId m_body = 0, m_parts = 0; // their models
    // The scalp painted the hair's root colour, so no skin shows between
    // the hairs (docs/HAIR.md): the skin's scalp triangles, a hair over it.
    ModelModule::InstanceId m_cap = 0;     // the scalp cap
    std::vector<uint32_t> m_capFrom; // cap vertex -> body model vertex
    ModelData m_capModel;                  // its model, moved by moveCap()
    // Pupils and irises (khy/HumanEyes.h): white, tinted the eye colour.
    ModelModule::InstanceId m_irises = 0;  // pupils and irises
    ModelData m_irisModel;                 // their model, moved by moveIrises()
    ModelModule::InstanceId m_brows = 0;   // brows and lashes
    ModelData m_browModel;                 // their model, moved by moveBrows()
    bool m_shapeDirty = false;             // reshape() on the next update
    bool m_open = false;                   // isOpen()
    bool m_selfTested = false;             // the KHY_CREATOR_SELFTEST run has started
    DoneFn m_onDone;                       // onDone()

    // The page (assets/ui/character_creator/creator.rml) and what it shows: publish(name) hands the page a value after it changed.
    std::unique_ptr<ui::Page> m_page;      // the creator page (creator.rml)
    ui::Value valueOf(const std::string& name) const; // one bound value of the page, worked out now
    void publish(const std::string& name); // sends that value to the page
    void publishAll();                     // every bound value
    std::vector<TabView> m_tabs;           // the page's tabs
    std::string m_tab = "body";            // the open tab
    std::vector<SliderView> m_sliders;     // the open tab's sliders
    std::vector<SwatchView> m_skinSwatches, m_eyeSwatches, m_hairSwatches; // colour buttons
    std::vector<HairChoice> m_hairChoices; // hairstyle buttons
    std::vector<GarmentView> m_garments;   // the Clothes tab's buttons
    std::vector<std::string> m_presets;    // preset names
    std::string m_archetype = "female", m_bodyType = "Average"; // Female/Male and the body type picked
    std::vector<SwatchView> m_clothSwatches; // fabric colour buttons
    std::string m_clothSlot = "top", m_clothSlotLabel; // what a colour swatch dyes
    float m_hairLength = 1.0f, m_hairLengthShown = 1.0f; // the hair length slider, and the length last put on the look
    std::string m_hairStyle;               // the hairstyle id on the figure
    bool m_mirror = true;                  // a left slider moves its right pair too
    bool m_turntable = false;              // the figure turns slowly
    // The Anime style (docs/ANIME.md): a body of its own, VRoid's CC0
    // avatar (female or male by the Gender slider), drawn by an
    // AnimeRenderer, its hair swung by its spring bones. Only the
    // skeleton's names are shared with the realistic body.
    bool m_anime = false;                  // the Anime style is on
    std::unique_ptr<VrmAvatar> m_vrm;      // that avatar
    std::string m_vrmFile;                 // the file it came from
    std::unique_ptr<VrmSprings> m_springs; // its spring bones
    std::unique_ptr<AnimeRenderer> m_animeDrawn; // draws it
    std::vector<float> m_expressions;      // its expression weights (blinks)
    std::vector<std::vector<ModelVertex>> m_posed; // its posed vertices
    std::vector<glm::mat4> m_vrmLocals, m_vrmWorld; // its bones: rest locals, posed world
    float m_animeTime = 0.0f, m_nextBlink = 2.0f; // seconds shown, and when the next blink starts
    void showAnimeBody(); // loads the avatar for the archetype if it changed
    void dressAnime();    // the avatar in m_look's clothes (VrmClothes.h), if it is not already
    std::string outfitKey() const; // what the avatar wears: each garment and its dye
    VrmStock m_vrmStock;           // the avatar as loaded, so dressAnime() can dress it again
    std::string m_animeOutfit; // outfitKey() of what the avatar wears
    void poseAnime(float dt);      // blinks, springs and the pose, then the avatar's vertices
    std::string m_code, m_codeShort, m_status, m_view = "body"; // share code (full, and cut short for the page), status line, camera view
    float m_statusTime = 0.0f;     // seconds the status line stays

    // Hair: a world of its own (the body is a still collider in it), the
    // strands simulated there and drawn by a HairRenderer.
    std::unique_ptr<RigidWorld> m_world;   // that world
    uint32_t m_bodyCollider = 0xffffffffu; // the body in it (none yet)
    uint32_t m_hair = 0;                   // the hair in it (0: none)
    size_t m_hairRoots = 0; // guides buildHair asked for (cornrows have only 6-14)
    std::unique_ptr<HairRenderer> m_hairDrawn; // draws the strands
    std::vector<glm::vec3> m_guides;       // the strands' points, read back from the world each frame
    bool m_hairDirty = false; // rebuild once the sliders rest
    float m_yaw = 0.0f;       // the turntable turns the figure, so the hair swings
    glm::mat4 m_figure{ 1.0f };            // the figure's place: m_yaw about up

    // Clothes (khy/HumanClothes.h): the body suit baked like the body, so
    // the fitted garments follow every slider; skirts hang in m_world.
    Human::Bake m_tightsBake;              // the body suit the fitted clothes follow
    std::vector<std::unique_ptr<WornPiece>> m_worn; // what the figure wears
    bool m_clothesDirty = false; // rebuild once the sliders rest
    uint32_t m_garmentSerial = 0; // model keys: each fitting is a model of its own

    // The animated preview (Idle / Walk / A-pose buttons): bakeSkinned() with the UAL mannequin's clips
    // retargeted onto it (khy/AnimRig.h), drawn instead of the edited body while a clip plays. Rebuilt when the
    // share code changes; the hair and the scalp follow the head bone.
    std::string m_preview = "pose";        // "pose", "idle" or "walk"
    std::string m_previewCode;             // the share code the preview was baked from
    ModelModule::ModelId m_previewModel = 0;       // the baked skinned model
    ModelModule::InstanceId m_previewInstance = 0; // drawn instead of the body while a clip plays
    std::unique_ptr<ModelData> m_ual;     // UAL1_Standard.fbx, loaded the first time
    std::unique_ptr<AnimationSet> m_previewSet;   // the clips retargeted onto it
    std::unique_ptr<Animator> m_previewAnimator;  // plays them
    int m_previewHead = -1;                        // its head bone (-1: none)
    glm::mat4 m_previewHeadRest{ 1.0f };  // the head bone at rest, model space
    glm::mat4 m_headFollow{ 1.0f };       // where the head moved from rest: the hair's and scalp's transform
    uint32_t m_previewSerial = 0;          // model keys: each bake is a model of its own
    void setPreview(const std::string& preview); // "idle", "walk", or anything else = the still pose
    void updatePreview(float dt);          // bakes again once the sliders rest on a new person; plays the clip
    void dropPreview();                    // the preview model gone

    std::vector<std::map<std::string, float>> m_undo, m_redo; // slider values, one map per step
    float m_sinceEdit = 1e9f;              // seconds since a slider last moved
    Rng m_rng; // the same looks from the same seed on every platform
};

} // namespace khy
