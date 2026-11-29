#include "Netting.h"
#include "khy/Index.h"

#include <algorithm>
#include <cmath>

namespace tennis {

namespace {

constexpr float kPi = 3.14159265358979f;

// How free the mesh is to give at (x, y): 0 at the posts and the ground,
// 1 in the middle of the mesh, less again up at the tape (its cable is
// tight; the mesh below it is loose).
float freedom(float x, float y) {
    const float fx = std::max(0.0f, 1.0f - (x / kPostX) * (x / kPostX));
    const float top = netHeight(x);
    const float u = std::clamp((y - kNetBottom) / std::max(0.05f, top - kNetBottom), 0.0f, 1.0f);
    const float rise = std::sin(0.5f * kPi * std::min(1.0f, 2.0f * u));
    const float tape = u > 0.5f ? 1.0f - 0.6f * (2.0f * u - 1.0f) : 1.0f;
    return fx * rise * tape;
}

} // namespace

NetLook& netLook() {
    static NetLook look;
    return look;
}

void NetPocket::take(const glm::vec3& at, const glm::vec3& vel, glm::vec3& pos) {
    side = vel.z < 0.0f ? 1.0f : -1.0f; // coming from +z, going -z
    holding = true;
    x = at.x;
    y = std::max(at.y, kBallRadius);
    depth = 0.0f;
    speed = std::abs(vel.z);
    strength = std::clamp(speed / 35.0f, 0.0f, 1.0f);
    pos = glm::vec3(at.x, y, side * kBallRadius);
}

bool NetPocket::hold(glm::vec3& pos, glm::vec3& vel, float gravity, float h) {
    if (!holding) return false;
    const NetLook& k = netLook();
    // Stiffer near the posts and the ground, where the mesh can't give.
    const float w = k.stiffness / std::sqrt(std::max(0.15f, freedom(x, y)));
    speed += (-w * w * depth - 2.0f * k.damping * w * speed) * h;
    depth += speed * h;
    // Along the mesh: the cords grab it.
    const float grip = std::exp(-k.slide * h);
    vel.x *= grip;
    vel.y = (vel.y - gravity * h) * grip;
    pos.x = std::clamp(pos.x + vel.x * h, -kPostX + kBallRadius, kPostX - kBallRadius);
    pos.y += vel.y * h;
    if (pos.y < kBallRadius) {
        pos.y = kBallRadius;
        vel.y = 0.0f;
    }
    x = pos.x;
    y = pos.y;
    if (depth <= 0.0f && speed <= 0.0f) {
        // Back at the plane and coming out: it lets go.
        holding = false;
        const float out = std::min(k.giveBack, -speed);
        depth = 0.0f;
        speed = -out * 1.5f; // the mesh swings on past the plane a little
        pos.z = side * (kBallRadius + 0.03f);
        vel.z = side * out;
        return true;
    }
    pos.z = side * (kBallRadius - depth);
    vel.z = -side * speed;
    return false;
}

void NetPocket::relax(float dt) {
    if (holding || still()) return;
    const NetLook& k = netLook();
    const int n = std::max(1, static_cast<int>(std::ceil(dt / 0.004f)));
    const float h = dt / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        speed += (-k.wobble * k.wobble * depth - 2.0f * k.wobbleDamping * k.wobble * speed) * h;
        depth += speed * h;
    }
    if (std::abs(depth) < 5e-4f && std::abs(speed) < 0.02f) {
        depth = 0.0f;
        speed = 0.0f;
    }
}

float NetPocket::dent(float px, float py) const {
    if (depth == 0.0f) return 0.0f;
    const float sx = 0.45f + 0.75f * strength, sy = 0.25f + 0.2f * strength;
    const float dx = (px - x) / sx, dy = (py - y) / sy;
    const float here = freedom(px, py), there = std::max(0.05f, freedom(x, y));
    return depth * std::exp(-(dx * dx + dy * dy)) * std::min(1.0f, here / there);
}

NetGrid netGrid(const NetPocket& pocket, const NetLook& look) {
    NetGrid g;
    g.columns = std::max(2, static_cast<int>(std::round(2.0f * kPostX / look.mesh)) + 1);
    g.rows = std::max(2, static_cast<int>(std::round((kNetHeightPost - kNetBottom) / look.mesh)) + 1);
    g.points.reserve(khy::toIndex(g.columns * g.rows));
    for (int c = 0; c < g.columns; ++c) {
        const float x = -kPostX + 2.0f * kPostX * static_cast<float>(c) / static_cast<float>(g.columns - 1);
        const float top = netHeight(x) - 0.03f; // under the tape
        for (int r = 0; r < g.rows; ++r) {
            const float y = kNetBottom + (top - kNetBottom) * static_cast<float>(r) / static_cast<float>(g.rows - 1);
            g.points.emplace_back(x, y, -pocket.side * pocket.dent(x, y));
        }
    }
    return g;
}

} // namespace tennis
