#include "khy/EditorClip.h"

#include "khy/AnimRig.h"
#include "khy/ModelAsset.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <limits>
#include <string_view>
#include <system_error>

namespace khy::editor {
namespace {

std::string lower(std::string v) {
    for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return v;
}

std::string trimmed(std::string_view s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    std::string out(s.substr(a, b - a));
    if (out.size() > 160) out = out.substr(0, 157) + "...";
    return out;
}

} // namespace

std::string clipShortName(const std::string& clip) {
    const size_t bar = clip.find_last_of('|');
    return bar == std::string::npos ? clip : clip.substr(bar + 1);
}

int clipNamed(const std::vector<std::string>& names, const std::string& name) {
    const int n = int(names.size());
    for (int i = 0; i < n; ++i)
        if (names[size_t(i)] == name) return i;
    for (int i = 0; i < n; ++i)
        if (clipShortName(names[size_t(i)]) == name) return i;
    const std::string want = lower(name);
    for (int i = 0; i < n; ++i)
        if (lower(clipShortName(names[size_t(i)])) == want) return i;
    for (int i = 0; i < n; ++i)
        if (names[size_t(i)].find(name) != std::string::npos) return i;
    return -1;
}

std::vector<std::vector<ClipUse>> findClipUses(const std::vector<std::string>& clipNames, const std::vector<std::filesystem::path>& files) {
    std::vector<std::vector<ClipUse>> out(clipNames.size());
    for (const std::filesystem::path& file : files) {
        std::ifstream in(file, std::ios::binary);
        if (!in) continue;
        const std::string name = file.generic_string(); // '/' on every platform
        std::string line;
        int number = 0;
        while (std::getline(in, line)) {
            ++number;
            // Every quoted string on the line.
            for (size_t i = 0; i < line.size(); ++i) {
                const char q = line[i];
                if (q != '"' && q != '\'') continue;
                if (q == '\'' && i > 0 && std::isalnum(static_cast<unsigned char>(line[i - 1]))) continue; // it's, don't
                size_t j = i + 1;
                std::string s;
                while (j < line.size() && line[j] != q) {
                    if (line[j] == '\\' && j + 1 < line.size()) ++j;
                    s += line[j++];
                }
                if (j >= line.size()) break; // not closed on this line
                i = j;
                if (s.size() < 3) continue;
                const int c = clipNamed(clipNames, s);
                if (c < 0) continue;
                std::vector<ClipUse>& uses = out[size_t(c)];
                if (!uses.empty() && uses.back().file == name && uses.back().line == number) continue;
                uses.push_back(ClipUse{ name, number, trimmed(line) });
            }
        }
    }
    return out;
}

std::vector<std::filesystem::path> gameSourceFiles(const std::vector<std::filesystem::path>& folders, size_t limit) {
    namespace fs = std::filesystem;
    std::vector<fs::path> out;
    for (const fs::path& root : folders) {
        std::error_code ec;
        if (!fs::is_directory(root, ec)) continue;
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end && out.size() < limit; it.increment(ec)) {
            const fs::path& p = it->path();
            const std::string name = p.filename().string();
            if (it->is_directory(ec)) {
                if (name.empty() || name[0] == '.' || name == "build" || name.rfind("build-", 0) == 0 || name == "_deps" || name == "node_modules")
                    it.disable_recursion_pending();
                continue;
            }
            const std::string ext = lower(p.extension().string());
            if (ext != ".lua" && ext != ".cpp" && ext != ".h" && ext != ".hpp" && ext != ".json") continue;
            if (name == "editor_animation.json") continue; // our own file names every clip it edits
            if (it->file_size(ec) > 2u * 1024u * 1024u) continue;
            if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<glm::mat4> modelSpaceBones(const ModelData& rig, const std::vector<glm::mat4>& locals) {
    const size_t n = std::min(rig.bones.size(), locals.size());
    std::vector<glm::mat4> world(n);
    for (size_t b = 0; b < n; ++b) {
        const int p = rig.bones[b].parent;
        world[b] = p >= 0 && size_t(p) < b ? world[size_t(p)] * locals[b] : locals[b];
    }
    return world;
}

PoseMirror::PoseMirror(const ModelData& rig) {
    const size_t n = rig.bones.size();
    if (n == 0) return;
    m_partner = mirrorBones(rig);
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), modelForward(rig)));
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) m_reflect[c][r] -= 2.0f * side[c] * side[r];
    m_rest.resize(n);
    m_restInv.resize(n);
    for (size_t b = 0; b < n; ++b) {
        const int p = rig.bones[b].parent;
        m_rest[b] = p >= 0 ? m_rest[size_t(p)] * rig.bones[b].localRest : rig.bones[b].localRest;
        m_restInv[b] = glm::inverse(m_rest[b]);
    }
}

