#pragma once

#include "khy/BackendPtr.h"
#include "khy/DrawGroups.h"
#include "khy/AnimEvents.h"
#include "khy/Capabilities.h"
#include "khy/FaceRig.h"
#include "khy/GeometryArena.h"
#include "khy/GpuCulling.h"
#include "khy/Lightmap.h"
#include "khy/LodChain.h"
#include "khy/Module.h"
#include "khy/rhi/Device.h"
#include "khy/JigglePhysics.h"
#include "khy/Mesh.h"
#include "khy/ModelAsset.h"
#include "khy/ModelFaceCut.h"
#include "khy/ModelMaterialOverrides.h"
#include "khy/Paint.h"
#include "khy/RayMaterial.h"
#include "khy/Pipeline.h"
#include "khy/Renderer.h"
#include "khy/ShadowMap.h"
#include "khy/Texture.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>

namespace khy {

class RayScene;

// Loads FBX/OBJ models (khy::loadModel — e.g. Synty packs) and draws any
// number of placed instances of them, lit, textured and shadow-casting,
// with the same PBR shader as the rest of the engine.
//
// Skinned models (characters) are skinned on the CPU every frame from
// each instance's pose — either an animation clip, a pose you edit bone
// by bone (setBoneLocal), or world-space bone transforms supplied by
// something else entirely (setBoneWorldOverride — how a ragdoll drives
// a character). CPU skinning keeps this simple and needs no new shader
// or vertex format; a Synty character is ~2k triangles, which costs a
// fraction of a millisecond. GPU skinning is the upgrade path for crowds
// (see docs/ROADMAP.md).
//
// Usage:
//   auto& models = app.addModule<khy::ModelModule>();   // before init
//   ModelId tree = models.load("assets/synty/.../SM_Tree.fbx");
//   models.spawn(tree, glm::translate(glm::mat4(1), {3, 0, 0}));
class SkinWorkers;
class AnimPlayer;
class AnimationSet;
class FootFloor;
class GpuCuller;

// Loads models and draws any number of placed copies, with skinning, animation, levels of detail and glow.
class ModelModule : public Module, public IRayContributor, public ISettingsListener {
public:
    using ModelId = uint32_t;     // 0 = invalid
    using InstanceId = uint32_t;  // 0 = invalid
    ModelModule();
    ~ModelModule() override;

    // The module's name in logs and panels.
    const char* name() const override { return "Models"; }
    bool drawsOnGlTier() const override { return true; } // CPU skinning, no GPU culling, no streaming there
    // Makes the pipelines, the skinning and GPU culling paths, and reads the model settings.
    void init(Application& app) override;
    // Advances the level fades and the clips, fires clip events, and updates faces.
    void update(const UpdateContext& ctx) override;
    void frameStart(const UpdateContext& ctx) override; // last frame's transforms, for motion vectors
    // Draws every visible copy for this view: instanced batches, shared-pose followers, singles and impostor cards.
    void render(const RenderContext& ctx) override;
    // The see-through copies (setOpacity under 1) render() left out, after everything opaque: each copy's depth, then
    // its colour blended over what is behind at its opacity, farthest first (G131: no dither pattern).
    void renderTranslucent(const RenderContext& ctx) override;
    // Draws the copies that cast into this shadow pass (lamp bodies sit out their own point light).
    void renderShadow(const ShadowRenderContext& ctx) override;
    // ENG-G08: skins every visible skinned instance on the GPU (engine/shaders/skin.comp).
    void computeEveryFrame(const ComputeContext& ctx) override;
    void onSettingsChanged(const EngineSettings& settings) override; // graphics.autoLod, graphics.lodBias
    // Lets go of every model, copy and GPU resource.
    void shutdown() override;

    // Loads (or returns the cached) model. Only valid after init(). On
    // failure logs the reason and returns 0 — a missing prop shouldn't
    // take the whole game down.
    ModelId load(const std::string& path, const ModelLoadOptions& options = {});
    // Adds clips to a loaded model (retargeted from another skeleton, motion
    // capture): every instance of it can play them. Returns the first new
    // clip's index, or -1 when there is no such model.
    int addAnimations(ModelId id, std::vector<ModelAnimation> clips);
    // Registers model data made or edited in code (e.g. a character given
    // soft-tissue bones by khy::addJiggleBone) under `key`, as if loaded
    // from a file of that name. Same key again returns the first one.
    // transient: a short-lived model (thumbnails load thousands): no
    // "loaded" log line, and its buffers are written directly instead of
    // uploaded with a wait for the GPU (see Mesh::Memory).
    ModelId add(ModelData data, const std::string& key, bool transient = false);
    // The model loaded or added under this path or key, 0 if none.
    ModelId find(const std::string& key) const;
    // Every path or key a model is loaded under (what a background load need not parse again).
    std::vector<std::string> modelKeys() const;
    // The loaded model's data (meshes, bones, clips); null for an unknown id.
    const ModelData* model(ModelId id) const;
    // Frees a model nothing uses any more (its GPU buffers once the frames
    // in flight are done with them). False, and nothing freed, while an
    // instance still draws it.
    bool unload(ModelId model);
    // G486: a model with a rig but no clips (see khy::flattenToRestPose) becomes a still model, so its copies draw
    // instanced with levels and a card. False, nothing changed, when it has clips or blend shapes, no bones, a copy
    // already exists, its levels were built or no impostor card is baked for it (the card is what the still model is for). terrain.scatter calls this: scattered copies are never posed.
    bool freezeRest(ModelId model);
    // Draws a model once, outside the world, into whatever pass is open
    // (one compatible with the main pass): for thumbnails and previews.
    // Skinned parts draw in their bind pose. The three sets are the lit
    // pipeline's sets 0-2 (camera and lights, shadow map, default texture).
    void drawStandalone(rhi::CommandList& list, ModelId model, const glm::mat4& transform, rhi::BindGroup lighting, rhi::BindGroup shadowMap,
                        rhi::BindGroup defaultTexture);

