#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy {

// CPU-side model data loaded from FBX or OBJ (via ufbx) — the art-pack
// import path, e.g. Synty — or from glTF 2.0 (.gltf/.glb, via cgltf;
// engine/src/GltfAsset.cpp says what it reads). No GPU types here:
// khy::ModelModule turns this into buffers and textures, and this half
// stays unit-testable (tests/test_model_asset.cpp, test_gltf_asset.cpp).
//
// Texture paths are files the texture loaders read through
// khy::cooked::readAssetFile: a path on disk, or for an image inside a
// .glb an in-memory file named "<model path>#image<N>.<ext>".
//
// Conventions after loading, whatever the source file used: meters,
// right-handed, +Y up, counter-clockwise front faces, triangles only.

// One vertex of a model: position, normal, colour and so on.
struct ModelVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    // Skinned meshes only: up to 4 bone influences, weights sum to 1.
    // Indices refer to ModelData::bones.
    glm::uvec4 joints{0u};
    glm::vec4 weights{0.0f};
};

// A material of a model: its colours and textures.
struct ModelMaterial {
    std::string name;
    glm::vec3 baseColor{1.0f};
    float metallic = 0.0f;
    float roughness = 0.8f;
    // Resolved path to the diffuse/albedo image on this machine, or empty
    // if there is none or it couldn't be found (see ModelLoadOptions).
    std::string albedoTexture;
    // What the file itself said, e.g. an artist's "U:/Dropbox/.../Tex.png"
    // — kept for error messages when resolution fails.
    std::string albedoTextureOriginal;
    // PBR maps (ENG-G03), resolved like albedoTexture, empty when absent:
    // a tangent-space normal map (OpenGL convention, +Y up) and grayscale
    // roughness and metallic maps read from their red channel. A map
    // multiplies its factor above, which is 1 when the map exists.
    std::string normalTexture;
    std::string roughnessTexture;
    std::string metallicTexture;
    // The albedo's alpha cuts holes (a leaf or branch card): the shadow
    // pass tests it too, so the shadow has the holes. The colour pass
    // always does (model.frag discards alpha < 0.5).
    bool alphaTest = false;
    // The albedo's alpha is not coverage: nothing is cut, whatever the
    // texel's alpha. Unity's Opaque materials keep smoothness (or nothing)
    // there, and a polyperfect giraffe's spots read as holes otherwise
    // (task 137). Set by an importer that knows the material's mode.
    bool opaque = false;
    // Glow (ENG-F01, glTF's emissiveFactor times KHR_materials_emissive_strength): the light the
    // surface gives off itself, linear; 0 = none. An emissive map (sRGB, resolved like the albedo)
    // multiplies it, so a sign's letters glow and its board doesn't. Drawn added to the lit colour
    // (bloom makes it shine), and it lights the light probes around it (ProbeMeshScene).
    glm::vec3 emissive{0.0f};
    std::string emissiveTexture{};
};

// A morph target (blend shape, ENG-F25): where it moves vertices from the
// rest shape, for the vertices it moves. A face has dozens (smile, blink,
// jaw open, a mouth shape for each vowel); at weight w the mesh is
// rest + w * offset, summed over the targets (khy/Morph.h). Offsets are in
// the mesh's own space, like its vertices.
struct ModelMorphTarget {
    std::string name;                 // "smile"; "target<N>" when the file names none
    std::vector<uint32_t> vertices;   // ascending, each once
    std::vector<glm::vec3> positions; // one offset per entry of `vertices`
    std::vector<glm::vec3> normals;   // one per entry, or empty: the normals are then recomputed from the shape
};

// Which half of a tree part a mesh is (ModelLoadOptions::splitFoliage):
// Synty's foliage shader draws one mesh with two textures, the leaves from
// a cut-out leaf image and the trunk from the pack atlas, and tells them
// apart by vertex colour (blue 1 = leaves, 0 = trunk).
enum class FoliagePart : uint8_t { Unknown, Leaves, Trunk };

