#pragma once

#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

// The pure parts of asset thumbnails (khy::ThumbnailModule draws them):
// where each one is cached on disk, how a model is framed, and which atlas
// tile holds which thumbnail. Tests: tests/test_thumbnails.cpp.

// Thumbnails are renders of licensed packs: they live in the user's cache
// folder, never in the repository. KHY_THUMBNAIL_CACHE, else
// $XDG_CACHE_HOME/khymera-engine/thumbnails, else ~/.cache/khymera-engine/thumbnails
// (%LOCALAPPDATA%\khymera-engine\thumbnails on Windows). Empty if none of those
// exist (then thumbnails are made but not kept).
std::string defaultThumbnailCacheRoot();

// The cache file for one asset: <root>/<pack>/<hash>.png. The hash covers
// the asset's path, size and modification time and the thumbnail format
// version, so an edited or replaced file gets a new thumbnail and an
// engine that frames them differently doesn't reuse old ones. Empty when
// `root` is empty or the asset file can't be read.
std::string thumbnailCacheFile(const std::string& root, const std::string& pack, const std::string& assetPath);

// A model's own box kept beside its cached picture (<png>.box: "lo.x lo.y lo.z hi.x hi.y hi.z", metres as loaded), so the
// Assets list shows each model's size and pivot without loading it again (G926). readThumbnailBox is false unless `text`
// holds six numbers with lo <= hi.
std::string thumbnailBoxText(const glm::vec3& lo, const glm::vec3& hi);
bool readThumbnailBox(const std::string& text, glm::vec3& lo, glm::vec3& hi); // the other way; `lo`, `hi` untouched when false

// A pack name made safe as one folder name (no separators, no "..").
std::string sanitizePackFolder(const std::string& pack);

// The model matrix that centres a model of these bounds at the origin and
// scales it into the unit sphere, and the fixed camera that sees the unit
// sphere from the front, a little right and above (a 3/4 view, like a
// shop catalogue). proj has Vulkan's Y flip applied.
glm::mat4 thumbnailFraming(const glm::vec3& boundsMin, const glm::vec3& boundsMax);
glm::mat4 thumbnailView(); // looking at the unit sphere from thumbnailCameraPosition
glm::mat4 thumbnailProj(); // 30 degrees, square, Vulkan's Y flip applied
// Front, a little right and above, far enough that the unit sphere just fits.
glm::vec3 thumbnailCameraPosition();

// A posed copy of a skinned model, for a portrait (Kees 2026-12-09: the buddy card showed the T-pose from the back):
// every skinned mesh skinned on the CPU with `boneWorld` (model-space bones, as ModelModule::boneWorld gives a copy
// in the world), turned about up so the character's own forward (khy::modelForward) faces +Z, the thumbnail
// camera's side. Static meshes are turned the same; bones, clips and blend shapes are dropped; bounds are the posed
// vertices'. A bone count that doesn't match leaves the meshes in their bind pose (still turned).
ModelData posedPortraitModel(const ModelData& source, const std::vector<glm::mat4>& boneWorld);
// Adds an item held on the character (ModelModule::attach: a CB buddy's headband or cape, Kees 15 Dec 22:21) to a
// portrait posedPortraitModel made from `body`: `inBody` places the item in the body's model space (the body's place
// inverted x the item's), `itemBones` poses a skinned item (empty: its bind pose). Its materials are added after the
// body's, and the bounds grow to hold it.
void addPortraitPart(ModelData& posed, const ModelData& body, const ModelData& item, const glm::mat4& inBody,
                     const std::vector<glm::mat4>& itemBones);

// Which atlas tile holds which thumbnail. A fixed number of tiles; when
// they're all taken, the one used longest ago is reused, but never one
// used this frame (it's on screen). Keys are asset paths.
class ThumbnailSlots {
public:
    explicit ThumbnailSlots(int capacity); // tiles in the atlas (at least 1)
    // How many thumbnails fit.
    int capacity() const { return int(m_slots.size()); }
    // The tile holding `key`, or -1.
    int find(const std::string& key) const;
    // Marks the tile as used in `frame` (keeps it from being reused).
    void touch(int slot, uint64_t frame);
    // A tile for `key`: its own if it has one, else a free one, else the
    // least recently used one from before `frame` (whose old key is
    // returned in `evicted`). -1 if every tile is in use this frame.
    int acquire(const std::string& key, uint64_t frame, std::string* evicted = nullptr);
    void release(const std::string& key); // frees its tile (nothing if it has none)
    size_t used() const { return m_byKey.size(); } // tiles that hold a thumbnail

private:
    struct Slot {
        std::string key;
        uint64_t lastUsed = 0;
        bool taken = false;
    };
    std::vector<Slot> m_slots;
    std::unordered_map<std::string, int> m_byKey;
};

// Where tile `slot` is in an atlas of `atlasSize` px with `tile` px tiles
// laid out row by row: pixel offset, and UVs for ImGui.
struct ThumbnailTileRect {
    int x = 0, y = 0;
    glm::vec2 uv0{0.0f}, uv1{0.0f};
};
// The rectangle of a slot in the atlas.
ThumbnailTileRect thumbnailTileRect(int slot, int atlasSize, int tile);

struct PostParams;
// A thumbnail drawn in the scene's HDR format (RGBA16F, read back as half
// floats) -> the sRGB-encoded RGBA8 the atlas and the cache PNGs hold:
// the CPU tone map (ENG-G17). ThumbnailModule passes the default curve
// (AgX, exposure 1, no look), as thumbnails are cached for every game.
void thumbnailToDisplay(const uint16_t* rgbaHalf, size_t pixels, const PostParams& post, uint8_t* rgbaOut);

// G939: what the GPU can do with the two formats thumbnails need: the scene's HDR colour (drawn into, then copied out
// for the read back) and the atlas (copied into, then sampled by the tool UI).
struct ThumbnailFormatSupport {
    bool sceneDrawn = false;    // the scene colour format can be a colour attachment
    bool sceneCopiedOut = false; // ... and a copy source
    bool atlasCopiedIn = false; // the atlas format can be a copy destination
    bool atlasSampled = false;  // ... and sampled
};
// Why thumbnails can't be made with that support (ThumbnailModule::unavailable() shows it), or "" when they can.
std::string thumbnailsUnavailableWhy(const ThumbnailFormatSupport& support);

} // namespace khy