    // Places a copy of a model. `wanted`: the id to give it when that id was used before and is free now (undo puts a
    // removed copy back under its old id, so the steps before it and the Scene tree's "#N" still name it); 0 or taken: a new one.
    InstanceId spawn(ModelId model, const glm::mat4& transform = glm::mat4(1.0f), InstanceId wanted = 0);
    // Removes a copy.
    void remove(InstanceId instance);
    // Moves a copy.
    void setTransform(InstanceId instance, const glm::mat4& transform);
    // Where a copy is.
    glm::mat4 transform(InstanceId instance) const;
    // Holds `item` in a bone of `body` (khy::ScriptCombat's weapons): every frame, after every pose (clips, pose
    // modifiers, ragdolls) and just before drawing, the item is put at body's place x the bone's x `inBone`. A hand on
    // a handle never slides on it (Kees R11), and the item never trails the hand by a frame: placed from the pose before
    // the clip moved on, a fast swing's blade was 21 cm behind the fist (p99 at 60 fps, the dungeon fight). Call it
    // again whenever the grip changes; detach (or setTransform's own place being wanted) lets go.
    void attach(InstanceId item, InstanceId body, int bone, const glm::mat4& inBone);
    // Lets go of an attached item: it stays where it was put last.
    void detach(InstanceId item);
    // True while `item` is attached (attach).
    bool attached(InstanceId item) const;
    // The items attached to `body` now (attach), in no set order: models.portrait draws them with it.
    std::vector<InstanceId> attachedTo(InstanceId body) const;
    // Where the bone an attached item was last placed on was drawn (the body's place x the bone, world): false when it is
    // not attached or not placed yet. A check of the hold measures against this, not a pose that moved on since.
    bool attachedBone(InstanceId item, glm::mat4& world) const;
    // The model an instance draws (0 for an unknown instance).
    ModelId instanceModel(InstanceId instance) const;
    // Shows or hides one copy (a hidden copy is not drawn).
    void setVisible(InstanceId instance, bool visible);
    // The camera's see-through (khy/CameraCutout.h, when a game turns it on) may hide a copy between the camera and the
    // player only when the copy is on one of its layers (Lighting::seeThroughLayers, Kees 2026-11-26: "the wall is on
    // layer 5"). setLayers: the copy's collision layers (bits, physics.layer; a prefab copy gets its prefab's). 0, the
    // default: on none, never hidden. setSeeThrough(false): never hidden whatever its layers (what a character holds).
    // Characters (skinned copies) are never hidden.
    void setLayers(InstanceId instance, uint32_t layers);
    void setSeeThrough(InstanceId instance, bool seeThrough); // false: never hidden, whatever its layers (see setLayers)
    // Off: the instance is left out of point lights' shadow maps and out of
    // the ray scene (it still casts the sun's shadow map). For a lamp's own body that carries the light: a
    // torch in a hand, a lantern round its bulb, which would otherwise shade
    // everything from the light inside it (task 133c).
    void setPointShadowCaster(InstanceId instance, bool casts);
    // Multiplies the material color (e.g. to tell identical dummies apart).
    void setTint(InstanceId instance, const glm::vec3& tint);
    // This copy's own base colour for one material, in place of the material's (sRGB; a texture still
    // multiplies it): as Unity's MaterialPropertyBlock (_BaseColor on one renderer) or Godot's
    // set_surface_override_material. For a team colour on a shared, untextured body: setTint multiplies
    // the material's own colour (orange x blue reads brown), this replaces it. material -1: every material.
    // nullopt: back to the material's own. Such a copy is drawn on its own, not instanced.
    // False when there is no such instance or material.
    // Learned from: Unity's MaterialPropertyBlock (https://docs.unity3d.com/ScriptReference/MaterialPropertyBlock.html)
    // and Godot's set_surface_override_material (https://docs.godotengine.org/en/stable/classes/class_meshinstance3d.html);
    // idea only.
    bool setMaterialColor(InstanceId instance, int material, std::optional<glm::vec3> color);
    // This copy's own opacity for one material (1 solid .. 0 gone; material -1: every material), for glass and the like:
    // those parts are blended after everything opaque (renderTranslucent), the rest of the copy is drawn as usual.
    bool setMaterialAlpha(InstanceId instance, int material, float alpha);
    // This copy's own colour for a material (setMaterialColor), or nullopt when it draws the material's.
    std::optional<glm::vec3> materialColor(InstanceId instance, int material) const;
    // This copy's own picture for one material in place of the material's albedo (a decal: a logo, a number), as
    // setMaterialColor is for its colour; "" puts the material's own back. Such a copy is drawn on its own, not
    // instanced. False when there is no such instance or material.
    bool setMaterialTexture(InstanceId instance, int material, const std::string& texturePath);
    // The picture set by setMaterialTexture ("" when the material draws its own).
    std::string materialTexture(InstanceId instance, int material) const;
    // Paints this copy (khy/Paint.h, G448): each material in a paint slot (named Paint, Paint2, Paint3, Decal) gets the
    // paint's colour or decal for that slot, and a slot the paint leaves unset draws the material's own. Returns how
    // many materials it painted (0: the model has no paint slots, or no such instance).
    int setPaint(InstanceId instance, const Paint& paint);
    // The paint set by setPaint (empty when none).
    Paint paint(InstanceId instance) const;
    // Which paint slots a model has: bit 1 << PaintSlot (Main 1, Secondary 2, Tertiary 3, Decal 4); 0 when none.
    uint32_t paintSlots(ModelId model) const;
    // The model's material by name (ModelMaterial::name), or -1.
    int materialIndex(ModelId model, std::string_view name) const;
    // Gives `to` the look `from` has on top of its model: its tint, its own material colours (setMaterialColor) and
    // its texture override. For a copy that stands in for a body, e.g. a rider on a seat (khy/VehicleRider.h): a
    // team-coloured player stays in its colours. Both should be copies of the same model. False when either is missing.
    bool copyLook(InstanceId from, InstanceId to);
    // 1 solid .. 0 gone: blended over what is behind at that opacity after everything opaque (renderTranslucent, sorted
    // farthest first, its nearest surface only), e.g. a character just respawned.
    // False when there is no such instance.
    bool setOpacity(InstanceId instance, float opacity);
    // A second opacity, the line-of-sight reveal's (sight.*, khy/ai/Sightlines.h, G597): a foe the player's character
    // can't see fades to this. Drawn at the lower of the two, so a game's own fade (setOpacity) is left alone; at 0 the
    // copy isn't drawn at all, nor its shadow (setVisible is kept as the game set it). False when there is no such copy.
    bool setSightOpacity(InstanceId instance, float opacity);
    // The opacity setSightOpacity gave (1 when none, or no such copy).
    float sightOpacity(InstanceId instance) const;
    // The layers a copy is on, as setLayers gave them (khy/Layers.h bits; 0: none, also for one that isn't there). For
    // everything that picks by layer with one AND besides physics (which keeps its own copy on the body): forces, triggers.
    uint32_t layers(InstanceId instance) const;
    // Glow (ModelMaterial::emissive): a model's material, by name ("" = every material of the
    // model), gives off `emissive` (linear colour times strength; 0 = none), times `texture` when
    // one is given (an emissive map, sRGB; "" keeps the material's own). Every copy of the model
    // glows; the light probes take it as light on their next sweep or bake. Returns how many
    // materials changed (0: no such model or material). `texture` = kGlowOwnAlbedo: each material
    // glows through its own albedo map, so a gem keeps its colours and facets (task 133h).
    static constexpr const char* kGlowOwnAlbedo = "@albedo";
    // Makes a material of a model glow; returns how many materials it changed.
    int setGlow(ModelId model, const std::string& material, const glm::vec3& emissive, const std::string& texture = "");
    // Goes up whenever a material's glow or values change (Application's probe scene signature reads it).
    uint64_t materialVersion() const { return m_materialVersion; }
    // Material Editor (khy/ModelMaterialOverrides.h): sets one material of a loaded model, live on every copy (colour,
    // metallic, roughness, glow, maps, alpha test, opaque; the name is kept). The model file is not changed. False when
    // there is no such model or material.
    bool setModelMaterial(ModelId model, int material, const ModelMaterial& values);
    // The material as the model file has it (before any override), or null.
    const ModelMaterial* fileMaterial(ModelId model, int material) const;
    // The game's material overrides: laid over every model that loads from now on and, at once, over every model
    // already loaded (each first back to its file's materials) unless `applyToLoaded` is false (the editor's Save:
    // its edits are live already, and a script's glow stays). `storedName` turns a model's load key into the name the
    // overrides use (a path inside the game or pack folder); `resolve` turns a stored texture path into a file.
    void setMaterialOverrides(const ModelMaterialOverrides& overrides, std::function<std::string(const std::string&)> storedName,
                              std::function<std::string(const std::string&)> resolve, bool applyToLoaded = true);
    const ModelMaterialOverrides& materialOverrides() const { return m_materialOverrides; }
    // The game's face cuts (model_cuts.json, khy/ModelFaceCut.h): faces moved out of a material into their own as a
    // model loads (a car's painted-on windows, then drawn see-through with setMaterialAlpha). Models that load from
    // now on; one already loaded keeps its faces until the next run.
    void setFaceCuts(const ModelFaceCuts& cuts) { m_faceCuts = cuts; }
    // The model_cuts.json cuts (and KHY_UV_PROBE) for the asset `key` on data read straight from its file, for a model
    // that is added later under another key (a vehicle's body "vehicle/<asset>#body": add() matches cuts by the key it
    // gets, so the asset's cuts never reached it; PC check 12 Dec, CB truck paint "no slots").
    void applyFaceCuts(ModelData& data, const std::string& key) { cutAndProbe(data, key); }
    // The name a model's materials are kept under in the overrides ("" when none was given).
    std::string storedModelName(ModelId model) const;
    // Wind sway (ENG-F79, engine/shaders/wind_sway.glsl): how much an instance
    // bends in the wind, 0 = rigid (the default), 1 = grass, 0.2-0.4 trees.
    // Instanced draws only (2+ copies of a rigid model: scattered foliage).
    void setSway(InstanceId instance, float sway);
    // The wind they bend in: world direction (y ignored) and speed in m/s.
    // A light breeze until a game or the weather sets it.
    void setWind(const glm::vec3& windVelocity) { m_wind = windVelocity; }
    // The wind set by setWind (world direction and speed in m/s).
    const glm::vec3& wind() const { return m_wind; }
    // Toon shading (docs/HUMANS.md "Anime style"): model_toon.frag's
    // two-tone light (MToon-like: lit or a cooler shade, split at a soft
    // edge, a rim light, a small hard highlight) and an inverted-hull
    // outline `outline` metres wide (0: none) in a darker shade of each
    // material. Off by default; toon instances are drawn one at a time,
    // never instanced. The game copies model_toon.frag, model_outline.vert
    // and model_outline.frag (khy_use_character_creator does).
    void setToon(InstanceId instance, bool toon, float outline = 0.0015f);
    // Draw this instance with another image in place of its materials'
    // albedo textures — Synty packs ship recoloured variants of one atlas
    // (PolygonPrototype_Texture_01..10) that share the same UVs. Only
    // materials that had a texture are affected. "" = back to the model's own.
    void setTextureOverride(InstanceId instance, const std::string& texturePath);
    // The image set by setTextureOverride ("" when the model's own textures are used).
    std::string textureOverride(InstanceId instance) const;
    // A world-space triplanar overlay multiplied onto every instance (the
    // look of Synty's Prototype grid shader, using its *_Grid_* images):
    // one image tile covers `tileSizeMetres`. "" turns it off.
    void setWorldOverlay(const std::string& texturePath, float tileSizeMetres = 2.0f, float strength = 1.0f);
    // Off: this instance is drawn without the world overlay (setWorldOverlay).
    void setOverlayEnabled(InstanceId instance, bool enabled);

    // ---- skinned instances
    // Plays one of the model's clips (ModelData::animations); -1 stops and
    // returns to the rest pose.
    void playAnimation(InstanceId instance, int clip, bool loop = true, float speed = 1.0f);
    // The clip playAnimation plays goes on at this speed, from where it is (no restart): a walk matched to the move.
    void setAnimationSpeed(InstanceId instance, float speed);
    // The instance's AnimPlayer (khy/AnimPlayer.h, docs/ANIMATION_PLAYER.md):
    // clips played from code with fades, layers, masks, mixers and events.
    // Made on first use; from then on it poses the instance every update
    // (procedural modifiers still run after it). playAnimation() hands the
    // instance back to plain clips and drops the player. Null for an
    // instance without bones. The pointer lives as long as the instance
    // or until playAnimation / releaseAnimPlayer.
    AnimPlayer* animPlayer(InstanceId instance);
    AnimPlayer* findAnimPlayer(InstanceId instance) const; // no making
    // Every instance that has a player now, by id (one pass, for the editor's lists).
    std::vector<std::pair<InstanceId, AnimPlayer*>> animatedInstances() const;
    // Drops the instance's AnimPlayer (and its clip set); call playAnimation to pose it again.
    void releaseAnimPlayer(InstanceId instance);
    // No foot through the floor (task 46d-e, khy/FootFloor.h): after its player poses an instance, the hips are raised
    // just enough that no ankle or ball goes lower than the model's clips ever put it (a blend of a jog and a sprint
    // bent a leg 2 to 4 cm into the ground). On for every instance; off for one that hangs, swims or does its own foot IK.
    void setFeetAboveFloor(InstanceId instance, bool on);
    // Whether setFeetAboveFloor is on for this instance (on by default).
    bool feetAboveFloor(InstanceId instance) const;
    // How far that raised the instance last update (m, model space; 0 when no foot was under the floor).
    float floorLift(InstanceId instance) const;
    // The model's clips as TRS poses, shared by every player of the model
    // (made on first use, packed; addAnimations adds its clips to it, so
    // running players can play retargeted or mirrored clips at once).
    std::shared_ptr<AnimationSet> animationSet(ModelId model);
    // Bone names this model's file uses that retargeting and mirroring
    // can't place by themselves: file name -> canonical name ("pelvis",
    // "thigh_l"...; khy::BoneAliases in khy/AnimRig.h). Replaces the old map.
    void setBoneAliases(ModelId model, std::unordered_map<std::string, std::string> aliases);
    // The aliases set by setBoneAliases (file bone name -> canonical name).
    const std::unordered_map<std::string, std::string>& boneAliases(ModelId model) const;
    // What players passed during the last update(): events and end
    // events ("end"), each instance's in order.
    struct PlayerEventHit { InstanceId instance; int state; std::string key; std::string name; bool end; };
    // The hits of the last update(), as described above.
    const std::vector<PlayerEventHit>& playerEvents() const { return m_playerEvents; }
    // Animation events (khy/AnimEvents.h) on a model's clip: `name` at
    // `seconds` into clip `clip`, for every instance that plays it.
    // clearClipEvents(model, -1) removes all of the model's.
    void addClipEvent(ModelId model, int clip, float seconds, const std::string& name);
    // Removes the events on one clip, or all of the model's clips with -1.
    void clearClipEvents(ModelId model, int clip = -1);
    // What playing clips passed during the last update(), each
    // instance's in time order (once per pass: a looping clip every cycle;
    // events at 0 on the first update after playAnimation()).
    struct ClipEventHit { InstanceId instance; int clip; std::string name; };
    // The clip events of the last update(), as described above.
    const std::vector<ClipEventHit>& clipEvents() const { return m_clipEvents; }
    // Local (parent-relative) transform of every bone, starting at the rest
    // pose. Edit and the next frame is skinned from it. Ignored while an
    // animation is playing or a world override is set.
    std::vector<glm::mat4>* boneLocals(InstanceId instance);
    // Model-space transform of each bone, for effects or a ragdoll to read.
    std::vector<glm::mat4> boneWorld(InstanceId instance) const;
    // Drive the skeleton from outside (e.g. physics) with model-space bone
    // transforms; empty vector clears the override. The clip keeps
    // advancing boneLocals() underneath, so a blend from the override back
    // to the animation (a ragdoll standing up) sees it play.
    void setBoneWorldOverride(InstanceId instance, std::vector<glm::mat4> world);
    // True while setBoneWorldOverride drives this instance's skeleton.
    bool hasBoneWorldOverride(InstanceId instance) const;
    // Task 177, a limb cut off (khy/BoneCut.h): each bone in `bones` is drawn with everything under it shrunk to its
    // joint, the skin closing into the stump; after clips, pose modifiers and ragdolls, just before skinning.
    // boneWorld() and attached items still see the whole skeleton. Empty puts every limb back.
    void setBoneCut(InstanceId instance, std::vector<int> bones);
    // The bones cut off (setBoneCut).
    std::vector<int> boneCut(InstanceId instance) const;
    // Task 177, the loose piece: only `bone`'s branch is drawn, everything else shrunk to its joint (a second copy of
    // the body, falling on its own). -1 draws the whole body again.
    void setBoneKeep(InstanceId instance, int bone);
    // Model-space bones as the clip (or boneLocals) has them, under any world
    // override: what a powered ragdoll's muscles aim for (task 196). Without
    // an override the same as boneWorld() before the pose modifier.
    std::vector<glm::mat4> animatedBoneWorld(InstanceId instance) const;
    // A procedural layer on top of the clip (khy/ProceduralAnim.h: look-at,
    // foot placement, ...): called in update() with the pose the clip (or
    // boneLocals) gives, as model-space bone transforms, and the frame's dt;
    // what it leaves there is what's skinned and what boneWorld() returns.
    // Not called while a world override is set. nullptr removes it.
    using PoseModifier = std::function<void(std::vector<glm::mat4>& modelSpaceBones, float dt)>;
    // Sets a function that changes the pose of a copy every frame, after the clip.
    void setPoseModifier(InstanceId instance, PoseModifier modifier);
    // True when the copy has a pose modifier (setPoseModifier), so another one would replace it.
    bool hasPoseModifier(InstanceId instance) const;
    // Runs the copy's pose modifier again now, with no time passing: a tool that changed what the modifier reads (the
    // editor's Weapon Styles view) shows it while the game is paused, when update() doesn't run.
    void reposeNow(InstanceId instance);
    // Split screen: the pose modifier shows only in these views (bit i = view i of Application::views()); every other
    // view draws the copy as its clip poses it, without the modifier. A first-person body folds its head away in its
    // owner's view only (khy::FirstPersonBody), and the other players see the whole body, head and all (Chaos Buddies
    // 1.29). ~0u (the default) = every view; with one view it changes nothing. The other views' copy is a twin the
    // module keeps in step (place, tint, shown, texture) and skins as well, so it costs one more skinning while the
    // screen is split.
    void setModifierViews(InstanceId instance, uint32_t views);
    // The shadow from the pose before the modifier (Kees 2026-12-15: in first person "the shadows without the head"):
    // while on, the copy is drawn in the views with its modifier (the folded head) but casts no shadow, and a twin posed
    // as the clip has it (head and all) casts the shadow and is drawn in no view. One more skinning while on. Off (the
    // default): the copy casts its own shadow. In split screen (setModifierViews) the split's twin does both jobs.
    void setShadowFromUnmodified(InstanceId instance, bool on);
    // The views the copy is drawn in now (bit i = view i): ~0u unless setModifierViews splits it.
    uint32_t drawnInViews(InstanceId instance) const;
    // Where setModifierViews draws a copy and its twin (bit i = view i; twin 0: the twin is hidden).
    struct ViewSplit {
        uint32_t copy = ~0u, twin = 0u; // the views each is drawn in
    };
    // How setModifierViews splits the drawing: the copy, with its modifier, in `copy`; its twin, posed without it, in
    // `twin`. Split only with more than one view and a pose the modifier made (`posed`: not a ragdoll's override);
    // otherwise the copy is drawn everywhere.
    static ViewSplit splitViews(uint32_t modifierViews, size_t viewCount, bool posed);
    // Jiggle on the skin itself (khy::JiggleSkin::offsets()): displaces
    // skinned vertices near each zone after skinning. Empty clears.
    void setSkinJiggle(InstanceId instance, std::vector<SkinJiggleOffset> zones);