// What ModelLoadOptions::textureForMesh gives a mesh part: its image, and
// whether it is a cut-out card seen from both sides (leaves, branches:
// Synty's foliage shader draws them with culling off). Such a part gets
// its triangles again facing the other way, unless the file already has
// them, and a material with alphaTest on.
struct MeshTexture {
    std::string image; // "" = keep the file's material
    bool twoSided = false;
    // A part the list draws with several images (a wire fence: the posts from the pack atlas, the wire from a cut-out
    // image), split by material in the file in an order the list doesn't give: every slot's image (path, "" when the
    // pack lacks it) and whether it is the pack's atlas. textureMeshes gives the one material the file left
    // untextured the one image that isn't the atlas; one named as a cut-out ("Fence_Alpha") is drawn from both
    // sides with its holes (task 224 import gap).
    struct Slot {
        std::string image;
        bool atlas = false;
    };
    std::vector<Slot> slots;
};

// One mesh of a model: its vertices, indices and material.
struct ModelMesh {
    std::string name;
    FoliagePart foliage = FoliagePart::Unknown;
    std::vector<ModelVertex> vertices;
    std::vector<uint32_t> indices;  // triangle list
    uint32_t material = 0;          // index into ModelData::materials
    // Static meshes: vertices are already in model space (node transforms
    // baked in). Skinned meshes: vertices are in the mesh's geometry
    // space, and ModelBone::inverseBind maps that space to each bone.
    bool skinned = false;
    // Blend shapes (glTF morph targets); empty for most meshes. `morphWeights`
    // are the file's default weights, one per target.
    std::vector<ModelMorphTarget> morphs;
    std::vector<float> morphWeights;
};

// One bone of a model: its name, parent and pose.
struct ModelBone {
    std::string name;
    int parent = -1;                  // index into ModelData::bones, -1 = root
    glm::mat4 localRest{1.0f};        // rest transform relative to the parent
    glm::mat4 inverseBind{1.0f};      // mesh geometry space -> this bone's space
};

// One animation clip, sampled at a fixed rate into per-bone local
// transforms — simple to play back and to blend, and FBX curves are
// usually baked at this rate anyway.
struct ModelAnimation {
    std::string name;
    float duration = 0.0f;
    float sampleRate = 30.0f;
    // frames[f][bone] = that bone's local transform at time f / sampleRate.
    std::vector<std::vector<glm::mat4>> frames;
    // Blend shape weights the clip animates (glTF "weights" channels, ENG-F25): the targets' names, and for
    // each frame (the same times as `frames`) one weight per name. Empty for most clips.
    std::vector<std::string> morphNames;
    std::vector<std::vector<float>> morphFrames;
    // A clip made by khy::mirrorAnimation: the clip it mirrors (its name then may be anything, "Punch_Jab_Mirrored").
    // The editor's fixes of that clip are laid over this one mirrored too, unless it has fixes of its own.
    std::string mirrorOf;
};

// A model loaded to memory: meshes, materials, bones and animations.
struct ModelData {
    std::string sourcePath;
    // A piece split from the model in sourcePath (a vehicle's body or a wheel, VehicleModel.cpp): its bounds are not the
    // file's, so the file's impostor card is not looked for (G478, BUILD 97edafbf0: SK_Veh_Pickup_01's card "baked from
    // another model of the same name" on the phone was the pickup's body without its wheels).
    bool splitPart = false;
    std::vector<ModelMesh> meshes;
    std::vector<ModelMaterial> materials;
    std::vector<ModelBone> bones;          // parents always come before children
    std::vector<ModelAnimation> animations;
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};

    // True when the model has a skeleton.
    bool isSkinned() const;
    int findBone(const std::string& name) const; // -1 if absent (exact, case-sensitive)
    size_t triangleCount() const; // every mesh's triangles together
};

