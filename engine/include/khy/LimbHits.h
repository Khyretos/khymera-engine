#pragma once
// Limb hits checked by the host (G811, Kontact report NET-5; docs/NETWORKING.md "Limb hits"). A client sees its blow land
// on a character's bone piece (khy/BonePieces.h: the real skin, one closed piece per bone) and claims it: which piece, the
// point in the piece's rest (bind) space, the net tick it was drawing and where it saw the point. The host keeps every
// character's bone poses of the last ticks (LimbPoseHistory), puts the target's pieces where they were at the claimed tick
// and judges the claim (judgeLimbHit): the point must lie on that piece's skin, and near the blow the host knows. A judged
// hit is sent to everyone as the piece and the rest-space point, so every machine marks the wound at the same place on the
// skin whatever pose it draws the target in.
//
//   khy::LimbPoseHistory history(32);                       // host: one per character
//   history.record(tick, modelToWorld, skinMatrices);         // every net tick, after the animation
//   // client: its blow's ray on the pieces it draws
//   khy::LimbHit hit = khy::findLimbHit(pieces, modelToWorld, skinMatrices, from, dir, reach);
//   if (hit.piece >= 0) send(khy::LimbHitClaim{target, uint8_t(hit.piece), me, drawnTick, hit.rest, hit.world});
//   // host:
//   khy::LimbHitVerdict v = khy::judgeLimbHit(claim, pieces, history, rules, &blow);
//   if (v.ok) sendAll(khy::NetLimbHit{claim.target, claim.piece, claim.rest, claim.by});
//   // v.seenOff: how far the host's pose put the point from where the client saw it (the host/client pose difference)
//
// Plain maths, no physics world and no clocks: it gives the same answer on every machine.
#include "khy/BonePieces.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// Two poses of one matrix (a model or a bone) blended `t` of the way: the turn by slerp, place and size straight, as a
// client draws between snapshots. LimbPoseHistory::poseAt and HitboxHistory::rewind blend with it.
glm::mat4 blendPoseMatrix(const glm::mat4& a, const glm::mat4& b, float t);

// The bone poses a character had over its last net ticks, for the host to judge a claimed hit where the client saw it.
class LimbPoseHistory {
public:
    // Keeps this many ticks back (at least 2).
    explicit LimbPoseHistory(size_t ticks = 32);
    // This tick's model-to-world matrix and skin matrices (one per bone, model space as BonePieceColliders takes them).
    // Ticks count up; one not newer than the newest kept is ignored.
    void record(uint32_t tick, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin);
    // The pose at `tick`: between two recorded ticks each matrix is blended (turn by slerp, place and size straight), as a
    // client draws between snapshots. False when the tick is older than the oldest kept or newer than the newest.
    bool poseAt(float tick, glm::mat4& modelToWorld, std::vector<glm::mat4>& skin) const;
    // True when poseAt(tick) has a pose.
    bool has(float tick) const;
    // How many ticks it keeps.
    size_t capacity() const { return m_frames.size(); }
    // The newest recorded tick (0 before any).
    uint32_t newest() const { return m_newest; }

private:
    struct Frame {
        uint32_t tick = 0;
        bool used = false;
        glm::mat4 model{1.0f};
        std::vector<glm::mat4> skin;
    };
    const Frame* frame(uint32_t tick) const;
    std::vector<Frame> m_frames;
    uint32_t m_newest = 0;
    bool m_any = false;
};

// Where a ray first meets a character's bone pieces in a pose.
struct LimbHit {
    int piece = -1;          // index into the pieces, -1 = missed
    int bone = -1;           // the piece's bone
    float distance = 0.0f;   // along the ray, m
    glm::vec3 world{0.0f};   // the point, world space
    glm::vec3 rest{0.0f};    // the same point in the piece's rest (bind) space: the same spot on the skin in any pose
    glm::vec3 normal{0.0f};  // the face's outward normal, world space
};

// The first piece face a ray from `from` along `dir` (any length) meets within `reach` m, with the pieces posed by
// `skin` (BonePiece::bone indexes it; a bone out of range stays at rest) and `modelToWorld`.
LimbHit findLimbHit(const std::vector<BonePiece>& pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin,
                    const glm::vec3& from, const glm::vec3& dir, float reach);

// A rest-space point of a piece moved to the world by a pose.
glm::vec3 limbPointInWorld(const BonePiece& piece, const glm::vec3& rest, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin);

// How far a rest-space point is from a piece's skin (its triangles), m.
float limbSkinDistance(const BonePiece& piece, const glm::vec3& rest);

// The point of a posed piece's skin nearest a world point (G1013: where a blow meets the skin).
struct LimbSkinPoint {
    bool found = false;     // false for a piece without faces
    glm::vec3 world{0.0f};  // on the posed skin
    glm::vec3 rest{0.0f};   // the same point in the piece's rest space
    float distance = 0.0f;  // m from the world point
};
// Nearest skin point of `piece` posed by `skin` and `modelToWorld` to `point`.
LimbSkinPoint nearestOnLimb(const BonePiece& piece, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin, const glm::vec3& point);

// What a client says it hit.
struct LimbHitClaim {
    uint16_t target = 0;     // the struck character (a game id: a player id, a net body id)
    uint8_t piece = 0;       // which of its bone pieces
    uint8_t by = 0;          // the player who struck
    float tick = 0.0f;       // the net tick the client was drawing (between snapshots: a fraction, 1/16 steps on the wire)
    glm::vec3 rest{0.0f};    // the point in the piece's rest space (1 mm on the wire)
    glm::vec3 seen{0.0f};    // where the client saw it, world space (1 mm on the wire): the host measures its own pose against it
};

// A blow the host knows: the weapon's or the fist's path at the claimed tick, as a segment with a radius.
struct LimbBlow {
    glm::vec3 a{0.0f}, b{0.0f};
    float radius = 0.05f;
};

// How strict the host is. Every number is the game's to change (Combat's online settings when G1013 wires it).
struct LimbHitRules {
    float onSkin = 0.01f;    // m: the claimed rest point at most this far from the piece's skin
    float blowSlack = 0.05f; // m: the posed point at most the blow's radius plus this from the blow's path
    float seenOff = 0.25f;   // m: the posed point at most this far from where the client saw it
};

// The host's answer to a claim.
struct LimbHitVerdict {
    bool ok = false;
    glm::vec3 world{0.0f};   // the point with the host's pose at the claimed tick
    float skinOff = 0.0f;    // m from the piece's skin
    float seenOff = 0.0f;    // m between the host's point and the client's: the host/client pose difference
    float blowOff = 0.0f;    // m outside the blow's radius (0 inside; 0 without a blow)
    const char* why = "";    // why not ("" when ok): "no such piece", "tick not kept", "not on the piece's skin",
                             // "away from where it was seen", "away from the blow"
};

// Judges a claim with the target's pieces and pose history; `blow` (optional) is the host's own path of the strike.
LimbHitVerdict judgeLimbHit(const LimbHitClaim& claim, const std::vector<BonePiece>& pieces, const LimbPoseHistory& history, const LimbHitRules& rules = {},
                            const LimbBlow* blow = nullptr);

} // namespace khy