    // Draw a (non-skinned) instance from caller-supplied world-space
    // vertices instead of mesh + transform: one position/normal vector per
    // mesh part, in ModelData::meshes[i].vertices order. This is how a
    // physics-simulated prop is drawn (PhysicsModule::deformEmbedded moves
    // the vertices; UVs, materials and textures stay the model's own).
    // Uploaded once per frame in flight after each call; empty clears.
    // modelSpace: the vertices are in the model's own space instead, and
    // the instance's transform still places it (a dented car body that
    // keeps driving: upload only when a dent changes it, not every frame).
    void setDeformedVertices(InstanceId instance, const std::vector<std::vector<glm::vec3>>& positions,
                             const std::vector<std::vector<glm::vec3>>& normals, bool modelSpace = false);
    // True while setDeformedVertices replaces this instance's vertices.
    bool isDeformed(InstanceId instance) const;
    // Replace the geometry a deformed instance draws with, per mesh part
    // (e.g. a finer, unshared triangle soup for a breakable prop — see
    // khy::TriangleSoup). Materials stay the part's own; UVs come from
    // `vertices`. Afterwards setDeformedVertices() takes one position per
    // vertex given here. Clearing the deformation clears this too.
    void setDeformedTopology(InstanceId instance, const std::vector<std::vector<ModelVertex>>& vertices);

    // Lightmaps for still things (task 87, docs/LIGHTMAPS.md): draws this copy with its parts cut along a lightmap
    // atlas's seams (khy::lightmappedParts) and the baked mask in `maskFile` (khy::writeLightmaskPng): the live sun's
    // shadow on it is never lighter than the baked one, and its sky light is the baked share of the sky. Its shadow map
    // and live lamps stay as they were, so moving things still shade it. One part per model mesh part, in order; a
    // model with skinned parts (it moves) or a mask that won't load is refused (false). The copy is then drawn on its
    // own (no instancing, no levels of detail) and counts as deformed in model space: setDeformedVertices with
    // nothing, or clearLightmap, takes it back to the model's own mesh.
    bool setLightmap(InstanceId instance, const std::vector<LightmappedPart>& parts, const std::string& maskFile);
    // Back to the model's own mesh and live light only (as setDeformedVertices with nothing).
    void clearLightmap(InstanceId instance);
    // The mask file it is drawn with ("" when none).
    std::string lightmapOf(InstanceId instance) const;
    // What bakeLightmaps bakes, and where to.
    struct LightmapBakeRequest {
        std::string maskFile;                // e.g. "lightmaps/park.png", beside the level
        glm::vec3 sunDirection{ 0.3f, 1.0f, 0.2f };
        LightmapLayoutOptions layout;
        LightmapBakeOptions bake;
        int dilate = 4;                      // texels the light spreads into each chart's padding
        // Load the mask baked before instead of baking (a shipped level): the same copies in the same order and
        // places, and the same layout options (the unwrap comes out the same every time).
        bool reuse = false;
    };
    // Bakes one atlas for all of `instances` (still models, each where it stands now) and draws them with it: the
    // lightmap meshes, the unwrap, the mask (sun from `sunDirection`, toward the sun), dilation, the PNG in `maskFile`,
    // then setLightmap on each. Returns "" or what went wrong.
    std::string bakeLightmaps(const std::vector<InstanceId>& instances, const LightmapBakeRequest& request);
    // The copies a lightmap suits, in id order (the editor's Bake button): shown, no skinned parts, no cut-out or
    // see-through materials (leaves, glass), not toon, not deformed by anything but a lightmap. Whether one moves is
    // the game's to know: a prop a body carries is in the list too.
    std::vector<InstanceId> stillInstances() const;

    // Blend shapes (ENG-F25, docs/FACIAL_ANIMATION.md): the weight of every morph target called
    // `name`, on every skinned part of this instance that has one (glTF morph targets, 0 = rest,
    // 1 = fully applied, more or less is allowed). The parts are morphed first and then skinned, so
    // a face morphs and moves with its bones. Static (unskinned) parts are not morphed.
    std::vector<std::string> morphNames(InstanceId instance) const;
    void setMorphWeights(InstanceId instance, const std::map<std::string, float>& byName); // replaces all
    // Sets one morph target's weight and keeps the others.
    void setMorphWeight(InstanceId instance, const std::string& name, float weight);
    // Every morph target's weight now, by name.
    std::map<std::string, float> morphWeights(InstanceId instance) const;
    // The instance's facial animation (khy/FaceRig.h), made on first use and bound to its morph
    // targets. Once it exists it owns the weights: it is updated every frame and its result applied.
    FaceRig& face(InstanceId instance);
    // True once face() has made the instance's FaceRig.
    bool hasFace(InstanceId instance) const;

    // Crowds: shared poses (ENG-F73, docs/AI.md "Crowds"). A skinned
    // instance that shares its pose plays its looping clip as one of
    // kPoseCopies copies of that clip (which one comes from its id, so
    // neighbours aren't in step). Each copy is skinned once, and every
    // instance on it is drawn with it: one instanced draw per mesh part,
    // level of detail, texture and overlay (shadows too) instead of a
    // skinning dispatch and draws each. Clip events still fire per instance.
    // While it shares, its own pose isn't worked out (boneWorld() returns its
    // copy's). It plays on its own again while it has no looping clip, a
    // world override, a pose modifier, blend shapes, a face, toon or deformed
    // vertices, or after boneLocals() was asked for.
    void setSharedPose(InstanceId instance, bool shared);
    // True while it is drawn from a shared copy.
    bool sharesPose(InstanceId instance) const;
    static constexpr int kPoseCopies = 8;
    // The draw frame (G598): one step a frame, whether or not the shadow pass ran. The shadow pass (first in a frame,
    // when shadows are on) steps it and says so; the first view steps it only when the shadow pass did not.
    static void frameAtShadows(uint64_t& frame, bool& moved) {
        ++frame;
        moved = true;
    }
    // The first view's half of frameAtShadows.
    static void frameAtView(uint64_t& frame, bool& moved) {
        if (!moved) ++frame;
        moved = false;
    }
    size_t poseCopies() const { return m_leaders.size(); }           // copies alive
    size_t sharedDrawnLastFrame() const { return m_sharedDrawn; }    // instances drawn from them, main view

