#include "khy/WalkOut.h"

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

// Yaw in degrees (0 = +z, 90 = +x) of a flat direction, kept within 180 of `near` so a turn takes the short way.
float yawToward(const glm::vec3& d, float near) {
    float y = glm::degrees(std::atan2(d.x, d.z));
    while (y - near > 180.0f) y -= 360.0f;
    while (y - near < -180.0f) y += 360.0f;
    return y;
}

} // namespace

Timeline walkOutTimeline(const WalkOutSpec& spec) {
    Timeline tl;
    tl.wrap = WrapMode::Once;
    if (spec.actors.empty()) return tl;
    const float speed = std::max(0.2f, spec.speed);
    const glm::vec3 out = glm::length(glm::vec3(spec.out.x, 0.0f, spec.out.z)) > 1e-4f
                              ? glm::normalize(glm::vec3(spec.out.x, 0.0f, spec.out.z)) : glm::vec3(0.0f, 0.0f, 1.0f);
    float end = 0.0f, firstLine = -1.0f, firstDoor = -1.0f;
    for (size_t i = 0; i < spec.actors.size(); ++i) {
        const WalkOutSpec::Actor& a = spec.actors[i];
        float t = spec.stagger * static_cast<float>(i);
        auto clip = [&](const std::string& name, float seconds, bool loop, float until, float from = -1.0f) {
            if (name.empty() || seconds <= 0.0f) return;
            TimelineClip c;
            c.target = a.name;
            c.clip = name;
            c.start = from >= 0.0f ? from : t;
            c.end = until > 0.0f ? until : t + seconds;
            c.loop = loop;
            tl.addClip(c);
            if (!loop) t += seconds;
        };
        clip(spec.getUp, spec.getUpSeconds, false, -1.0f);
        clip(spec.stretch, spec.stretchSeconds, false, -1.0f);
        if (firstLine < 0.0f) firstLine = t;
        clip(spec.cheer, spec.cheerSeconds, false, -1.0f);
        // the walk: from, via..., door, out beyond
        std::vector<glm::vec3> pts{ a.from };
        for (const glm::vec3& v : spec.via) pts.push_back(glm::vec3(v.x, spec.heights ? v.y : a.from.y, v.z));
        pts.push_back(glm::vec3(spec.door.x, spec.heights ? spec.door.y : a.from.y, spec.door.z));
        pts.push_back(pts.back() + out * spec.beyond);
        const size_t pos = tl.addTrack(a.name, "position", ValueKind::Vec3);
        const size_t yaw = tl.addTrack(a.name, "yaw", ValueKind::Scalar);
        const float walkFrom = t;
        tl.addVec3Key(pos, 0.0f, a.from, Ease::Step);
        tl.addVec3Key(pos, t, a.from);
        float facing = a.yaw;
        tl.addScalarKey(yaw, 0.0f, facing, Ease::Step);
        for (size_t k = 1; k < pts.size(); ++k) {
            const glm::vec3 leg = pts[k] - pts[k - 1];
            const float len = glm::length(glm::vec3(leg.x, 0.0f, leg.z));
            if (len < 1e-3f) continue;
            const float turned = yawToward(leg, facing);
            tl.addScalarKey(yaw, t, facing, Ease::SmoothStep);
            tl.addScalarKey(yaw, t + std::min(0.3f, len / speed), turned);
            facing = turned;
            t += len / speed;
            tl.addVec3Key(pos, t, pts[k]);
            if (k == pts.size() - 2 && (firstDoor < 0.0f || t < firstDoor)) firstDoor = t;
        }
        // the walk loops from where the legs start to the end of the way (it started at the end before, a clip of no
        // length: the buddies glided out of the room with no walking, Kees 2026-12-09)
        clip(spec.walk, t - walkFrom, true, t, walkFrom);
        end = std::max(end, t);
    }
    if (!spec.line.empty()) tl.addEvent(std::max(0.0f, firstLine), "line", spec.line);
    tl.addEvent(std::max(0.0f, firstDoor - 0.3f), "light");
    tl.addEvent(end, "out");
    tl.setDuration(end + 0.1f);
    return tl;
}

} // namespace khy
