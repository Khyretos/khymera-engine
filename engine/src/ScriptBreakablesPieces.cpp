// ScriptBreakables: one piece of a breakable edited on its own in the editor (G943, Kees 19 Dec: "everything can be
// selected and manipulated"; a wall panel or a post of a house hidden, deleted or moved alone). The pieces are keyed
// "<keyOf>/<piece>" in the same saved sets as whole breakables (editor_placed.json hiddenBodies, removedBodies,
// movedBodies), so Save, a scene switch and a restart keep them; khy/ScriptBreakables.h says what each edit does.
#include "khy/Log.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace {

// How far along a ray (origin + t * dir, any length of dir) it meets a box, the nearest t >= 0; false for a miss.
bool pieceRayMeetsBox(const glm::vec3& origin, const glm::vec3& dir, const glm::vec3& lo, const glm::vec3& hi, float& t) {
    float enter = 0.0f, leave = std::numeric_limits<float>::max();
    for (int a = 0; a < 3; ++a) {
        if (std::abs(dir[a]) < 1e-12f) {
            if (origin[a] < lo[a] || origin[a] > hi[a]) return false;
            continue;
        }
        float t0 = (lo[a] - origin[a]) / dir[a], t1 = (hi[a] - origin[a]) / dir[a];
        if (t0 > t1) std::swap(t0, t1);
        enter = std::max(enter, t0);
        leave = std::min(leave, t1);
        if (enter > leave) return false;
    }
    t = enter;
    return true;
}

} // namespace

std::string ScriptBreakables::pieceKey(uint32_t id, uint32_t piece) const {
    const std::string home = keyOf(id);
    return home.empty() || piece == kNoPiece ? std::string() : home + "/" + std::to_string(piece);
}

bool ScriptBreakables::splitPieceKey(const std::string& key, std::string& home, uint32_t& piece) {
    if (key.rfind("break:", 0) != 0) return false;
    const size_t slash = key.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= key.size()) return false;
    for (size_t k = slash + 1; k < key.size(); ++k)
        if (!std::isdigit(static_cast<unsigned char>(key[k]))) return false;
    const unsigned long n = std::strtoul(key.c_str() + slash + 1, nullptr, 10);
    if (n >= kNoPiece) return false;
    home = key.substr(0, slash);
    piece = uint32_t(n);
    return true;
}

bool ScriptBreakables::isStructure(uint32_t id) const {
    const RigidFracture* f = m_rigid.fracture(id);
    return f && !f->partOfChunk.empty();
}

uint32_t ScriptBreakables::pieceCount(uint32_t id) const {
    const RigidFracture* f = m_rigid.fracture(id);
    if (!f) return 0;
    if (f->partOfChunk.empty()) return uint32_t(f->chunks.size());
    if (!f->partTouching.empty()) return uint32_t(f->partTouching.size());
    uint32_t most = 0;
    for (const uint32_t p : f->partOfChunk)
        if (p != UINT32_MAX) most = std::max(most, p + 1);
    return most;
}

std::vector<uint32_t> ScriptBreakables::chunksOfPiece(const Item& item, uint32_t piece) const {
    std::vector<uint32_t> out;
    const RigidFracture* f = m_rigid.fracture(item.id);
    if (!f || piece == kNoPiece) return out;
    const bool structure = !f->partOfChunk.empty();
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (structure) {
            if (f->partOf(c) == piece) out.push_back(c);
            continue;
        }
        // A plain breakable: the piece and every bit cut from it since (crumbled, fractured).
        uint32_t at = c;
        for (size_t up = 0; at != piece && at < f->chunks.size() && up < f->chunks.size(); ++up) at = f->chunks[at].parent;
        if (at == piece) out.push_back(c);
    }
    return out;
}

uint32_t ScriptBreakables::pieceOnRay(uint32_t id, const glm::vec3& origin, const glm::vec3& direction, float* distance) const {
    const auto item = std::find_if(m_items.begin(), m_items.end(), [id](const Item& i) { return i.id == id; });
    const RigidFracture* f = m_rigid.fracture(id);
    if (item == m_items.end() || !f || item->takenOut || (m_onlyOn && !m_only.count(id))) return kNoPiece;
    const bool structure = !f->partOfChunk.empty();
    uint32_t best = kNoPiece;
    float bestT = std::numeric_limits<float>::max();
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (m_rigid.bodyOf(id, c) == RigidWorld::kNoBody) continue; // gone
        if (c < item->chunkHidden.size() && item->chunkHidden[c]) continue;
        const RigidFracture::Chunk& chunk = f->chunks[c];
        if (chunk.hull.empty()) continue;
        const glm::mat4 at = m_rigid.chunkTransform(id, c);
        if (m_cutAbove < kNoCut && (at * glm::vec4(chunk.centre, 1.0f)).y > m_cutAbove) continue; // over the cut-away: not drawn
        glm::vec3 lo = chunk.hull.front(), hi = lo;
        for (const glm::vec3& p : chunk.hull) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const glm::mat4 back = glm::inverse(at);
        float t = 0.0f;
        if (!pieceRayMeetsBox(glm::vec3(back * glm::vec4(origin, 1.0f)), glm::mat3(back) * direction, lo, hi, t) || t >= bestT) continue;
        bestT = t;
        if (structure) {
            best = f->partOf(c);
        } else { // its first piece: the one the editor keys
            uint32_t root = c;
            for (size_t up = 0; root < f->chunks.size() && f->chunks[root].parent < f->chunks.size() && up < f->chunks.size(); ++up)
                root = f->chunks[root].parent;
            best = root;
        }
    }
    if (distance && best != kNoPiece) *distance = bestT * glm::length(direction);
    return best;
}

