#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace khy {

// What a hit and the water do to a wheeled vehicle (G438; the idea of the racing demo's damage, games/racing README
// "Damage", made general and cheap: a handful of floats and a short dent list, no meshes). The physics side only
// needs `powerScale()` (RigidWorld::setVehiclePower) and `wheelGrip(i)` (setVehicleWheelGrip); a game draws the
// dents however it likes. vehicle.damage / vehicle.repair in Lua (docs/VEHICLES.md "Damage").
struct VehicleDamage {
    static constexpr int kMaxWheels = 8;
    static constexpr size_t kMaxDents = 24;

    // A dent: where it landed (body space), the way it was pushed, how deep (m).
    struct Dent {
        glm::vec3 at{0.0f}, dir{0.0f, 0.0f, 1.0f};
        float depth = 0.0f;
    };

    bool on = false;          // vehicle.damage(id, {on = true}); a vehicle that is off takes nothing
    float toughness = 1.0f;   // 2 = takes half the hurt
    float wadeDepth = 0.6f;   // m of water over the body's origin that floods the engine
    float health = 1.0f;      // 1 new .. 0 totalled
    float bent[kMaxWheels] = {};
    bool drowned = false;
    float wet = 0.0f;         // s the engine has been under (drowns at kDrownTime)
    int hits = 0;
    float cooldown = 0.0f;    // s until the next small hit counts
    float lastHit = 0.0f;     // m/s of the hardest hit this frame (0 none)
    std::vector<Dent> dents;
    bool dirty = true;        // the physics side wants its power and grips written again
    // The last 0.12 s of horizontal velocity (a bike's wheel cast meets a wall without the chassis reporting a contact, so
    // a crash is also read from how fast the vehicle was stopped or turned).
    struct Sample { glm::vec3 v{0.0f}; float t = 0.0f; };
    Sample history[16];
    int historyCount = 0;
    float clock = 0.0f;

    static constexpr float kMinSpeed = 2.5f; // m/s: softer touches cost nothing
    static constexpr float kDrownTime = 1.2f;

    bool totalled() const { return health <= 0.0f; } // out of health
    // Half the engine at zero health (like the racing demo), none once drowned or totalled.
    float powerScale() const { return (drowned || health <= 0.0f) ? 0.0f : 0.5f + 0.5f * health; }
    float wheelGrip(int wheel) const { return (wheel >= 0 && wheel < kMaxWheels) ? 1.0f - 0.5f * bent[wheel] : 1.0f; } // 1 = full grip, down to 0.5 for a bent wheel
    bool damaged() const { return health < 1.0f || drowned || !dents.empty(); } // anything wrong with it

    // A hit at `speed` (m/s along the contact normal) on body-space `local`, pushing the body along `into`.
    // `wheels` are the wheels' centres (body space) to bend the one the hit landed at. Returns the health lost.
    float hit(float speed, const glm::vec3& local, const glm::vec3& into, const std::vector<glm::vec3>& wheels) {
        if (!on || speed < kMinSpeed || totalled()) return 0.0f;
        if (cooldown > 0.0f && speed < 9.0f) return 0.0f;
        cooldown = 0.2f;
        lastHit = std::max(lastHit, speed);
        const float hurt = std::min(1.0f, std::pow(std::max(0.0f, speed - 3.0f), 1.35f) * 0.0085f / std::max(toughness, 0.05f));
        health = std::max(0.0f, health - hurt);
        ++hits;
        const float len = glm::length(into);
        Dent d;
        d.at = local;
        d.dir = len > 1e-4f ? into / len : glm::vec3(0.0f, 0.0f, 1.0f);
        d.depth = std::clamp((speed - kMinSpeed) * 0.016f / std::max(toughness, 0.05f), 0.01f, 0.22f);
        if (dents.size() >= kMaxDents) dents.erase(dents.begin()); // the oldest are the least visible
        dents.push_back(d);
        // A corner hit bends that wheel: less grip there, and the car pulls.
        for (size_t w = 0; w < wheels.size() && w < size_t(kMaxWheels); ++w)
            if (speed > 6.0f && glm::length(local - wheels[w]) < 0.9f) bent[w] = std::min(1.0f, bent[w] + (speed - 6.0f) * 0.025f / std::max(toughness, 0.05f));
        dirty = true;
        return hurt;
    }

    static constexpr float kWindow = 0.12f;      // s
    static constexpr float kMinVelocityHit = 4.0f; // m/s of velocity change inside the window: hard braking tops out near 1.5

    // Feeds this frame's velocity; returns the size of a sudden change (m/s, 0 none) and the way it pushed the vehicle.
    // The window is emptied on a hit, so one crash is read once.
    float impactFromVelocity(const glm::vec3& velocity, float dt, glm::vec3& pushed) {
        clock += dt;
        const glm::vec3 now(velocity.x, 0.0f, velocity.z); // its flat velocity
        int kept = 0;
        for (int i = 0; i < historyCount; ++i)
            if (clock - history[i].t <= kWindow) history[kept++] = history[i];
        historyCount = kept;
        float best = 0.0f;
        for (int i = 0; i < historyCount; ++i) {
            const float d = glm::length(now - history[i].v);
            if (d > best) {
                best = d;
                pushed = now - history[i].v;
            }
        }
        if (best >= kMinVelocityHit) {
            historyCount = 0;
            history[historyCount++] = { now, clock };
            return best;
        }
        if (historyCount == 16) {
            for (int i = 1; i < 16; ++i) history[i - 1] = history[i];
            --historyCount;
        }
        history[historyCount++] = { now, clock };
        return 0.0f;
    }

    // `under`: how deep the body's origin is under water (m, negative above it). Over the wade depth for
    // kDrownTime the engine is flooded: no power until repaired. Dries out of the count when it climbs out.
    void soak(float under, float dt) {
        if (!on || drowned) return;
        if (under > wadeDepth) {
            wet += dt;
            if (wet >= kDrownTime) {
                drowned = true;
                dirty = true;
            }
        } else {
            wet = std::max(0.0f, wet - 2.0f * dt);
        }
    }

    // Mends `amount` of health (1 = all). Wheels straighten twice as fast; full health clears the dents and
    // the flooded engine.
    void repair(float amount) {
        amount = std::clamp(amount, 0.0f, 1.0f);
        health = std::min(1.0f, health + amount);
        for (float& b : bent) b = std::max(0.0f, b - 2.0f * amount);
        if (health >= 1.0f) {
            dents.clear();
            drowned = false;
            wet = 0.0f;
            for (float& b : bent) b = 0.0f;
        }
        dirty = true;
    }
};

} // namespace khy