void PoseMirror::apply(const ModelData& rig, std::vector<glm::mat4>& locals) const {
    const size_t n = m_partner.size();
    if (n == 0 || locals.size() < n || rig.bones.size() < n) return;
    const std::vector<glm::mat4> world = modelSpaceBones(rig, locals);
    std::vector<glm::mat4> mirrored(n);
    for (size_t b = 0; b < n; ++b) {
        const size_t q = size_t(m_partner[b]);
        mirrored[b] = m_reflect * (world[q] * m_restInv[q]) * m_reflect * m_rest[b];
    }
    for (size_t b = 0; b < n; ++b) {
        const int p = rig.bones[b].parent;
        locals[b] = p >= 0 ? glm::inverse(mirrored[size_t(p)]) * mirrored[b] : mirrored[b];
    }
}

bool boneLineOf(const ModelData& rig, const std::vector<glm::mat4>& bones, int bone, BoneLine& out) {
    if (bone < 0 || size_t(bone) >= rig.bones.size() || size_t(bone) >= bones.size()) return false;
    const glm::vec3 joint(bones[size_t(bone)][3]);
    const int parent = rig.bones[size_t(bone)].parent;
    const bool hasParent = parent >= 0 && size_t(parent) < bones.size();
    const glm::vec3 way = hasParent ? joint - glm::vec3(bones[size_t(parent)][3]) : glm::vec3(0.0f);
    const float wayLen = glm::length(way);
    // The child that carries on the way the bone points (the most nearly straight on); without a parent, the furthest.
    int best = -1;
    float bestScore = -2.0f;
    for (size_t k = 0; k < rig.bones.size() && k < bones.size(); ++k) {
        if (rig.bones[k].parent != bone) continue;
        const glm::vec3 d = glm::vec3(bones[k][3]) - joint;
        const float len = glm::length(d);
        if (len < 1e-5f) continue;
        const float score = wayLen > 1e-5f ? glm::dot(d / len, way / wayLen) : len;
        if (score > bestScore) { bestScore = score; best = int(k); }
    }
    glm::vec3 tip;
    if (best >= 0) {
        tip = glm::vec3(bones[size_t(best)][3]);
    } else {
        // A leaf: the way it hung from its parent at rest, in its own axes (its rest offset, turned back by its rest
        // turn), turned as the bone is now.
        const glm::mat4& rest = rig.bones[size_t(bone)].localRest;
        const glm::vec3 offset(rest[3]);
        if (!hasParent || glm::length(offset) < 1e-6f) return false; // no child and no way: nothing to draw
        glm::mat3 restTurn(rest), now(bones[size_t(bone)]);
        for (int c = 0; c < 3; ++c) {
            if (glm::length(restTurn[c]) > 1e-8f) restTurn[c] = glm::normalize(restTurn[c]);
            if (glm::length(now[c]) > 1e-8f) now[c] = glm::normalize(now[c]);
        }
        const glm::vec3 dir = now * (glm::transpose(restTurn) * offset);
        const float dirLen = glm::length(dir);
        if (dirLen < 1e-8f || wayLen < 1e-5f) return false;
        tip = joint + dir / dirLen * std::clamp(wayLen, 0.03f, 0.25f); // about as long as its parent (a head on its neck)
    }
    if (glm::length(tip - joint) < 1e-5f) return false;
    out = { bone, joint, tip };
    return true;
}

std::vector<BoneLine> boneLines(const ModelData& rig, const std::vector<glm::mat4>& bones) {
    std::vector<BoneLine> out;
    for (size_t b = 0; b < rig.bones.size(); ++b)
        if (BoneLine l; boneLineOf(rig, bones, int(b), l)) out.push_back(l);
    return out;
}

BoneHandleHit nearestBoneHandle(const std::vector<glm::vec2>& mids, const std::vector<glm::vec2>& tips, glm::vec2 at, float radius) {
    BoneHandleHit hit;
    float bestD = radius * radius;
    auto look = [&](const std::vector<glm::vec2>& at2, bool tip) {
        for (size_t i = 0; i < at2.size(); ++i) {
            if (std::isnan(at2[i].x) || std::isnan(at2[i].y)) continue;
            const glm::vec2 d = at2[i] - at;
            const float dd = glm::dot(d, d);
            if (dd < bestD) { bestD = dd; hit = { int(i), tip }; }
        }
    };
    look(mids, false);
    look(tips, true);
    return hit;
}

glm::quat shortestTurn(const glm::vec3& from, const glm::vec3& to) {
    const float a = glm::length(from), b = glm::length(to);
    if (a < 1e-6f || b < 1e-6f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 f = from / a, g = to / b;
    const float along = glm::dot(f, g);
    if (along < -0.9999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f); // straight back: no one shortest turn
    const glm::vec3 axis = glm::cross(f, g);
    return glm::normalize(glm::quat(1.0f + along, axis.x, axis.y, axis.z));
}

int nearestJoint(const std::vector<glm::vec2>& joints, glm::vec2 at, float radius) {
    int best = -1;
    float bestD = radius * radius;
    for (size_t i = 0; i < joints.size(); ++i) {
        const glm::vec2 j = joints[i];
        if (std::isnan(j.x) || std::isnan(j.y)) continue;
        const glm::vec2 d = j - at;
        const float dd = glm::dot(d, d);
        if (dd <= bestD) {
            bestD = dd;
            best = int(i);
        }
    }
    return best;
}

} // namespace khy::editor