// How to load a model: extra folders for textures and more.
struct ModelLoadOptions {
    // Extra folders searched (by file name) for textures the file refers
    // to with a path that doesn't exist here — the usual case for
    // asset-store packs, whose FBX files embed the artist's own paths.
    // Always also searched: the model's folder, and "Textures"/"textures"
    // next to it and one level up.
    std::vector<std::string> textureSearchPaths;
    // Used when a material has no texture of its own, or its texture
    // can't be found (empty = none). Synty packs use one shared atlas.
    std::string fallbackTexture;
    // A texture made for this model (AssetCatalog::namedTexture). Wins
    // over fallbackTexture for materials whose texture is missing, and
    // also covers materials that name no texture. Empty = none.
    std::string assetTexture;
    // Synty-style packs: every mesh is UV-mapped onto the pack atlas, even
    // parts whose material names no texture (roofs, fences). True = give
    // those the fallbackTexture too.
    // Only for materials with a neutral (grey/white) colour: a saturated
    // one (blue glass) was meant as a plain colour.
    bool atlasForUntextured = false;
    // Asked first for a material that names no texture (by material name);
    // return "" for none. AssetCatalog::namedTexture fits here.
    std::function<std::string(const std::string& material)> textureForMaterial;
    // Asked for a material whose texture file isn't on this machine, with the name the file gives
    // ("PolygonShops_Walls_Texture_01.psd", an artist's file Synty never ships): the pack atlas that
    // name points at ("PolygonShops_Texture_01_A.png"), or "" for none. Wins over fallbackTexture.
    // AssetCatalog::atlasFor fits here.
    std::function<std::string(const std::string& missingFile)> atlasForMissing;
    // Asked first for every material, by name, before any rule above; a
    // non-empty image path replaces whatever texture the file names (found
    // or not). For packs whose real textures live in their own material
    // files, not in the model: a Unity pack's .mat (khy-materials.json,
    // tools/unity_store/unity_materials.py). Return "" to keep the file's.
    std::function<std::string(const std::string& material)> textureOverride;
    // Asked for every mesh part by its name ("SM_Env_Tree_01_LOD0") and
    // half (FoliagePart); a non-empty image path gives that part a
    // material of its own with that texture. Synty's MaterialList files
    // (khy/MaterialList.h, AssetCatalog) fill this in for their packs.
    std::function<MeshTexture(const std::string& mesh, FoliagePart part)> textureForMesh;
    // The last say over what loaded, after every rule above: drop parts,
    // change materials (a Unity prefab shows one of several tusks; the
    // Unity import demo). Bounds are worked out again when parts go.
    // Runs on every load, cached or not (the cache keeps the file's parts).
    std::function<void(ModelData&)> edit;
    // Parts named "<name>_LOD<n>" (Synty, many asset stores) are the same
    // part at several levels of detail, all in the file at once. True
    // keeps only the finest of each (the lowest n); the engine makes its
    // own coarser levels (khy/LodChain.h). False keeps them all.
    bool finestAuthoredLod = true;
    // Split a mesh whose vertex colours mark leaves (blue >= 0.5) and trunk
    // (blue < 0.5) into its two halves (ModelMesh::foliage).
    bool splitFoliage = false;
    bool loadAnimations = true;
    // True: a file with no meshes (an animation-only FBX) loads with none
    // instead of throwing.
    bool allowNoMeshes = false;
    float animationSampleRate = 30.0f;
    // Some exported packs mix units: the header says centimeters but a few
    // files hold meters, so they load 100x too small (Synty Town's
    // SM_Bld_Shop_01, SM_Env_Road_01, ...). With this on, an unskinned
    // model in a centimeter file that comes out under `tinyModel` meters
    // on every axis is taken as meters and scaled up 100x.
    bool fixUnitMismatch = true;
    float tinyModel = 0.1f;
    // Clips that walk away from where they start (root motion baked into
    // the root or hips: Synty's animals, many mocap clips) are made to
    // play in place (makeClipsInPlace). The game moves the character; a
    // clip played as authored walks the model ahead of it and snaps it
    // back every loop. False keeps the travel (for AnimationSet's
    // extractRootMotion, or a file meant as root motion).
    bool clipsInPlace = true;
    // A clip list next to the file ("<file>.khy-clips.json", written by
    // tools/assets/unity_import.py from a Unity pack's import settings)
    // cuts and renames its clips: many store packs keep one long take that
    // Unity splits into Idle, Walk, Run... by frame range. With the list
    // the model gets exactly the clips it names (docs/ASSETS.md "Clip
    // lists"). False ignores the list and loads every take as it is.
    bool clipList = true;
    // Only the clips whose name holds one of these (empty: every clip). A clip left out is never sampled, so a big
    // clip library loads in a fraction of the time when a game keeps a few of its clips (G400: the player's UAL2).
    std::vector<std::string> clipsContaining;
};

