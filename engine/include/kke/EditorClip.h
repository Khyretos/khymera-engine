#pragma once
// EditorClip: the editor's clip viewer without the drawing (docs/EDITOR.md
// "The clip viewer"). Which clips a game uses (its scripts and source name
// them), a clip's pose as model-space bones, mirrored, and which bone a
// click is on. No ImGui here: tests/test_editor_clip.cpp.
#include <glm/glm.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace kke {
struct ModelData;
class AnimationSet;
}

namespace kke::editor {

// A place a game names a clip: a string in its source that the game's
// clip lookup (AnimPlayer::findClip: the name, the name after "|", any case,
// then a part of it) turns into that clip.
struct ClipUse {
    std::string file; // as given, with '/' between folders on every platform
    int line = 0;     // 1-based
    std::string text; // the line, trimmed (at most 160 characters)
};
// For each clip of `clipNames`, where `files` name it. Only quoted strings
// count ("Walk_Loop", 'Jump_Start'), and only ones of 3 or more characters.
std::vector<std::vector<ClipUse>> findClipUses(const std::vector<std::string>& clipNames, const std::vector<std::filesystem::path>& files);
// Which clip a game asking for `name` gets (as AnimPlayer::findClip), -1 for none.
int clipNamed(const std::vector<std::string>& clipNames, const std::string& name);
// The game's own files to look in: scripts (.lua), C++ (.cpp, .h, .hpp) and
// data (.json) under `folders`, skipping build output and hidden folders;
// at most `limit` files, each under 2 MB.
std::vector<std::filesystem::path> gameSourceFiles(const std::vector<std::filesystem::path>& folders, size_t limit = 4000);

// Model-space transform of each bone from its local one (parents first).
std::vector<glm::mat4> modelSpaceBones(const ModelData& rig, const std::vector<glm::mat4>& locals);

// A pose played on the other side (kke/AnimRig.h mirrorAnimation, one pose at a time).
class PoseMirror {
public:
    PoseMirror() = default;
    explicit PoseMirror(const ModelData& rig);
    // True when the mirror is set up.
    bool valid() const { return !m_partner.empty(); }
    // `locals` (each bone's local transform) mirrored in place.
    void apply(const ModelData& rig, std::vector<glm::mat4>& locals) const;

private:
    std::vector<int> m_partner;
    glm::mat4 m_reflect{ 1.0f };
    std::vector<glm::mat4> m_rest, m_restInv;
};

// The joint nearest `at` among `joints` (screen positions; NaN = not on
// screen) within `radius` pixels, else -1.
int nearestJoint(const std::vector<glm::vec2>& joints, glm::vec2 at, float radius);

// "Armature|Walk_Loop" -> "Walk_Loop".
std::string clipShortName(const std::string& clip);

} // namespace kke::editor