    // Automatic levels of detail (ENG-F62, docs/LOD.md, khy/LodChain.h): a part with many triangles gets simpler index
    // lists over its own vertices, and each instance draws the one that suits how big it is on screen (with hysteresis,
    // so nothing flickers on a line). Static and skinned parts alike. On by default (graphics.autoLod, KHY_LOD=0 turns it
    // off); the bias > 1 keeps detail to greater distances, < 1 drops it sooner (graphics.lodBias).
    void setAutoLod(bool on) { m_autoLod = on; }
    // Whether automatic levels of detail are on.
    bool autoLod() const { return m_autoLod; }
    // Sets the bias above (> 1 keeps detail further away, < 1 drops it sooner).
    void setLodBias(float bias) {
        m_lodBias = bias;
        m_lodBiasNow = busySceneLodBias(m_lodBias, m_instances.size(), m_lodBusyCopies);
    }
    // How strongly levels of detail lean toward the cheaper ones.
    float lodBias() const { return m_lodBias; }
    // Task 194b: the bias levels are picked with this frame: lodBias, less in a scene with more than
    // graphics.lodBusyCopies copies (khy::busySceneLodBias). 0 copies limit = off.
    float lodBiasNow() const { return m_lodBiasNow; }
    // Sets graphics.lodBusyCopies: above this many copies the bias drops (0 = off).
    void setLodBusyCopies(int copies) {
        m_lodBusyCopies = copies;
        m_lodBiasNow = busySceneLodBias(m_lodBias, m_instances.size(), m_lodBusyCopies);
    }
    // How many extra copies are kept busy for levels of detail.
    int lodBusyCopies() const { return m_lodBusyCopies; }
    // Cross-fades (docs/LOD.md "Cross-fades"): an instance that changes level is drawn at both for this many seconds,
    // the new level dithered in over the old (graphics.lodFade; 0, the default, switches at once). The first view only; the
    // shadow passes switch at once.
    void setLodFade(float seconds) { m_lodFade = std::max(0.0f, seconds); }
    // The cross-fade time in seconds (0 = switch at once).
    float lodFade() const { return m_lodFade; }
    // Instances in the middle of a cross-fade now.
    size_t lodFadingNow() const { return m_fading.size(); }
    // Impostors (docs/LOD.md "Impostors", khy/Impostor.h): a rigid model with a baked impostor (khy_impostor) is drawn
    // as one card once it fills less than impostorSize of the view's height (0.02: about 20 pixels on a 1080p
    // screen), cross-fading into it like any level. Looked for by the model's file name in these folders, then beside
    // the model. graphics.impostors (on) / KHY_IMPOSTORS=0 turn them off.
    void addImpostorFolder(const std::filesystem::path& dir) { m_impostorDirs.push_back(dir); }
    // Turns impostor cards on or off (graphics.impostors).
    void setImpostors(bool on) { m_impostors = on; }
    // Whether impostor cards are on.
    bool impostors() const { return m_impostors; }
    // G894: a card blends the three baked views nearest the camera's direction (each read where the card's point falls
    // on it) instead of showing the nearest one, so it no longer jumps between views as the camera circles. Three
    // texture reads instead of one. On by default; KHY_IMPOSTOR_BLEND=0 is the nearest view (for A/B runs).
    void setImpostorBlend(bool on) { m_impostorBlend = on; }
    // Whether impostor cards blend three views.
    bool impostorBlend() const { return m_impostorBlend; }
    // G894: GPU memory the impostor atlases may take, in MB (0: no limit, the default; KHY_IMPOSTOR_BUDGET_MB=<mb> for
    // runs). A model whose card would go over it keeps its mesh levels, and the log says which. Set before models load.
    void setImpostorBudgetMb(float mb) { m_impostorBudgetMb = std::max(0.0f, mb); }
    // The impostor atlas budget in MB (0: none).
    float impostorBudgetMb() const { return m_impostorBudgetMb; }
    // MB the impostor atlases loaded so far take (colour and normal pictures, with their mips).
    float impostorMemoryMb() const { return static_cast<float>(m_impostorBytes / (1024.0 * 1024.0)); }
    // Below this fraction of the view's height a copy turns into its card (0.001 to 0.2).
    void setImpostorSize(float fractionOfViewHeight) { m_impostorSize = std::clamp(fractionOfViewHeight, 0.001f, 0.2f); }
    // The level number an impostor is drawn at (lodOf() says this for an instance shown as a card).
    int impostorLevel() const { return static_cast<int>(m_lodSwitch.size()) + 1; }
    // True when the model has a baked impostor card.
    bool hasImpostor(ModelId model) const;
    // The editor's LOD panel (task 125): one model's levels. Triangles at full detail and at each level (a part with
    // nothing coarser counts in full), whether it has a card, and from how far away a copy at its own size uses each
    // level, then the card, with the view that drew last and the bias now (no cross-fade margin). built: the levels
    // exist; they are made the first time a copy is small enough to want one, or by buildLods.
    struct ModelLods {
        bool built = false, card = false;
        size_t full = 0;
        std::vector<size_t> levels;    // triangles at level 1, 2, ...
        std::vector<float> fromMetres; // where each level starts, then the card (when it has one)
    };
    // The model's levels as above (empty for an unknown model).
    ModelLods modelLods(ModelId model) const;
    // Makes the model's levels (and looks for its card) now.
    void buildLods(ModelId model);
    // Looks for the model's card again, after khy_impostor or the LOD panel baked one. True when it has one now.
    bool findImpostorAgain(ModelId model);
    // Copies drawn as impostor cards last frame.
    size_t impostorsLastFrame() const { return m_impostorsDrawn; }
    // Last frame: instances drawn below full detail, and the triangles that saved.
    size_t lodInstancesLastFrame() const { return m_lodInstances; }
    // Last frame: the triangles not drawn because copies were below full detail.
    size_t lodTrianglesSavedLastFrame() const { return m_lodSaved; }
    // The level of an instance now (0 = full detail). A copy the GPU culls has its level picked in the shader, so
    // this works it out the same way from the view that drew last (task 158-14: it used to stay where it was).
    int lodOf(InstanceId instance) const;
    // Every shown copy's level now, as lodOf (the editor's LOD panel, task 158-14): copies per level
    // (0 .. impostorLevel()), how many are below full, and the triangles that saves against drawing them in full.
    struct LodCensus {
        std::vector<size_t> perLevel;
        size_t shown = 0, simpler = 0, trianglesSaved = 0;
        size_t noLevels = 0; // of the copies at full detail: ones whose model has no levels at all (too small, or its simplify kept the full mesh) and no card
    };
    // Counts the copies at each level of detail.
    LodCensus lodCensus() const;
    // Task 194b round 2: what the levels can do for the scene, for benches (GPU culling picks levels on the GPU, so
    // the per-frame counts above miss those copies). Copies and their triangles at full detail; at the coarsest level
    // their model has (built so far); how many models got levels, how many tried and kept their full mesh, and the
    // bias levels are picked with now. Walks every copy: call it for a report, not every frame.
    struct LodReport {
        size_t copies = 0, copiesWithLevels = 0;
        uint64_t fullTriangles = 0, coarsestTriangles = 0;
        size_t models = 0, modelsWithLevels = 0, modelsKeptFull = 0, modelsSmall = 0;
        float biasNow = 1.0f;
    };
    // A report of the levels of detail in use.
    LodReport lodReport() const;

    // Draws every skinned instance's skeleton on top (depth test off).
    void setShowBones(bool show) { m_showBones = show; }
    // Whether skeletons are drawn on top (setShowBones).
    bool showBones() const { return m_showBones; }
    // Off: models' meshes are not drawn (to see the skeletons alone).
    void setShowMeshes(bool show) { m_showMeshes = show; }

    // How many copies there are.
    size_t instanceCount() const { return m_instances.size(); }
    // Every live instance, by id (the live editor's outliner, ED2), and what
    // the editor's inspector shows of one: its model's file ("" when made in
    // code), shown or not, its tint.
    std::vector<InstanceId> instanceIds() const;
    // The model's file ("" for a model made in code).
    std::string modelPath(ModelId model) const;
    // Whether the instance is shown (setVisible).
    bool instanceVisible(InstanceId instance) const;
    // Locked in the editor (task 40t): stays put and is not picked. Kept on the instance, so a model the game's C++
    // spawned (no saved key) can be locked too; for the session only, a keyed model's lock is also saved in the level.
    void setLocked(InstanceId instance, bool locked);
    // True when the instance is locked in the editor (setLocked).
    bool locked(InstanceId instance) const { return m_locked.count(instance) != 0; }
    // The instance's tint colour (white: none).
    glm::vec3 instanceTint(InstanceId instance) const;
    // A group (folder) the editor's scene tree files the instance under:
    // "Trees" or nested with slashes, "Town/Shop 3". Only a name, kept
    // beside the instances (no cost to drawing); "" takes it out. Games set
    // it in code (setGroup, Lua models.group) and the editor's "Put in group".
    void setGroup(InstanceId instance, std::string group);
    // The instance's group ("" for none).
    const std::string& group(InstanceId instance) const;
    // A name for one instance ("Big oak"; "" takes it off): the editor's Scene tree shows it instead of the file's name.
    void setName(InstanceId instance, std::string name);
    // The instance's name ("" for none).
    const std::string& name(InstanceId instance) const;
    // Every instance whose group is `group` or inside it ("Town" holds "Town/Shop 3").
    std::vector<InstanceId> inGroup(const std::string& group) const;
    // The module whose code spawned it ("ShowcaseModule"), so the editor can
    // say who made a model no script placed. Dev builds only ("" otherwise,
    // and for one spawned outside any module call).
    const char* spawnedBy(InstanceId instance) const;
    // An instance's box in the world: its model's bounds moved by its
    // transform (the bind pose for skinned ones, so a limb in motion can
    // reach past it). False for an unknown instance. The editor picks and
    // frames with it.
    bool instanceBounds(InstanceId instance, glm::vec3& lo, glm::vec3& hi) const;
    // Where a world ray first meets the instance's triangles (either face): a skinned one in its pose now (boneWorld),
    // not its bind pose, so a click past a character's arm, inside its box, is no hit. The distance along `direction`
    // (in its lengths), or a negative value for a miss or an unknown instance. A model with no triangles at all (an
    // empty) is met where the ray enters its box. The editor picks with it (tester 19 Dec: grass right behind the
    // player picked the player).
    float rayHit(InstanceId instance, const glm::vec3& origin, const glm::vec3& direction) const;
    // Draw calls the models made last frame.
    size_t drawCallsLastFrame() const { return m_drawCalls; }
    // Instances skipped last frame because they were outside the camera
    // frustum or hidden behind others (see render()), and of those the
    // hidden ones (occlusion culling, ENG-F13, khy/Occlusion.h).
    size_t culledLastFrame() const { return m_culled; }
    // Of those, the ones hidden behind others.
    size_t occludedLastFrame() const { return m_occluded; }
    // Instances drawn through instancing last frame (N copies of one
    // model = one draw per mesh part), and toggling it (A/B comparisons).
    size_t instancedLastFrame() const { return m_instancedCount; }
    // Ray tracing (ENG-F02): every visible instance, in the colour each part
    // mostly shows (its texture's dominant colour as the mesh uses it, times
    // the material's), its skinned parts refitted each frame from their
    // skinned vertices. Classic: every triangle. KHY: stand-ins rays can
    // afford, about a tenth of the triangles (meshoptimizer) over the same
    // vertices, so a character's reflection still moves as it does.
    void addToRayScene(RayScene& scene, std::vector<RayMaterial>& materials, const RaySceneContext& context) override;

