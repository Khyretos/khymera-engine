// The Inspector's facts table for a sound, a picture or a model file picked in Project (E4 of Kees's b68 editor review),
// beside the video's (videoDetails): what Unity's and Godot's import inspectors show under a file's preview.
// - A sound: file type, codec, sample rate, channels, bits, bit rate, length (khy/MediaInfo.h, from its header).
// - A picture: format, size, how a pixel is stored, bit depth, alpha, mip levels (khy/MediaInfo.h).
// - A model: meshes, vertices, triangles, materials, bones, animations, size (khy::loadModel, on a worker: a big file
//   takes a moment and the editor keeps drawing meanwhile).
// Each is read once per file and again only when the file changes.
//
// Learned from (ideas only, no code copied): Unity's import inspectors (https://docs.unity3d.com/Manual/class-AudioClip.html,
// https://docs.unity3d.com/Manual/class-TextureImporter.html) and Godot's Import dock
// (https://docs.godotengine.org/en/stable/tutorials/assets_pipeline/import_process.html): a file's facts beside its preview.
#include "khy/modules/EditorModule.h"

#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/MediaInfo.h"
#include "khy/ModelAsset.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>

namespace khy {

namespace fs = std::filesystem;

namespace {

std::vector<uint8_t> readBytes(const std::string& path, size_t most) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> out;
    if (!in) return out;
    in.seekg(0, std::ios::end);
    const auto size = static_cast<size_t>(std::max<std::streamoff>(0, in.tellg()));
    in.seekg(0);
    out.resize(std::min(size, most));
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    out.resize(static_cast<size_t>(std::max<std::streamsize>(0, in.gcount())));
    return out;
}

// Kept per file until it changes on disk.
template <typename T>
struct Cached {
    std::string path;
    fs::file_time_type time{};
    T value{};
    bool fresh(const std::string& p) const {
        std::error_code ec;
        return p == path && fs::last_write_time(p, ec) == time;
    }
    void keep(const std::string& p, T v) {
        std::error_code ec;
        path = p;
        time = fs::last_write_time(p, ec);
        value = std::move(v);
    }
};

void row(const char* key, const std::string& value, const char* tip) {
    gui::tableNextRow();
    gui::tableSetColumnIndex(0);
    gui::textDisabled("%s", key);
    gui::setItemTooltip("%s", tip);
    gui::tableSetColumnIndex(1);
    gui::textUnformatted(value.empty() ? "-" : value.c_str());
}

std::string minutes(double seconds) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%05.2f", int(seconds) / 60, std::fmod(seconds, 60.0));
    return buf;
}

std::string thousands(size_t n) {
    std::string s = std::to_string(n);
    for (int at = int(s.size()) - 3; at > 0; at -= 3) s.insert(size_t(at), ",");
    return s;
}

struct ModelFacts {
    bool ok = false;
    std::string why;
    size_t meshes = 0, vertices = 0, triangles = 0, materials = 0, bones = 0, animations = 0, morphs = 0;
    float longestClip = 0.0f;
    glm::vec3 size{0.0f};
};

ModelFacts readModel(const std::string& path) {
    ModelFacts f;
    try {
        const ModelData d = loadModel(path);
        f.meshes = d.meshes.size();
        for (const ModelMesh& m : d.meshes) {
            f.vertices += m.vertices.size();
            f.morphs += m.morphs.size();
        }
        f.triangles = d.triangleCount();
        f.materials = d.materials.size();
        f.bones = d.bones.size();
        f.animations = d.animations.size();
        for (const ModelAnimation& a : d.animations) f.longestClip = std::max(f.longestClip, a.duration);
        f.size = d.boundsMax - d.boundsMin;
        f.ok = !d.meshes.empty() || !d.animations.empty();
        if (!f.ok) f.why = "nothing in it the engine can read";
    } catch (const std::exception& e) {
        f.why = e.what();
    }
    return f;
}

} // namespace