bool ScriptBreakables::pieceBounds(uint32_t id, uint32_t piece, glm::vec3& lo, glm::vec3& hi) const {
    const auto item = std::find_if(m_items.begin(), m_items.end(), [id](const Item& i) { return i.id == id; });
    const RigidFracture* f = m_rigid.fracture(id);
    if (item == m_items.end() || !f) return false;
    bool any = false;
    for (const uint32_t c : chunksOfPiece(*item, piece)) {
        if (m_rigid.bodyOf(id, c) == RigidWorld::kNoBody) continue;
        const glm::mat4 at = m_rigid.chunkTransform(id, c);
        for (const glm::vec3& p : f->chunks[c].hull) {
            const glm::vec3 w(at * glm::vec4(p, 1.0f));
            lo = any ? glm::min(lo, w) : w;
            hi = any ? glm::max(hi, w) : w;
            any = true;
        }
    }
    return any;
}

std::string ScriptBreakables::pieceMaterial(uint32_t id, uint32_t piece) const {
    const auto item = std::find_if(m_items.begin(), m_items.end(), [id](const Item& i) { return i.id == id; });
    const RigidFracture* f = m_rigid.fracture(id);
    if (item == m_items.end() || !f) return {};
    const std::vector<uint32_t> chunks = chunksOfPiece(*item, piece);
    if (chunks.empty()) return {};
    const uint8_t m = f->chunks[chunks.front()].material;
    return m < f->materials.size() ? f->materials[m].name : item->material;
}

void ScriptBreakables::redrawItem(uint32_t id) {
    if (const auto it = m_meshes.find(id); it != m_meshes.end()) {
        for (uint8_t l = 0; l < kLists; ++l)
            for (size_t c = 0; c < it->second.at.size(); c += kBucketPieces)
                for (size_t t = 0; t <= m_textures.size(); ++t) m_bucketDirty.insert(bucketKey(id, l, uint32_t(c), uint8_t(t)));
        m_meshes.erase(it);
    }
    m_drawn.fresh = true;
}

void ScriptBreakables::applyPieceEdits(Item& i, const PieceEdits& want) {
    const PieceEdits had = i.pieces;
    PieceEdits base = had; // what is on it in the physics before the new edits go on
    if (want.removed != had.removed || want.moved != had.moved) {
        // Only more of them (or a moved piece moved again): they go on top. One taken back: made again first.
        bool forward = std::includes(want.removed.begin(), want.removed.end(), had.removed.begin(), had.removed.end());
        for (const auto& [p, shift] : had.moved) forward = forward && want.moved.count(p) > 0;
        if (!forward) {
            std::string why = "nothing was kept from before its first piece edit";
            if (i.beforePieces && m_rigid.restore(*i.beforePieces, i.shifted - i.beforeShift, 0, &why, i.id) == i.id) {
                base.removed.clear();
                base.moved.clear();
                if (i.physicsOut) // deleted as a whole too: still out of the physics
                    for (uint32_t c = 0; c < m_rigid.fracture(i.id)->chunks.size(); ++c)
                        if (const RigidWorld::BodyId b = m_rigid.bodyOf(i.id, c); b != RigidWorld::kNoBody) m_rigid.world().setInWorld(b, false);
            } else {
                khy::log::get("Breakables")->warn("{}: a deleted or moved piece can't be put back ({}); restart the level to see it", i.home, why);
            }
        } else if (!i.beforePieces && had.removed.empty() && had.moved.empty()) {
            // The first one: keep it as it is now (its joints with their ids), to take the edits back to.
            auto before = std::make_shared<RigidBreakables::Snapshot>();
            if (m_rigid.snapshot(i.id, *before, true)) {
                i.beforePieces = std::move(before);
                i.beforeShift = i.shifted;
            }
        }
        std::vector<uint32_t> take;
        for (const uint32_t p : want.removed)
            if (!base.removed.count(p))
                for (const uint32_t c : chunksOfPiece(i, p)) take.push_back(c);
        if (!take.empty()) m_rigid.takeChunks(i.id, take); // its bonds go with it
        RigidWorld& world = m_rigid.world();
        for (const auto& [p, shift] : want.moved) {
            if (want.removed.count(p)) continue;
            const auto was = base.moved.find(p);
            const std::vector<uint32_t> chunks = chunksOfPiece(i, p);
            if (was == base.moved.end()) m_rigid.detach(i.id, chunks); // its own body (or bodies): free of the rest
            const glm::vec3 step = shift - (was == base.moved.end() ? glm::vec3(0.0f) : was->second);
            if (glm::dot(step, step) < 1e-10f) continue;
            std::set<RigidWorld::BodyId> bodies;
            for (const uint32_t c : chunks)
                if (const RigidWorld::BodyId b = m_rigid.bodyOf(i.id, c); b != RigidWorld::kNoBody) bodies.insert(b);
            for (const RigidWorld::BodyId b : bodies) world.setTransform(b, world.position(b) + step, world.rotation(b));
        }
        m_rigid.sleep(i.id); // as it was put: nothing falls in the editor until something touches it
    }
    i.pieces = want;
    // The picture: the bits of hidden (and deleted) pieces are not drawn; every bit of it is drawn again.
    i.chunkHidden.clear();
    if (const RigidFracture* f = m_rigid.fracture(i.id); f && !(want.hidden.empty() && want.removed.empty())) {
        i.chunkHidden.assign(f->chunks.size(), 0);
        for (const std::set<uint32_t>* list : { &want.hidden, &want.removed })
            for (const uint32_t p : *list)
                for (const uint32_t c : chunksOfPiece(i, p)) i.chunkHidden[c] = 1;
    }
    redrawItem(i.id);
}

} // namespace khy