    // Turns drawing many copies in one call on or off.
    void setInstancingEnabled(bool on) { m_instancing = on; }
    // GPU culling (docs/OPTIMIZATION.md #58): the GPU tests every rigid copy
    // against each view and shadow cascade and picks its level of detail;
    // the CPU only sends one indirect draw per model part. -1 (default, or
    // KHY_GPU_CULLING unset): on from kGpuCullingFrom such copies; 0 off; 1 on.
    static constexpr uint32_t kGpuCullingFrom = 4096;
    // Sets how culling is done on the GPU (0 is off).
    void setGpuCulling(int mode) { m_gpuCullMode = mode; }
    // True when culling is running on the GPU.
    bool gpuCullingActive() const { return m_gpuCulling; }
    // PF7: GPU occlusion (with GPU culling, one view): the copies seen last frame are drawn into a depth of their
    // own first, and every other copy behind it is skipped; nothing that shows is ever skipped. Off by default
    // (KHY_GPU_OCCLUSION=1 on) until the PC's numbers are in.
    void setGpuOcclusion(bool on) { m_gpuOcclusion = on; }
    // Whether GPU occlusion is on.
    bool gpuOcclusion() const { return m_gpuOcclusion; }
    // Task 148c: the depth prepass for the GPU-culled copies (off by default; KHY_DEPTH_PREPASS=1 on).
    // Active only with GPU culling and the prepass shaders in the game's shader list.
    void setDepthPrepass(bool on) { m_depthPrepass = on; }
    // Whether the depth prepass is asked for.
    bool depthPrepass() const { return m_depthPrepass; }
    // True when the prepass really runs (asked for, its shaders loaded, GPU culling on).
    bool depthPrepassActive() const { return m_depthPrepass && m_prepassPipeline && m_gpuCulling; }
    // Task 148c: a point light's shadow faces walk only the copies within its reach (on; KHY_POINT_SHADOW_CULL=0
    // off, every face walks every copy). Same picture either way; off only to measure.
    void setPointShadowCull(bool on) { m_pointCull = on; }
    // Whether point shadow faces walk only the copies in reach.
    bool pointShadowCull() const { return m_pointCull; }
    // Whether instancing is on.
    bool instancingEnabled() const { return m_instancing; }

private:
    // renderShadow's work for one view and cascade or light face, culled by the light's frustum.
    void renderShadowPass(const ShadowRenderContext& ctx);
    void renderView(const RenderContext& ctx); // render() for one view, once the copies not in it sit out
    void syncTwins();                                   // setModifierViews: twins in step, each copy's views set
    std::vector<InstanceId> m_viewLimited;              // copies with setModifierViews
    // textureSet = this material's set 2 (surfaceSetFor); albedo = it has an
    // albedo texture (a texture override replaces only those).
    // cutout: ModelMaterial::alphaTest, so the shadow pass tests the albedo's alpha too.
    // feedback: texture streaming's slot for its maps (ENG-F61; model.frag's keep.w), 0 = none.
    struct GpuMaterial { glm::vec3 color; float metallic, roughness; rhi::BindGroup textureSet{}; bool albedo = false; bool cutout = false; uint32_t feedback = 0; glm::vec3 emissive{0.0f}; bool opaque = false; };
    // The push constants' emissive: the glow, and w = 1 for an opaque material
    // (ModelMaterial::opaque: model.frag cuts nothing out by the albedo's alpha).
    static glm::vec4 glowPush(const GpuMaterial& mat) { return glm::vec4(mat.emissive, mat.opaque ? 1.0f : 0.0f); }
    // skinBind: a skinned part's bind vertices for engine/shaders/skin.comp
    // (packSkinBind), uploaded once; null on the CPU skinning path.
    // One level of detail of a part: a simpler index list over the part's own vertices.
    struct GpuLod {
        std::unique_ptr<rhi::Buffer> indices;
        uint32_t count = 0;
    };
    // One part of a model on the GPU: its mesh, material, whether it is skinned, and its levels of detail.
    struct GpuMesh {
        std::unique_ptr<Mesh> mesh;
        uint32_t material = 0;
        bool skinned = false;
        uint32_t meshIndex = 0;
        std::unique_ptr<rhi::Buffer> skinBind;
        // Levels of detail (ensureLods): lods are the distinct lists, lodSlots[i] is the one the model's level i + 1
        // draws (an index into lods; -1 = this part has nothing coarser for that level and draws in full).
        std::vector<GpuLod> lods;
        std::vector<int> lodSlots;
    };
    // A loaded model: its data, GPU parts and materials, clip events, animation set and level of detail state.
    struct LoadedModel {
        ModelData data;
        std::vector<ModelMaterial> fileMaterials; // as loaded, before material overrides (fileMaterial)
        std::string key;                          // the load key (path)
        std::vector<GpuMesh> meshes;
        std::vector<GpuMaterial> materials;
        std::vector<std::vector<AnimEvent>> clipEvents; // per clip (addClipEvent), seconds
        std::shared_ptr<AnimationSet> animSet;          // animationSet(): made on first use
        std::unordered_map<std::string, std::string> boneAliases; // setBoneAliases
        std::shared_ptr<const FootFloor> footFloor;    // the feet's floors (made when an instance first needs them)
        bool lodsBuilt = false; // ensureLods has run (the first time an instance was small enough to want a level)
        bool anyLod = false;    // some part got a level, or there is an impostor
        // A baked impostor (ensureLods looks): its atlas as a set-2 surface (colour, normals), where it sits.
        struct Impostor {
            rhi::BindGroup set{};
            glm::vec3 centre{ 0.0f };
            float radius = 0.0f;
            int frames = 0;
            bool depth = false; // baked with depth (G894): the blended card reads each view with parallax
        };
        std::unique_ptr<Impostor> impostor;
        std::vector<float> lodSwitch; // with an impostor: the model-wide switch sizes and the card's
    };
    // One skinned part's vertices for an instance: one vertex buffer per frame in flight, the indices and the CPU copy.
    struct SkinnedBuffers {
        std::unique_ptr<rhi::Buffer> vertices[Renderer::kMaxFramesInFlight];
        std::unique_ptr<rhi::Buffer> indices;
        std::vector<Vertex> cpu;
        uint32_t indexCount = 0;
        rhi::BindGroup skinSets[Renderer::kMaxFramesInFlight] = {}; // GPU skinning: skin.comp's set per frame slot
    };
    // Blend shapes of one skinned part of an instance: its vertices at the current weights, and (GPU
    // skinning) its own bind buffer per frame slot for skin.comp to read instead of the model's shared one.
    struct MorphPart {
        std::vector<ModelVertex> vertices;       // the morphed bind vertices (when `active`)
        uint64_t computed = 0;                   // the instance's morphVersion they are for
        bool active = false;                     // any weight not zero on this part
        std::unique_ptr<rhi::Buffer> bind[Renderer::kMaxFramesInFlight];
        uint64_t uploaded[Renderer::kMaxFramesInFlight] = {};
        bool useBind[Renderer::kMaxFramesInFlight] = {}; // skin.comp reads bind[slot], not the model's
    };
    // GPU skinning (ENG-G08): an instance's skin.comp descriptor sets come
    // from its own pool; its skin matrices and jiggle zones (packSkinData)
    // go up each frame into that frame slot's data buffer, which grows when
    // they no longer fit. Retired with the instance (frames in flight).
    struct GpuSkinState {
        rhi::Device* gpu = nullptr;
        std::vector<rhi::BindGroup> groups; // every part's skin.comp sets, released with the state
        std::unique_ptr<rhi::Buffer> data[Renderer::kMaxFramesInFlight];
        size_t capacity[Renderer::kMaxFramesInFlight] = {}; // vec4s each data buffer holds
        std::vector<glm::vec4> packed;                        // this frame's packSkinData
        GpuSkinState() = default;
        GpuSkinState(const GpuSkinState&) = delete;
        GpuSkinState& operator=(const GpuSkinState&) = delete;
        ~GpuSkinState();
    };
    // setLightmap's masks, by file: loaded once, replaced when baked again (bakeLightmaps).
    struct LightmapTexture {
        rhi::Device* gpu = nullptr;
        std::unique_ptr<Texture> texture;
        rhi::BindGroup set{};
        ~LightmapTexture();
    };
    std::unordered_map<std::string, std::shared_ptr<LightmapTexture>> m_lightmaps;
    // The mask's set for `file`, loaded on first use; reload: read it again (frames in flight keep the old one).
    rhi::BindGroup lightmapSetFor(const std::string& file, bool reload);
    // One copy of a model in the world: its place, look, pose, clip and skinning state.
    struct Instance {
        InstanceId id = 0;
        ModelId model = 0;
        glm::mat4 transform{1.0f};
        glm::mat4 prevTransform{1.0f}; // where it was last frame (frameStart), for motion vectors (ENG-F14)
        glm::vec3 tint{1.0f};
        std::vector<std::optional<glm::vec3>> materialColors; // setMaterialColor, per material; empty: the materials' own
        std::vector<float> materialAlphas; // setMaterialAlpha, per material; empty: all solid
        std::vector<rhi::BindGroup> materialTextures;    // setMaterialTexture, per material; empty: the materials' own
        std::vector<std::string> materialTexturePaths;   // the files of materialTextures
        Paint paint;                                     // setPaint
        bool hasAlphaParts = false;        // some material under 1: that copy is drawn on its own, those parts blended
        float sway = 0.0f; // setSway
        bool visible = true;    // drawn: the game wants it (wanted) and sight hasn't faded it to nothing (sightAlpha)
        bool wanted = true;     // setVisible
        bool seeThrough = true; // setSeeThrough
        uint32_t layers = 0;    // setLayers: its collision layers (0: none)
        bool overlay = true;
        rhi::BindGroup textureOverride{};
        std::string textureOverridePath;
        bool toon = false;  // setToon
        float opacity = 1.0f; // setOpacity
        float sightAlpha = 1.0f; // setSightOpacity
        // The camera fade (updateCameraFade): eased to Lighting::CameraCutout::inner's opacity while in the way.
        float camAlpha = 1.0f;
        bool camListed = false;  // in m_camFaded
        uint32_t camStamp = 0;   // m_camStamp of the last frame it was in the way
        float camWant = 1.0f;    // its opacity in the way: the fade's middle amount near the view's middle, the rim's further out
        bool camCircle = false;  // big (over 1.5 m across): faded in the screen's circle only, the rest solid (model_main.glsl)
        float outline = 0.0f;
        // Shared poses (setSharedPose): a follower is drawn from its leader,
        // a hidden instance playing the clip for every follower on it.
        bool sharePose = false;
        bool ownPose = false;      // boneLocals() was asked for: it keeps its own
        uint32_t leader = 0;       // InstanceId of its leader, 0 = its own pose
        bool isLeader = false;
        uint32_t followers = 0;    // leaders: how many follow it
        std::array<int32_t, 4> leaderKey{}; // leaders: model, clip, speed x 1000, copy
        uint64_t poseDrawn = ~0ull; // the pass (m_poseStamp) it was drawn instanced in
        // skinned only
        std::vector<glm::mat4> locals;
        bool feetAboveFloor = true; // setFeetAboveFloor
        float floorLift = 0.0f;     // how far that raised it last update
        std::vector<glm::mat4> worldOverride;
        std::vector<int> cutBones; // setBoneCut (task 177)
        int keepBone = -1;         // setBoneKeep
        PoseModifier modifier;
        std::vector<glm::mat4> modified;   // the modifier's result this frame
        // setModifierViews: the views the modifier shows in, the pose before it (for the twin), the twin drawn in the
        // other views, and the views this copy is drawn in (render() and renderShadow() leave it out of the rest).
        uint32_t modifierViews = ~0u;
        std::vector<glm::mat4> unmodified;
        InstanceId twin = 0;
        bool isTwin = false;
        uint32_t drawViews = ~0u;
        bool shadowFromUnmodified = false; // setShadowFromUnmodified asked
        bool shadowTwin = false;           // ... and this frame the twin casts the shadow, the copy none (syncTwins)
        std::vector<SkinJiggleOffset> skinJiggle;
        std::vector<SkinnedBuffers> skinned; // one per skinned mesh of the model
        std::vector<SkinnedBuffers> deformed; // one per mesh part while setDeformedVertices is active
        bool deformedInModelSpace = false;    // setDeformedVertices(..., modelSpace): drawn with `transform`
        rhi::BindGroup lightmapSet{};         // setLightmap: the baked mask (set 3 while it is drawn), {} = none
        std::string lightmapFile;
        uint64_t deformVersion = 0;
        uint64_t deformUploaded[Renderer::kMaxFramesInFlight] = {};
        int clip = -1;
        float clipTime = 0.0f, clipSpeed = 1.0f;
        bool clipLoop = true;
        bool clipStarted = false; // playAnimation() since the last update: events at 0 fire
        std::shared_ptr<AnimationSet> animSet; // the set `player` plays (kept alive with it)
        std::shared_ptr<AnimPlayer> player;    // animPlayer(): poses the instance instead of `clip`
        uint64_t skinnedFrame = ~0ull;
        uint64_t batchedFrame = ~0ull; // drawn instanced in this view this frame (see render())
        mutable uint64_t occlusionPass = ~0ull; // the draw `occluded` was worked out for (ENG-F13)
        mutable bool occluded = false;
        std::shared_ptr<GpuSkinState> gpuSkin; // GPU skinning only (createGpuSkin)
        // Blend shapes (setMorphWeights): the weights, a version that bumps when they change, and the parts.
        std::map<std::string, float> morphByName;
        uint64_t morphVersion = 0; // 0 = never set: nothing to do
        std::vector<MorphPart> morphParts; // one per skinned part, once weights are set
        std::unique_ptr<FaceRig> face;
        unsigned faceVersion = ~0u;
        bool clipMorphed = false; // clips set its blend shape weights last frame
        int lod = 0; // level of detail now (updateLods); 0 = full
        int fadeFrom = -1;  // the level it is fading out of (first view), -1 when not fading
        float fade = 1.0f;  // how far the fade has gone, 0..1
        int mainLod = 0;    // its level in the first view (where fades happen)
        DrawSlot drawSlot;                // its place in m_drawGroups
        int32_t riggedSlot = -1;          // its place in m_rigged, -1 if not there
        uint64_t movedEpoch = ~0ull;      // m_moveEpoch when it was last put on m_moved
        uint64_t shadowBatched = ~0ull;   // drawn instanced in this shadow pass (m_shadowStamp)
        int32_t gpuSlot = -1;             // its slot in m_gpuSlots (GPU culling)
    };
    // How opaque one material of this copy is drawn (setMaterialAlpha)
    static float partAlphaOf(const Instance& inst, uint32_t material) {
        return material < inst.materialAlphas.size() ? inst.materialAlphas[material] : 1.0f;
    }
    int m_partMode = 0; // drawInstanceParts: 0 every material, 1 only the solid ones, 2 only the blended ones (setMaterialAlpha)
    // The base colour this copy draws a material with: its own (setMaterialColor) or the material's.
    static glm::vec3 baseColorOf(const Instance& inst, uint32_t material, const GpuMaterial& mat) {
        return material < inst.materialColors.size() && inst.materialColors[material] ? *inst.materialColors[material] : mat.color;
    }
    // keep.xy for a copy: its LOD keep range, marked when the see-through circle must leave it whole (setSeeThrough).
    glm::vec2 keepOf(const Instance& inst, glm::vec2 keep) const;
    bool mayHide(const Instance& inst) const; // on a see-through layer, not a character, not held
    uint32_t m_seeThroughLayers = 0;          // Lighting::seeThroughLayers as of frameStart
    // The camera fade (Lighting::seeThroughBlend, Kees 2026-12-06 G117): the copies between the camera and the player
    // (a cone from the camera to the see-through circle round the player) are blended whole after everything opaque,
    // eased in and out; never characters or what they hold. All layers when the see-through takes all of them.
    void updateCameraFade(const glm::vec3& eye, const glm::mat4& proj, int own = -1); // own: the view's cutout (G614), -1 nearest
    // True when the camera fade may fade this instance (it is in a fading layer).
    bool mayFade(const Instance& inst) const;
    // How opaque the instance is drawn: its own opacity and the camera fade's.
    float shownOpacity(const Instance& inst) const { return std::min({ inst.opacity, inst.camAlpha, inst.sightAlpha }); }
    std::vector<InstanceId> m_camFaded;
    uint32_t m_camStamp = 0;
    float m_camFadeDt = 0.0f; // the last update's dt
    // An instance's level now: its own (picked on the CPU), or for a GPU-culled copy worked out as the shader
    // picks it from the last view (m_lodEye). lodOf and lodCensus.
    int lodNow(const Instance& inst) const;
    // Per-instance data for the instanced pipelines (binding 1). keep: the dither
    // range of a cross-fade (khy::lodFadeKeep; x, y; z, w unused).
    struct InstanceGpu { glm::mat4 model; glm::vec4 tint; glm::vec4 keep; };
    // A run of instances sharing model + texture + overlay: one draw per
    // mesh part. Built each frame after culling.
    struct Batch { ModelId model; rhi::BindGroup textureOverride; bool overlay; int lod; uint32_t first, count; bool fadingOut = false; };
    // eye set (camera passes): instances in each batch and the batches
    // themselves come out nearest first (khy/DrawOrder.h).
    void recordInstancedMotion(const Renderer::ObjectMotionPass& pass);
    // Shared poses: followers grouped by leader, level, texture and overlay;
    // their InstanceGpu appended to `data`. One stamp (m_poseStamp) per call.
    struct PoseBatch { uint32_t leader; ModelId model; rhi::BindGroup textureOverride; bool overlay; int lod; uint32_t first, count; };
    // Groups the visible followers of shared poses into batches by leader, level, texture and overlay.
    void buildPoseBatches(const struct Frustum& f, std::vector<PoseBatch>& out, std::vector<InstanceGpu>& data, bool cameraView);
    // Picks which leader a copy follows now (a looping clip and nothing needing its own pose), or none.
    void reassignPose(InstanceId id, Instance& inst);
    // The hidden leader that plays `clip` at `speed` for followers of `model` (copy picks one of several), made when missing.
    uint32_t leaderFor(ModelId model, int clip, float speed, int copy);
    // The skinned vertices an instance is drawn with: its leader's while it follows one.
    SkinnedBuffers& drawnSkin(Instance& inst, size_t part);
    std::map<std::array<int32_t, 4>, uint32_t> m_leaders;
    std::vector<PoseBatch> m_poseBatches;
    std::vector<std::pair<std::array<uint64_t, 4>, Instance*>> m_poseScratch;
    uint64_t m_poseStamp = 0;
    size_t m_sharedDrawn = 0;
    // fades: also draw the levels cross-fading instances leave (the first view).
    void buildBatches(const struct Frustum& f, std::vector<Batch>& out, std::vector<InstanceGpu>& data, bool markDrawn,
                      const glm::vec3* eye = nullptr, bool fades = false);
    // Uploads the per-copy data of pass `pass` into that pass's buffer for this frame slot (grown when it is too small).
    void uploadInstances(int pass, uint32_t frameIndex, const std::vector<InstanceGpu>& data);
    std::vector<Instance*> m_singles; // render(): this view's non-instanced draws, reused
    // render(): this view's see-through copies and their level, drawn in renderTranslucent (empty without m_fadePipeline).
    std::vector<std::pair<Instance*, int>> m_seeThroughDraws;
    // One copy's parts with `pipe` (bound, with its sets): outline > 0 is the outline pass; lod the level; keep the
    // cross-fade's pixels (khy::lodFadeKeep). `bound` is the material set bound now (kept across calls).
    void drawInstanceParts(const RenderContext& ctx, Instance& inst, Pipeline& pipe, float outline, int lod, glm::vec2 keep,
                           rhi::BindGroup& bound);
    // Instances by model, texture override and overlay, kept between frames
    // (khy/DrawGroups.h, docs/OPTIMIZATION.md #56); buildBatches only walks them.
    DrawGroups<Instance> m_drawGroups;
    // The draw group a copy belongs in: its model, texture override and overlay.
    DrawGroupKey drawKey(const Instance& inst) const;
    // What the draw groups keep for an instance: its world bounds, whether it
    // is shown, and whether those bounds can't be trusted (skinned, deformed
    // or ragdolled: mightBeVisible() decides those in full).
    // kDrawGpu: a rigid copy the GPU culling path draws when it is on.
    enum DrawFlag : uint8_t { kDrawShown = 1, kDrawLoose = 2, kDrawGpu = 4 };
    // Updates what the draw groups keep for a copy (bounds and flags) after it changed.
    void refreshDrawEntry(Instance& inst);
    // GPU culling (docs/OPTIMIZATION.md #58): every instance's slot, kept up
    // to date by refreshDrawEntry and the setters; the culler's groups and
    // draws, made again when a group changes size or a model gets levels.
    void syncGpuSlot(Instance& inst);
    // Makes the GPU culler's groups and draws again: one draw per group, level and model part.
    void rebuildGpuLayout();
    // Redoes the boxes of the draw groups whose copies changed, and which levels each group can be drawn at this frame.
    void gatherGpuGroups(const LodLimits& limits, const glm::vec3& eye, bool lodOn);
    // The GPU-culled meshes in one vertex and one index buffer (khy/GeometryArena.h: copied there on the GPU,
    // appended as models and levels come): a pass binds them once, and runs of draws with the same material are
    // one multi-draw call.
    using Arena = GeometryArena<std::shared_ptr<rhi::Buffer>, rhi::BufferRef>;
    std::unique_ptr<Arena> m_arena;
    bool placeInArena(ModelId model, uint32_t part, const GpuMesh& gm); // false: drawn from its own buffers
    // Records the pending copies of meshes into the geometry arena, then retires the old buffers.
    void recordArenaCopies(rhi::CommandList& list);
    bool m_arenaOn = true;    // KHY_GPU_ARENA=0: each mesh bound for its own draw
    bool m_multiDraw = false; // the device draws several indirect commands per call
    // Turns GPU culling on or off for this frame and records the culler's work for every pass.
    void recordGpuCulling(rhi::CommandList& list);
    // The instanced draws the GPU wrote for `pass` (view * (1 + cascades) +
    // 0 for the camera, 1 + c for cascade c). False: nothing was drawn.
    // camera: the pipeline a camera pass draws with instead of m_instancedPipeline (the depth prepass, or the
    // shaded pass after it); prepass: depth only, left out of the draw counts.
    bool drawGpuCulled(rhi::CommandList& list, uint32_t pass, bool shadow, const glm::mat4* lightViewProj,
                       Pipeline* camera = nullptr, bool prepass = false);
    // One of the GPU culler's draws: a model part at a level, its texture, overlay, draw group and whether it is in the arena.
    struct GpuDrawRef { ModelId model; uint32_t part; int lod; rhi::BindGroup textureOverride; bool overlay; uint32_t group; bool arena; };
    // Per draw group, made each frame GPU culling is on (recordGpuCulling): the box round its GPU-drawn copies
    // and the levels they can be at. A pass records only the draws of groups whose box it sees, at those levels;
    // the rest would be empty indirect draws (thousands, with the plane's world of every pack and the island).
    struct GpuGroupCull {
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };             // its copies' boxes
        glm::vec3 centreLo{ 0.0f }, centreHi{ 0.0f }; // and their centres (levels are picked from those)
        float rMin = 0.0f, rMax = 0.0f;
        bool any = false;     // a copy of it is drawn on the GPU
        uint32_t levels = 0;  // bit i: level i can be drawn this frame
    };
    std::vector<GpuGroupCull> m_gpuGroupCull;
    bool m_gpuGroupsStale = true;          // every group's box to redo (a new layout)
    std::vector<uint32_t> m_gpuGroupRedo;  // gatherGpuGroups: the groups redone this frame
    std::vector<uint8_t> m_gpuGroupMark;   // and which are in that list
    std::vector<std::array<glm::vec4, 6>> m_gpuPlanes; // each pass's frustum, as the culler got them
    // PF7: GPU occlusion of the first view's copies (setGpuOcclusion, KHY_GPU_OCCLUSION; off by default for now).
    bool m_gpuOcclusion = false;
    std::unique_ptr<Pipeline> m_occluderPipeline, m_cutoutOccluderPipeline; // the casters' shaders, culling back faces
    bool m_drawingOccluders = false; // drawGpuCulled draws with them
    uint32_t m_gpuOccluderPass = ~0u; // the pass that holds the occluders, ~0u when occlusion is off
    std::vector<uint8_t> m_gpuGroupSeen;               // drawGpuCulled's: 0 not tested yet, 1 in its frustum, 2 not
    uint32_t m_gpuDrawsRecorded = 0, m_gpuDrawsSkipped = 0; // last frame, every pass
    bool m_gpuDrawSkip = true; // KHY_GPU_DRAW_SKIP=0 turns it off
    uint32_t m_gpuLogTick = 0;
    BackendPtr<GpuCuller> m_gpuCuller;
    void startGpuCuller(Application& app); // ModelModuleVulkan.cpp: when the device draws indirect with a first instance
    // Drops the GPU culler (the CPU culls again).
    void stopGpuCuller();
    GpuCullSlots m_gpuSlots;
    std::vector<GpuDrawRef> m_gpuDraws; // the culler's draws, in its order
    int m_gpuCullMode = -1;
    bool m_gpuCulling = false;      // this frame's views were culled on the GPU
    bool m_gpuLayoutDirty = true;
    uint32_t m_gpuEligible = 0;     // copies with kDrawGpu
    uint32_t m_gpuLevels = 1;
    // The draw groups' bounds test: true when `f` might see it.
    static bool drawCandidate(const struct Frustum& f, const glm::vec3& lo, const glm::vec3& hi, uint8_t flags);
    std::vector<std::vector<Instance*>> m_batchScratch;
    // A batch and the copies in it, kept between frames so building batches allocates nothing.
    struct BatchList { Batch batch; std::vector<Instance*> items; };
    std::vector<BatchList> m_batchLists; // reused: no allocation once grown
    std::vector<BatchList> m_fadeLists;  // the levels cross-fading instances leave (buildBatches), reused
    uint64_t m_shadowStamp = 0;          // one per renderShadow call
    // Task 148c: a point light's shadow faces test only the copies near it. Gathered once per light and frame
    // (pointCandidates: every copy whose box meets the light's reach, a cube of shadowRange round it), then each
    // of its six faces culls that short list instead of every copy in the world (the town: ~53,000 copies times
    // 24 faces was 10 ms of the frame's CPU). KHY_POINT_SHADOW_CULL=0: every face walks every copy (the old way).
    struct PointCandidate { Instance* inst; glm::vec3 lo, hi; uint32_t group; uint8_t flags; };
    // A point light's candidates and the frame they were gathered for.
    struct PointCandidates { uint64_t frame = ~0ull; std::vector<PointCandidate> list; };
    std::vector<PointCandidates> m_pointCandidates; // per Lighting::lights index
    bool m_pointCull = true;
    // The copies near point light `light` (box within its shadow range), gathered once per frame.
    const std::vector<PointCandidate>& pointCandidates(int light);
    // buildBatches for one face of a point light, over its candidates only.
    void buildPointBatches(const struct Frustum& f, const std::vector<PointCandidate>& near);
    std::vector<std::pair<uint64_t, Instance*>> m_pointBatchScratch;
    // Instances with bones, skinned parts or a face: the only ones the
    // per-frame animation, face, pose and skinning passes look at, so a world
    // of props costs them nothing (docs/OPTIMIZATION.md #56).
    std::vector<std::pair<InstanceId, Instance*>> m_rigged;
    // Adds a copy with bones, skinned parts or a face to the list the animation passes walk.
    void addRigged(InstanceId id, Instance& inst);
    // Takes it off that list.
    void dropRigged(Instance& inst);
    // Instances given a new transform this frame: frameStart() copies only
    // theirs into prevTransform (everyone else's already matches).
    std::vector<InstanceId> m_moved;
    uint64_t m_moveEpoch = 0; // one per frameStart
    uint64_t m_materialVersion = 0; // setGlow, setModelMaterial
    ModelMaterialOverrides m_materialOverrides; // setMaterialOverrides
    ModelFaceCuts m_faceCuts;                   // setFaceCuts
    std::function<std::string(const std::string&)> m_overrideName, m_overrideResolve;
    GpuMaterial gpuMaterial(const ModelMaterial& mat); // the draw values of a material
    void cutAndProbe(ModelData& data, const std::string& key); // add(): model_cuts.json and KHY_UV_PROBE
    uint64_t m_animEditsSeen = 0;   // watch::animEditsGeneration() last laid over the sets