void EditorModule::soundDetails(const std::string& path) {
    static Cached<SoundFileInfo> cache;
    if (!cache.fresh(path)) cache.keep(path, readSoundInfo(readBytes(path, size_t(256) << 20)));
    const SoundFileInfo& s = cache.value;
    if (!s.ok) {
        ui::hintf("Can't read its details: %s.", s.why.c_str());
        return;
    }
    if (gui::beginTable("##soundDetails", 2, gui::TableFlags::SizingStretchProp)) {
        char buf[64];
        row("Codec", s.codec, "How the sound is stored. WAV, FLAC, MP3 and Ogg Vorbis play in the game.");
        std::snprintf(buf, sizeof buf, "%d Hz", s.sampleRate);
        row("Sample rate", s.sampleRate > 0 ? buf : "", "Samples a second. The game mixes at 48000 Hz and converts the rest when it loads them.");
        row("Channels", s.channels == 1 ? "1 (mono)" : s.channels == 2 ? "2 (stereo)" : std::to_string(s.channels),
            "Mono sounds can be placed in the world (they come from where they are); stereo ones play all around, like music.");
        std::snprintf(buf, sizeof buf, "%d", s.bitsPerSample);
        row("Bits", s.bitsPerSample > 0 ? buf : "", "Bits a sample: 16 is CD quality, 24 and 32 are for recording and mixing.");
        std::snprintf(buf, sizeof buf, "%d kbit/s%s", s.bitrateKbps, s.variableBitrate ? " (average)" : "");
        row("Bit rate", s.bitrateKbps > 0 ? buf : "", "How much data each second takes: more is bigger and, for lossy codecs, cleaner.");
        row("Length", s.seconds > 0.0 ? minutes(s.seconds) : "", "How long it plays (minutes:seconds).");
        row("File type", s.container, "The file around the sound.");
        gui::endTable();
    }
}

void EditorModule::pictureDetails(const std::string& path) {
    static Cached<ImageFileInfo> cache;
    if (!cache.fresh(path)) cache.keep(path, readImageInfo(readBytes(path, size_t(4) << 20)));
    const ImageFileInfo& i = cache.value;
    if (!i.ok) {
        ui::hintf("Can't read its details: %s.", i.why.c_str());
        return;
    }
    if (gui::beginTable("##pictureDetails", 2, gui::TableFlags::SizingStretchProp)) {
        char buf[96];
        row("Format", i.format, "The kind of picture file.");
        std::snprintf(buf, sizeof buf, "%d x %d pixels", i.width, i.height);
        row("Size", i.width > 0 ? buf : "", "Its width and height. Powers of two (256, 512, 1024) make the best textures.");
        row("Pixels", i.pixels, "How each pixel is stored: its channels and how many bits each has, or the GPU's compressed format.");
        std::snprintf(buf, sizeof buf, "%d bits a channel", i.bitsPerChannel);
        row("Bit depth", i.bitsPerChannel > 0 ? buf : "", "8 is the usual; 16 and 32 hold more shades (height maps, HDR skies).");
        row("Alpha", i.alpha ? "yes" : "no", "Whether it has transparency: cut-out leaves, glass, a menu icon's edges.");
        std::snprintf(buf, sizeof buf, "%d%s", i.mipLevels, i.mipsInFile ? " (in the file)" : " (the engine makes the rest when it loads)");
        row("Mip levels", buf, "Smaller copies for far away, so a texture doesn't shimmer. KTX2 and DDS keep them in the file.");
        gui::endTable();
    }
}

void EditorModule::modelDetails(const std::string& path) {
    struct Reading {
        std::string path;
        fs::file_time_type time{};
        std::shared_future<ModelFacts> facts;
    };
    static Reading r;
    std::error_code ec;
    const fs::file_time_type t = fs::last_write_time(path, ec);
    if (r.path != path || r.time != t) {
        r.path = path;
        r.time = t;
        r.facts = std::async(std::launch::async, readModel, path).share();
    }
    if (r.facts.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        ui::hintf("Reading the model...");
        return;
    }
    const ModelFacts& f = r.facts.get();
    if (!f.ok) {
        ui::hintf("Can't read its details: %s.", f.why.c_str());
        return;
    }
    if (gui::beginTable("##modelDetails", 2, gui::TableFlags::SizingStretchProp)) {
        char buf[96];
        row("Meshes", std::to_string(f.meshes), "Its parts; each draws with one material.");
        row("Vertices", thousands(f.vertices), "Corner points, counted per part as the GPU gets them.");
        row("Triangles", thousands(f.triangles), "What one copy draws at full detail. Far copies draw simpler levels (the LOD panel).");
        row("Materials", std::to_string(f.materials), "Its surfaces; Edit materials changes them (the file stays as it is).");
        row("Bones", f.bones > 0 ? std::to_string(f.bones) : "none", "Its skeleton: a character or anything that bends. None: it moves as one piece.");
        std::snprintf(buf, sizeof buf, "%zu (longest %.2f s)", f.animations, double(f.longestClip));
        row("Animations", f.animations > 0 ? buf : "none", "Moves inside the file. Give them to a character in the Animation view.");
        if (f.morphs > 0) row("Blend shapes", std::to_string(f.morphs), "Shapes it can blend into: faces, a squash.");
        std::snprintf(buf, sizeof buf, "%.2f x %.2f x %.2f m", double(f.size.x), double(f.size.y), double(f.size.z));
        row("Size", buf, "Width, height and depth as the file has it, in metres.");
        gui::endTable();
    }
}

} // namespace khy