// "<model path>.khy-clips.json": the clip list loadModel reads for a model.
std::string clipListPath(const std::string& modelPath);

// "SM_Env_Tree_01_LOD2" -> "SM_Env_Tree_01" and 2; -1 for a name with no
// _LOD<n> suffix (any case), which is returned as it is.
std::string authoredLodBase(const std::string& meshName, int* level = nullptr);

// Adds the back of every triangle of `mesh` (its own vertices, normals
// turned around), unless most already have one: a leaf card then shows
// from both sides with back faces culled. Returns the triangles added.
size_t makeTwoSided(ModelMesh& mesh);

// makeTwoSided for every static mesh of `model` that is a thin sheet: its smallest extent is under `thickness` metres
// and its biggest over `minSpan` (a wall or partition drawn as a plane, which is not drawn at all from its back).
// Any name qualifies; a model that is not thin keeps its meshes. Returns the triangles added.
size_t makeThinSheetsTwoSided(ModelData& model, float thickness = 0.12f, float minSpan = 0.5f);

// Drops every authored LOD part but the finest of each (finestAuthoredLod).
// Returns how many parts went.
size_t keepFinestAuthoredLods(ModelData& model);

// Throws std::runtime_error with the path and the reason on failure.
ModelData loadModel(const std::string& path, const ModelLoadOptions& options = {});

// Rest-pose world (model-space) transform of every bone.
std::vector<glm::mat4> computeRestPose(const ModelData& model);

// Takes the steady horizontal travel out of every clip that has it: the
// topmost bone whose model-space position moves more than `minTravel`
// from the clip's first frame to its last (the root, or the hips when the
// root stays put) keeps its sway and bob but loses the drift, so the clip
// plays in place and loops without snapping back. `minTravel` < 0 = 4% of
// the skeleton's size (a walk cycle travels far more; an idle's shuffle
// far less). Returns how many clips changed.
int makeClipsInPlace(ModelData& model, float minTravel = -1.0f);

// Given each bone's local transform (e.g. a ModelAnimation frame, or the
// rest pose with a few bones rotated), returns the matrices to skin with:
// world[b] * inverseBind[b]. `locals` must have bones.size() entries.
std::vector<glm::mat4> computeSkinMatrices(const ModelData& model, const std::vector<glm::mat4>& locals);

// Applies skinMatrices to one skinned vertex (position and normal).
void skinVertex(const ModelVertex& in, const std::vector<glm::mat4>& skinMatrices, glm::vec3& outPosition, glm::vec3& outNormal);

// G486: a model with a skeleton but no clips and no blend shapes (a tree or bush whose rig only came with the file: its sway
// is the wind shader's) is a still model. This puts every skinned part at its rest pose, in model space like the rigid
// parts, and drops the skeleton, so the model draws instanced, gets levels of detail and an impostor card (a skinned copy
// draws on its own, with a buffer of its own). Returns false, leaving the model as it was, when it has clips, morphs or
// no bones. The bounds are unchanged (they were taken at the rest pose).
bool flattenToRestPose(ModelData& model);

} // namespace khy