    // The texture set for an image file, shared with every module through Application's texture cache.
    rhi::BindGroup textureSetFor(const std::string& path);
    // ENG-G03: model.frag's set 2 = albedo, normal, roughness and metallic
    // maps (an empty path = that map's 1x1 default). One set per distinct
    // combination, shared by every material that uses it.
    // `stream`: the maps stream (ENG-F61, models' own materials): the set is replaced
    // when one of them does, so only lm.materials may keep it.
    // Binding 4: the emissive map (never streamed; white when there is none).
    rhi::BindGroup surfaceSetFor(const std::string& albedo, const std::string& normal, const std::string& roughness,
                                  const std::string& metallic, bool stream = false, const std::string& emissive = "");
    // ENG-F61: a streamed texture changed; every set that binds it is made again.
    void textureReplaced(uint32_t id); // a TextureStreamer::Id
    // A streamed surface set: its key, the set, the streamed map ids, the fixed maps, emissive and feedback slot.
    struct StreamSurface {
        std::string key;
        rhi::BindGroup set{};
        std::array<uint32_t, 4> ids{};            // 0: not streamed
        std::array<const Texture*, 4> fixed{};         // the maps that aren't
        const Texture* emissive = nullptr;             // binding 4, never streamed
        uint32_t feedback = 0;
    };
    std::vector<StreamSurface> m_streamSurfaces;
    std::unordered_map<rhi::BindGroup, uint32_t> m_feedbackBySet; // a streamed set -> its feedback slot
    size_t m_streamListener = 0; // its place in TextureStreamer::onReplaced, + 1
    // CPU skinning of one copy for this frame (once; a follower skins its leader instead; nothing with GPU skinning).
    // `upload` false: only the vertices are worked out (a worker thread on the GL tier, which takes uploads on the
    // main thread only); uploadSkinned() sends them.
    void skinInstance(Instance& inst, uint32_t frameIndex, bool upload = true);
    // Uploads an instance's skinned vertices for that frame.
    void uploadSkinned(Instance& inst, uint32_t frameIndex);
    // Skins every visible skinned instance not yet skinned this frame, on
    // the worker threads (a crowd of characters is the CPU's biggest job
    // here until skinning moves to the GPU); the draw loops then find them
    // done.
    void skinVisible(const struct Frustum& f, uint32_t frameIndex);
    // ENG-G08 GPU skinning (KHY_CPU_SKINNING=1 keeps the CPU path above).
    // createSkinPipeline: skin.comp's set layout, pipeline layout and pipeline.
    // createGpuSkin: an instance's pool and sets (at spawn).
    // writeSkinSets: points one frame slot's sets at the buffers.
    // packSkin: the bone matrices and zones into the slot's data buffer (any thread).
    // recordSkin: one dispatch per skinned part.
    void createSkinPipeline();
    // GPU skinning: an instance's descriptor pool and sets (at spawn).
    void createGpuSkin(Instance& inst);
    // GPU skinning: points frame slot `slot`'s sets at the instance's buffers.
    void writeSkinSets(Instance& inst, uint32_t slot);
    // Blend shapes: the parts' vertices at the instance's weights (both skinning paths), and the GPU
    // path's per-slot bind buffers.
    void refreshMorph(Instance& inst);
    void clipMorphs(InstanceId id, Instance& inst); // the blend shape weights the playing clips carry (a face rig owns them instead)
    // Levels of detail: builds a model's lists, and picks each instance's level for this view.
    void ensureLods(LoadedModel& lm);
    // Picks each copy's level of detail for this view.
    void updateLods(const glm::vec3& eye, const glm::mat4& proj, bool firstView);
    // The index list a part draws at level `lod`, or null for full detail.
    static const GpuLod* lodIndices(const GpuMesh& gm, int lod);
    // Draws `instances` copies of a static part at level `lod` (the caller binds the per-copy data).
    void drawStatic(rhi::CommandList& list, const GpuMesh& gm, int lod, uint32_t instances) const;
    bool m_autoLod = true;
    float m_lodBias = 2.0f; // graphics.lodBias's default
    float m_lodBiasNow = 2.0f; // what levels are picked with (busySceneLodBias), set every frame
    int m_lodBusyCopies = 10000; // graphics.lodBusyCopies's default
    // The first view's eye and field of view the levels were last picked with (updateLods): lodOf and lodCensus
    // work a GPU-culled copy's level out from them as the shader did.
    glm::vec3 m_lodEye{ 0.0f };
    float m_lodTanHalf = 0.0f;
    bool m_lodEyeKnown = false;
    float m_lodFade = 0.0f;
    float m_gpuFadeStep = 0.0f;   // GPU culling: this frame's fade step (update), consumed by recordGpuCulling
    std::vector<uint8_t> m_gpuLodBias; // GPU culling: per pass, how many levels coarser it draws (far sun cascades)
    uint32_t m_gpuFadePass = ~0u; // GPU culling: the cross-fade pass (view 0's fading copies), ~0u when fades are off
    void lodDumpCheck();             // KHY_LOD_DUMP (developer builds)
    int m_lodDumpAt = 0;              // 0: not read yet, -1: off or done
    int m_lodDumpCount = 0;
    std::string m_lodDumpPath;
    std::vector<InstanceId> m_fading; // instances in a cross-fade (advanced in update())
    // Impostors: the card pipeline (made with the first impostor), the folders to look in, this view's cards.
    bool m_impostors = true;
    float m_impostorSize = 0.02f;
    bool m_impostorBlend = true; // G894 three-view blend (setImpostorBlend)
    // G485 r3: how far (x the card's radius) a card is drawn towards the camera, scaled to keep its size on screen, so
    // the model's own ground in front of its middle never hides the card's lower half (KHY_IMPOSTOR_PULL, 0 = old).
    float m_impostorPull = 1.0f;
    float m_impostorBudgetMb = 0.0f;              // G894 setImpostorBudgetMb
    double m_impostorBytes = 0.0;                 // the atlases counted against it
    std::unordered_map<std::string, double> m_impostorAtlases; // colour picture path -> its bytes (two models may share one)
    std::vector<std::filesystem::path> m_impostorDirs;
    std::unique_ptr<Pipeline> m_impostorPipeline;
    bool m_impostorPipelineFailed = false;
    // Makes the card pipeline if it isn't made yet; false when it can't be. quiet: a try ahead of need (G677 r2, the first
    // update): a failure is only noted, and the first card tries again as before.
    bool impostorPipelineReady(bool quiet);
    bool m_impostorPrewarmed = false;
    // Looks for a baked impostor card of a rigid model and loads it (makes the card pipeline with the first one).
    void findImpostorFor(LoadedModel& lm);
    // One impostor card draw: the model, its first copy and count, and whether it is a single copy's card.
    struct CardDraw { ModelId model; uint32_t first, count; bool single; };
    // Draws this view's impostor cards.
    void drawCards(const RenderContext& ctx, int pass, const rhi::BindGroup* sets);
    std::vector<CardDraw> m_cardDraws;          // render(): this view's impostor draws
    std::vector<InstanceGpu> m_cardData;        // render(): cards of single instances, uploaded to m_cardBuffers
    std::unique_ptr<rhi::Buffer> m_cardBuffers[kMaxViews][Renderer::kMaxFramesInFlight];
    size_t m_cardCapacity[kMaxViews][Renderer::kMaxFramesInFlight] = {};
    size_t m_impostorsDrawn = 0;
    // Moves the level cross-fades on, and ends the finished ones.
    void advanceFades(float dt);
    LodSettings m_lodSettings;
    std::vector<float> m_lodSwitch; // the model-wide switch sizes, one per level
    size_t m_lodInstances = 0, m_lodSaved = 0;
    // GPU skinning: writes frame slot `slot`'s bind buffer of each part whose blend shape weights changed.
    void uploadMorphBind(Instance& inst, uint32_t slot);
    // GPU skinning: packs the bone matrices and jiggle zones into slot `slot`'s data buffer (any thread).
    void packSkin(Instance& inst, uint32_t slot);
    // GPU skinning: records one skin.comp dispatch per skinned part.
    void recordSkin(rhi::CommandList& list, Instance& inst, uint32_t slot);
    // Uploads a deformed copy's changed vertices for this frame slot.
    void uploadDeformed(Instance& inst, uint32_t frameIndex);
    // The copy's bone matrices in model space now: a world override, else a modifier's, else from its local poses.
    std::vector<glm::mat4> currentBoneWorld(const Instance& inst) const;
    // Shrinks the cut limbs (setBoneCut) or all but the kept piece (setBoneKeep) in `world`, for skinning (task 177).
    void cutForDrawing(const Instance& inst, std::vector<glm::mat4>& world) const;
    // A model's rigid parts as ray tracing geometry.
    struct StandIn {
        // One part for rays: its geometry, linear colour and material.
        struct Part {
            uint32_t geometry = 0;  // RayScene::Geometry
            glm::vec4 color{1.0f};  // linear albedo
            RayMaterial material{}; // rigid parts: RayScene::material of it, made once (its colour times the tint per instance)
        };
        std::vector<Part> parts;
    };
    // Each model's rigid parts for rays: KHY about a tenth of the triangles, classic all of them.
    const StandIn& rigidFor(ModelId id, RayScene& scene, bool classic);
    std::unordered_map<ModelId, StandIn> m_standIns, m_full;
    // KHY: each model's skinned parts as simplified index lists over their skinned vertices.
    struct SimplifiedPart { std::unique_ptr<rhi::Buffer> buffer; uint32_t count = 0; std::vector<uint32_t> cpu; };
    std::unordered_map<ModelId, std::vector<SimplifiedPart>> m_simplified;
    // A skinned part's simplified index list for rays (made on first use), its count, and the CPU copy when asked.
    const rhi::Buffer* simplifiedIndices(ModelId id, uint32_t meshIndex, uint32_t& count, const std::vector<uint32_t>** cpu = nullptr);
    // Each instance's skinned parts, refitted every frame.
    std::unordered_map<InstanceId, std::vector<StandIn::Part>> m_skinnedRays;
    bool m_rayClassic = false;
    uint64_t m_standInScene = 0; // RayScene::id() of the scene m_standIns' geometry lives in
    // Moves every rigged copy's clip or animation player on and gathers their events.
    void advanceClips(const UpdateContext& ctx);
    std::vector<ClipEventHit> m_clipEvents;
    std::vector<PlayerEventHit> m_playerEvents;
    std::vector<const AnimEvent*> m_passedEvents;
    std::vector<AnimEvent> m_editEvents; // the editor's events on the clip a plain-playing instance plays (scratch)
    // False only when the instance certainly can't be seen through `f`.
    bool mightBeVisible(const Instance& inst, const struct Frustum& f) const;

    Application* m_app = nullptr;
    std::unique_ptr<Pipeline> m_pipeline, m_shadowPipeline, m_bonePipeline;
    std::unique_ptr<Pipeline> m_toonPipeline, m_outlinePipeline; // made by the first setToon
    // See-through copies (model_fade.frag): their depth only, then their colour blended over it (renderTranslucent).
    std::unique_ptr<Pipeline> m_fadeDepthPipeline, m_fadePipeline;
    std::vector<Instance*> m_toons; // render(): this view's toon draws, reused
    std::unique_ptr<Mesh> m_boneMesh;

    std::unordered_map<std::string, ModelId> m_modelByPath;
    std::unordered_map<ModelId, std::unique_ptr<LoadedModel>> m_models;
    std::unordered_map<InstanceId, Instance> m_instances;
    std::vector<Instance*> sitOutOfView(uint32_t view, bool shadow = false); // hides the copies not drawn in `view`; show them again after
    std::unordered_set<InstanceId> m_locked;                // setLocked
    std::unordered_map<InstanceId, std::string> m_groups; // setGroup: only the instances that have one
    std::unordered_map<InstanceId, std::string> m_names;  // setName: the same
    std::unordered_map<InstanceId, const char*> m_spawnedBy; // Module::name() (a literal), dev builds
    std::vector<InstanceId> m_noPointShadow; // setPointShadowCaster(false)
    ModelId m_nextModel = 1;
    InstanceId m_nextInstance = 1;
    bool m_showBones = false, m_showMeshes = true;
    rhi::BindGroup m_overlaySet{};
    std::unique_ptr<rhi::BindGroupLayout> m_surfaceLayout; // set 2: albedo, normal, roughness, metallic (made by the RHI device)
    std::unique_ptr<Texture> m_flatNormal; // (128, 128, 255, 0): alpha 0 tells model.frag "no normal map"
    std::unique_ptr<rhi::Texture> m_flatNormalGl; // the same on the GL tier
    std::unordered_map<std::string, rhi::BindGroup> m_surfaceSets;
    rhi::BindGroup m_defaultSurface{};
    float m_overlayTile = 0.0f, m_overlayStrength = 1.0f;
    uint64_t m_frame = 0;
    // Per-object motion vectors for FSR 2 (ENG-F14, Renderer::setObjectMotionWriter).
    void recordMotionVectors(const Renderer::ObjectMotionPass& pass);
    // Instanced copies with motion (wind sway, moved): their now and last-frame
    // matrices for motion_instanced.vert, filled by the main view's buildBatches.
    struct MotionInstanceGpu { glm::mat4 now, prev; glm::vec4 sway; };
    struct MotionBatch { ModelId model; uint32_t first, count; uint32_t leader = 0; int lod = 0; }; // leader: shared-pose followers
    std::vector<MotionInstanceGpu> m_motionData;
    std::vector<MotionBatch> m_motionBatches;
    std::unique_ptr<rhi::Buffer> m_motionInstances[Renderer::kMaxFramesInFlight];
    glm::vec4 m_windPrevPush{ 0.0f }; // windPush() as last frame's draw used it
    std::unique_ptr<Pipeline> m_motionPipe, m_motionInstancedPipe; // made for the motion pass they last drew in
    uint64_t m_motionPassOf = 0, m_motionInstancedPassOf = 0;
    glm::vec3 m_wind{ 1.2f, 0.0f, 0.6f }; // setWind
    float m_windTime = 0.0f;              // seconds, for the sway's waves
    glm::vec4 windPush() const;           // (x, z direction, m/s, seconds) for the instanced shaders
    size_t m_drawCalls = 0;
    size_t m_culled = 0;
    mutable size_t m_occluded = 0;
    bool m_countOccluded = false;
    const struct DepthMap* m_occlusion = nullptr; // set while render() draws the first view (ENG-F13)
    // PF6: casters smaller than this radius (metres) sit out the sun cascade being drawn; 0 outside the
    // shadow pass. From m_shadowMinTexels (ShadowMap::kMinCasterTexels, KHY_SHADOW_MIN_TEXELS) and the cascade's texels.
    float m_shadowMinRadius = 0.0f;
    float m_shadowMinTexels = ShadowMap::kMinCasterTexels;
    // The smallest caster radius this sun cascade draws (0 = all, and on the GL tier).
    float shadowMinRadius(const glm::mat4& lightViewProj) const;
    size_t m_instancedCount = 0;
    bool m_instancing = true;
    std::unique_ptr<Pipeline> m_instancedPipeline, m_instancedShadowPipeline;
    // Task 148c, the depth prepass (docs/OPTIMIZATION.md #37): the GPU-culled copies' depth first
    // (depth_prepass_instanced.vert + depth_prepass.frag), then their shading with depth writes off, so the
    // costly model.frag runs once per pixel instead of once per surface behind it. Null when a game's shader
    // list has no prepass shaders: no prepass. Off by default until a real GPU measures it faster (on lavapipe
    // the town's main pass took 5x longer with it); KHY_DEPTH_PREPASS=1 or setDepthPrepass(true) turns it on.
    std::unique_ptr<Pipeline> m_prepassPipeline, m_instancedAfterPrepassPipeline;
    bool m_depthPrepass = false;
    // Shadow casters whose albedo cuts holes (GpuMaterial::cutout): shadow_cutout*.vert/frag, the material's maps at
    // set 0. Null when the game ships without those shaders: such parts then cast solid shadows.
    std::unique_ptr<Pipeline> m_cutoutShadowPipeline, m_cutoutInstancedShadowPipeline;
    // [pass: 0 shadow, 1 main][frame in flight]
    // Instance lists: [0] the shadow pass, [1 + view] each split-screen
    // view (each culls against its own camera).
    // One instance buffer per pass and frame in flight: the views' passes
    // (0 .. kMaxViews-1), then their shadow passes (kMaxViews + ShadowRenderContext::tile).
    static constexpr uint32_t kShadowPasses = kMaxViews * ShadowMap::kCascades + ShadowMap::kMaxPointShadows * ShadowMap::kPointFaces;
    std::unique_ptr<rhi::Buffer> m_instanceBuffers[kMaxViews + kShadowPasses][Renderer::kMaxFramesInFlight];
    size_t m_instanceCapacity[kMaxViews + kShadowPasses][Renderer::kMaxFramesInFlight] = {};
    uint64_t m_viewPass = 0; // m_frame and the view: which draw batchedFrame means
    bool m_frameMoved = false; // renderShadowPass moved m_frame on this frame (else renderView does: shadows off)
    std::vector<Batch> m_batches;
    std::vector<InstanceGpu> m_instanceData;
    std::unique_ptr<SkinWorkers> m_skinWorkers;
    std::vector<Instance*> m_toSkin;
    // attach(): item -> where it is held. Placed in computeEveryFrame (placeAttached), after every pose.
    struct Attachment {
        InstanceId body = 0;
        int bone = -1;
        glm::mat4 inBone{ 1.0f };
        glm::mat4 drawnBone{ 1.0f }; // the body's place x the bone when it was last placed
        bool placed = false;
    };
    std::unordered_map<InstanceId, Attachment> m_attached;
    void placeAttached(); // puts every attached item on its bone as drawn this frame
    bool m_gpuSkinning = false; // ENG-G08; KHY_CPU_SKINNING=1 turns it off
    std::unique_ptr<rhi::BindGroupLayout> m_skinGroupLayout; // skin.comp's set: bind vertices, skin data, out vertices
    std::unique_ptr<rhi::ComputePipeline> m_skinPipeline;
};

} // namespace khy
