// Credit: see kke/MpmWater.h.
#include "kke/MpmWater.h"

#include "kke/Index.h"
#include "kke/Log.h"
#include "kke/MpmWaterGpu.h"
#include "kke/TaskPool.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace kke {

namespace {

constexpr size_t kGrain = 512;  // particles per task, at least
constexpr int kSlab = 3;        // cells a block is wide: its particles write 5 nodes across, so blocks two apart (6 on) never meet
// Bodies hold the grid half a cell out from their surface, as the walls
// do: water stops there instead of being pushed out of them every
// substep, which left a layer of stretched, pressureless water under a
// floating body (it got a sixth of its buoyancy).
constexpr float kBodyBand = 0.5f;

// Task 124: NaN and infinity carry through a sum, so one test covers a
// particle's whole state (mpm_common.glsl's finite3 does the same).
inline bool finite3(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Task 124b: the same test for a whole block of particles at once, so the
// guard costs a few vector instructions a block instead of a sum, three
// tests and a branch a particle. A float is NaN or infinite when its
// exponent bits are all ones; "big" also counts a value of 2^32 (4e9) or more
// (a grid speed no real water reaches; the G2P maths on anything below it
// stays finite). Bits, not float compares: a NaN fails every compare, and
// a fixed count lets the compiler vectorise the loop at -O2.
constexpr uint32_t kExponentBits = 0x7f800000u, kBigExponent = uint32_t(127 + 32) << 23;
template <size_t N, uint32_t Limit>
inline uint32_t outOfRangeBits(const float* f) {
    uint32_t bad = 0;
    for (size_t i = 0; i < N; ++i) bad |= uint32_t((std::bit_cast<uint32_t>(f[i]) & kExponentBits) >= Limit);
    return bad;
}
template <uint32_t Limit>
inline bool anyOutOfRange(const float* f, size_t count) {
    constexpr size_t kBlock = 64;
    uint32_t bad = 0;
    size_t i = 0;
    for (; i + kBlock <= count; i += kBlock) bad |= outOfRangeBits<kBlock, Limit>(f + i);
    for (; i < count; ++i) bad |= uint32_t((std::bit_cast<uint32_t>(f[i]) & kExponentBits) >= Limit);
    return bad != 0;
}
// NaN, infinite or 2^32 and up: what takes the per-particle test.
inline bool anyHuge(const float* f, size_t count) { return anyOutOfRange<kBigExponent>(f, count); }
static_assert(sizeof(glm::vec3) == 3 * sizeof(float) && sizeof(glm::vec4) == 4 * sizeof(float) && sizeof(glm::mat3) == 9 * sizeof(float),
              "the block checks read particle and grid arrays as packed floats");
// Particles checked together in step 1 (small, so they are still in L1
// when the step reads them again).
constexpr size_t kCheckBlock = 64;

// Quadratic B-spline weights of the three nodes around a particle on one
// axis; fx = its position in cells from the first node (0.5 .. 1.5).
inline glm::vec3 weightsOf(float fx) {
    const float a = 1.5f - fx, b = fx - 1.0f, c = fx - 0.5f;
    return glm::vec3(0.5f * a * a, 0.75f - b * b, 0.5f * c * c);
}

// Signed distance from p to a body (negative inside) and the outward
// normal there. engine/shaders/mpm_common.glsl has the same.
inline float bodyDistance(const glm::vec3& p, const glm::vec3& center, const glm::quat& rotation, const glm::vec3& half, bool sphere,
                          glm::vec3& normal) {
    const glm::vec3 r = p - center;
    if (sphere) {
        const float len = glm::length(r);
        normal = len > 1e-6f ? r / len : glm::vec3(0.0f, 1.0f, 0.0f);
        return len - half.x;
    }
    const glm::vec3 local = glm::conjugate(rotation) * r;
    const glm::vec3 d = glm::abs(local) - half;
    const glm::vec3 out = glm::max(d, glm::vec3(0.0f));
    const float outside = glm::length(out);
    glm::vec3 n;
    if (outside > 0.0f) {
        n = out / outside * glm::sign(local);
    } else {
        // Inside: out through the nearest face.
        const int axis = d.x > d.y ? (d.x > d.z ? 0 : 2) : (d.y > d.z ? 1 : 2);
        n = glm::vec3(0.0f);
        n[axis] = local[axis] < 0.0f ? -1.0f : 1.0f;
    }
    normal = rotation * n;
    return outside + std::min(std::max(d.x, std::max(d.y, d.z)), 0.0f);
}

// The rotation in F's polar decomposition (F = R S): Higham's iteration,
// a handful of steps from F (a solid particle's F stays near a rotation).
glm::mat3 rotationOf(const glm::mat3& F) {
    glm::mat3 R = F;
    for (int i = 0; i < 8; ++i) {
        const float det = glm::determinant(R);
        if (std::fabs(det) < 1e-8f) return glm::mat3(1.0f);
        R = 0.5f * (R + glm::transpose(glm::inverse(R)));
    }
    return R;
}

// Where a row along +x at (y, z) crosses triangle (a, b, c): the x of the
// crossing, or false. The row is nudged off edges by the caller's jitter.
bool rowCrossing(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float y, float z, float& x) {
    const glm::vec2 p(y, z), A(a.y, a.z), B(b.y, b.z), C(c.y, c.z);
    const float d = (B.x - A.x) * (C.y - A.y) - (C.x - A.x) * (B.y - A.y);
    if (std::fabs(d) < 1e-12f) return false;
    const float u = ((B.x - p.x) * (C.y - p.y) - (C.x - p.x) * (B.y - p.y)) / d;
    const float v = ((C.x - p.x) * (A.y - p.y) - (A.x - p.x) * (C.y - p.y)) / d;
    const float w = 1.0f - u - v;
    if (u < 0.0f || v < 0.0f || w < 0.0f) return false;
    x = u * a.x + v * b.x + w * c.x;
    return true;
}

float rand01(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

} // namespace

MpmWater::MpmWater(const Params& params) : m_params(params) {
    if (!(params.cellSize > 0.0f)) throw std::invalid_argument("MpmWater: cellSize must be > 0");
    const glm::vec3 size = params.boundsMax - params.boundsMin;
    if (!(size.x > 0.0f && size.y > 0.0f && size.z > 0.0f)) throw std::invalid_argument("MpmWater: boundsMax must be above boundsMin");
    m_dx = params.cellSize;
    m_invDx = 1.0f / m_dx;
    // Two cells of grid outside every wall: a particle at the wall still
    // has all its 3 x 3 x 3 nodes, and the outer two hold the wall.
    m_origin = params.boundsMin - glm::vec3(2.0f * m_dx);
    m_dims = glm::ivec3(glm::ceil(size * m_invDx)) + glm::ivec3(5);
    m_nodes = size_t(m_dims.x) * size_t(m_dims.y) * size_t(m_dims.z);
    if (m_nodes > params.maxNodes) throw std::invalid_argument("MpmWater: the tank needs more grid nodes than maxNodes (bigger cells or a smaller tank)");
    m_particleMass = params.density * m_dx * m_dx * m_dx / 8.0f;
    m_grid.assign(m_nodes, glm::vec4(0.0f));
    if (params.thermal) m_gridHeat.assign(m_nodes, 0.0f);
}

MpmWater::~MpmWater() = default;

void MpmWater::add(const glm::vec3& position, const glm::vec3& velocity) {
    add(position, velocity, Spawn{ m_params.ambientTemperature, false });
}

void MpmWater::add(const glm::vec3& position, const glm::vec3& velocity, const Spawn& spawn) {
    const bool solid = m_params.thermal && spawn.solid;
    m_x.push_back(glm::clamp(position, m_params.boundsMin, m_params.boundsMax));
    m_v.push_back(velocity);
    m_C.push_back(glm::mat3(0.0f));
    m_J.push_back(1.0f);
    m_T.push_back(m_params.thermal ? spawn.temperature : m_params.ambientTemperature);
    m_melt.push_back(solid ? 0.0f : 1.0f);
    m_solid.push_back(solid ? 1 : 0);
    m_F.push_back(glm::mat3(1.0f));
}

size_t MpmWater::solidCount() const { return static_cast<size_t>(std::count(m_solid.begin(), m_solid.end(), uint8_t(1))); }

size_t MpmWater::fillMesh(const std::vector<glm::vec3>& vertices, const std::vector<uint32_t>& indices, const glm::mat4& transform,
                          const Spawn& spawn, const glm::vec3& velocity) {
    if (vertices.empty() || indices.size() < 3) return 0;
    std::vector<glm::vec3> world(vertices.size());
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (size_t i = 0; i < vertices.size(); ++i) {
        world[i] = glm::vec3(transform * glm::vec4(vertices[i], 1.0f));
        lo = glm::min(lo, world[i]);
        hi = glm::max(hi, world[i]);
    }
    lo = glm::max(lo, m_params.boundsMin);
    hi = glm::min(hi, m_params.boundsMax);
    const float s = m_dx * 0.5f;
    const glm::ivec3 n = glm::ivec3(glm::ceil((hi - lo) / s - 1e-3f)); // points outside are left out by the crossing count
    if (n.x <= 0 || n.y <= 0 || n.z <= 0) return 0;
    size_t added = 0;
    std::vector<float> crossings;
    for (int z = 0; z < n.z; ++z)
        for (int y = 0; y < n.y; ++y) {
            // One row at a time: where it enters and leaves the mesh. The
            // row sits a hair off the lattice so it misses edges and corners.
            const float ry = lo.y + (float(y) + 0.5f) * s + 1.3e-5f, rz = lo.z + (float(z) + 0.5f) * s + 0.7e-5f;
            crossings.clear();
            for (size_t t = 0; t + 2 < indices.size(); t += 3) {
                const uint32_t ia = indices[t], ib = indices[t + 1], ic = indices[t + 2];
                if (ia >= world.size() || ib >= world.size() || ic >= world.size()) continue;
                float cx;
                if (rowCrossing(world[ia], world[ib], world[ic], ry, rz, cx)) crossings.push_back(cx);
            }
            if (crossings.size() < 2) continue;
            std::sort(crossings.begin(), crossings.end());
            for (int x = 0; x < n.x; ++x) {
                const float px = lo.x + (float(x) + 0.5f) * s;
                const size_t before = size_t(std::lower_bound(crossings.begin(), crossings.end(), px) - crossings.begin());
                if ((before & 1) == 0) continue; // outside
                const glm::vec3 jitter(rand01(m_rng) - 0.5f, rand01(m_rng) - 0.5f, rand01(m_rng) - 0.5f);
                add(glm::vec3(px, ry, rz) + jitter * (0.3f * s), velocity, spawn);
                ++added;
            }
        }
    return added;
}

size_t MpmWater::fill(const glm::vec3& min, const glm::vec3& max, const glm::vec3& velocity) {
    return fill(min, max, velocity, Spawn{ m_params.ambientTemperature, false });
}

size_t MpmWater::fill(const glm::vec3& min, const glm::vec3& max, const glm::vec3& velocity, const Spawn& spawn) {
    const glm::vec3 lo = glm::max(min, m_params.boundsMin), hi = glm::min(max, m_params.boundsMax);
    const float s = m_dx * 0.5f;
    const glm::ivec3 n = glm::ivec3(glm::floor((hi - lo) / s));
    if (n.x <= 0 || n.y <= 0 || n.z <= 0) return 0;
    const size_t count = size_t(n.x) * size_t(n.y) * size_t(n.z);
    m_x.reserve(m_x.size() + count);
    for (int z = 0; z < n.z; ++z)
        for (int y = 0; y < n.y; ++y)
            for (int x = 0; x < n.x; ++x) {
                const glm::vec3 jitter(rand01(m_rng) - 0.5f, rand01(m_rng) - 0.5f, rand01(m_rng) - 0.5f);
                add(lo + (glm::vec3(x, y, z) + 0.5f + jitter * 0.3f) * s, velocity, spawn);
            }
    return count;
}

void MpmWater::clear() {
    m_x.clear();
    m_v.clear();
    m_C.clear();
    m_J.clear();
    m_T.clear();
    m_melt.clear();
    m_solid.clear();
    m_F.clear();
    m_gpuValid = 0;
    m_gpuOwns = false;
    m_lastMaxSpeed = 0.0f;
}

void MpmWater::removeIf(const std::function<bool(size_t)>& pred) {
    if (m_gpuOwns && m_gpu) m_gpu->download(*this);
    m_gpuOwns = false;
    size_t w = 0;
    for (size_t i = 0; i < m_x.size(); ++i) {
        if (pred(i)) continue;
        m_x[w] = m_x[i];
        m_v[w] = m_v[i];
        m_C[w] = m_C[i];
        m_J[w] = m_J[i];
        m_T[w] = m_T[i];
        m_melt[w] = m_melt[i];
        m_solid[w] = m_solid[i];
        m_F[w] = m_F[i];
        ++w;
    }
    m_x.resize(w);
    m_v.resize(w);
    m_C.resize(w);
    m_J.resize(w);
    m_T.resize(w);
    m_melt.resize(w);
    m_solid.resize(w);
    m_F.resize(w);
    m_gpuValid = 0;
}

void MpmWater::setGpu(std::shared_ptr<MpmWaterGpu> gpu) {
    if (gpu == m_gpu) return;
    if (m_gpuOwns && m_gpu) m_gpu->download(*this);
    m_gpuOwns = false;
    m_gpuValid = 0;
    m_gpu = std::move(gpu);
}

int MpmWater::substepsFor(float dt) const {
    if (!(dt > 0.0f)) return 0;
    const float wave = m_params.thermal ? std::max(m_params.soundSpeed, m_params.solidSoundSpeed) : m_params.soundSpeed;
    const float speed = std::max(m_lastMaxSpeed, 1.0f) + wave;
    const float longest = m_params.cfl * m_dx / speed;
    const int n = static_cast<int>(std::ceil(dt / longest));
    return std::clamp(n, 1, std::max(1, m_params.maxSubsteps));
}

void MpmWater::beginStep() {
    m_particlesUnchecked = true; // the game may have changed them since the last step
    const size_t n = std::min(m_bodies.size(), kMaxBodies);
    m_proxies.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const Body& b = m_bodies[i];
        Proxy& p = m_proxies[i];
        p.position = b.position;
        p.rotation = glm::normalize(b.rotation);
        p.halfExtents = glm::max(b.halfExtents, glm::vec3(1e-4f));
        p.velocity = b.velocity;
        p.angularVelocity = b.angularVelocity;
        p.sphere = b.sphere;
        p.friction = std::clamp(b.friction, 0.0f, 1.0f);
        p.invMass = b.mass > 0.0f ? 1.0f / b.mass : 0.0f;
        if (b.mass > 0.0f) {
            const glm::vec3 h = p.halfExtents;
            const glm::vec3 inertia = b.sphere ? glm::vec3(0.4f * b.mass * h.x * h.x)
                                               : b.mass / 3.0f * glm::vec3(h.y * h.y + h.z * h.z, h.x * h.x + h.z * h.z, h.x * h.x + h.y * h.y);
            p.invInertia = 1.0f / glm::max(inertia, glm::vec3(1e-9f));
        } else {
            p.invInertia = glm::vec3(0.0f);
        }
        p.dv = p.dw = glm::vec3(0.0f);
    }
}

void MpmWater::endStep() {
    for (size_t i = 0; i < m_bodies.size(); ++i) {
        m_bodies[i].deltaVelocity = i < m_proxies.size() ? m_proxies[i].dv : glm::vec3(0.0f);
        m_bodies[i].deltaAngularVelocity = i < m_proxies.size() ? m_proxies[i].dw : glm::vec3(0.0f);
    }
}

void MpmWater::step(float dt) {
    const auto t0 = std::chrono::steady_clock::now();
    const int n = substepsFor(dt);
    beginStep();
    if (n > 0 && !m_x.empty()) {
        const bool gpuTakesIt = !m_params.thermal || m_heatZones.size() <= MpmWaterGpu::kMaxHeatZones;
        if (m_gpu && !gpuTakesIt && !m_gpuSkipLogged) {
            m_gpuSkipLogged = true;
            log::get("MpmWater")->info("more than {} heat zones: the water steps on the CPU", MpmWaterGpu::kMaxHeatZones);
        }
        if (m_gpu && gpuTakesIt) {
            if (m_gpu->step(*this, dt / float(n), n)) {
                ++m_stats.gpuSteps;
                m_gpuOwns = true;
            } else {
                ++m_stats.gpuLate; // the water waits a step
            }
        } else {
            stepCpu(dt / float(n), n);
        }
    }
    endStep();
    m_stats.substeps = n;
    m_stats.maxSpeed = m_lastMaxSpeed;
    m_stats.stepMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void MpmWater::stepOnCpu(float dt) {
    const auto t0 = std::chrono::steady_clock::now();
    const int n = substepsFor(dt);
    beginStep();
    if (n > 0 && !m_x.empty()) stepCpu(dt / float(n), n);
    endStep();
    m_stats.substeps = n;
    m_stats.maxSpeed = m_lastMaxSpeed;
    m_stats.stepMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

MpmWater::GpuCheck MpmWater::checkGpuStep(float dt) {
    GpuCheck check;
    const int n = substepsFor(dt);
    if (!m_gpu || m_x.empty() || n <= 0) {
        step(dt);
        return check;
    }
    if (m_gpuOwns) m_gpu->download(*this);
    m_gpuOwns = false;
    const std::vector<glm::vec3> x = m_x, v = m_v;
    const std::vector<glm::mat3> C = m_C, F = m_F;
    const std::vector<float> J = m_J, T = m_T, melt = m_melt;
    const std::vector<uint8_t> solid = m_solid;
    const float fastest = m_lastMaxSpeed;
    auto t0 = std::chrono::steady_clock::now();
    beginStep();
    for (int s = 0; s < n; ++s) substep(dt / float(n));
    auto t1 = std::chrono::steady_clock::now();
    const std::vector<glm::vec3> cpu = m_x;
    const std::vector<float> cpuT = m_T;
    const std::vector<uint8_t> cpuSolid = m_solid;
    m_x = x;
    m_v = v;
    m_C = C;
    m_J = J;
    m_F = F;
    m_T = T;
    m_melt = melt;
    m_solid = solid;
    m_lastMaxSpeed = fastest;
    m_gpuValid = 0;
    beginStep();
    // The check compares this very step: no pipelining for it.
    const bool pipelined = m_gpu->pipelined();
    m_gpu->setPipelined(false);
    const bool stepped = m_gpu->step(*this, dt / float(n), n);
    m_gpu->setPipelined(pipelined);
    if (stepped) {
        ++m_stats.gpuSteps;
        m_gpuOwns = true;
    } else {
        ++m_stats.gpuLate;
        return check;
    }
    auto t2 = std::chrono::steady_clock::now();
    endStep();
    m_stats.substeps = n;
    m_stats.maxSpeed = m_lastMaxSpeed;
    check.done = true;
    check.particles = m_x.size();
    double sum = 0.0;
    for (size_t p = 0; p < m_x.size(); ++p) {
        const float d = glm::length(m_x[p] - cpu[p]);
        check.maxDifference = std::max(check.maxDifference, d);
        sum += static_cast<double>(d);
    }
    check.meanDifference = static_cast<float>(sum / double(m_x.size()));
    if (m_params.thermal)
        for (size_t p = 0; p < m_x.size(); ++p) {
            check.maxTemperatureDifference = std::max(check.maxTemperatureDifference, std::fabs(m_T[p] - cpuT[p]));
            check.phaseMismatches += m_solid[p] != cpuSolid[p];
        }
    check.cpuMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    check.gpuMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    return check;
}

void MpmWater::stepCpu(float dt, int substeps) {
    if (m_gpuOwns && m_gpu) m_gpu->download(*this);
    m_gpuOwns = false;
    m_gpuValid = 0; // the GPU takes this step's result at its next step
    for (int s = 0; s < substeps; ++s) substep(dt);
}

void MpmWater::integrateBodies(float dt, const glm::vec3* impulse, const glm::vec3* angularImpulse) {
    for (size_t b = 0; b < m_proxies.size(); ++b) {
        Proxy& p = m_proxies[b];
        if (p.invMass > 0.0f) {
            const glm::vec3 dv = impulse[b] * p.invMass;
            const glm::mat3 R = glm::mat3_cast(p.rotation);
            const glm::vec3 dw = R * (p.invInertia * (glm::transpose(R) * angularImpulse[b]));
            p.velocity += dv + m_params.gravity * dt;
            p.angularVelocity += dw;
            p.dv += dv;
            p.dw += dw;
        }
        p.position += p.velocity * dt;
        const glm::quat spin(0.0f, p.angularVelocity.x, p.angularVelocity.y, p.angularVelocity.z);
        p.rotation = glm::normalize(p.rotation + (spin * p.rotation) * (0.5f * dt));
    }
}

void MpmWater::substep(float dt) {
    const size_t n = m_x.size();
    const float dx = m_dx, invDx = m_invDx;
    m_base.resize(n);
    m_affine.resize(n);
    m_speed.resize(n);
    m_hitBody.resize(n);
    m_hitImpulse.resize(n);
    m_hitAngular.resize(n);

    // 1. Each particle's first node, and the matrix it hands the grid:
    //    pressure from its volume (weakly compressible: p / rho =
    //    c^2 (1 - J)), viscosity from its velocity gradient, and the
    //    gradient itself (APIC). MLS-MPM folds them into one matrix.
    const float k = dt * 4.0f * invDx * invDx;
    const float c2 = m_params.soundSpeed * m_params.soundSpeed;
    const float nu = std::min(m_params.viscosity, 0.1f * dx * dx / dt); // more is unstable at this substep
    const float tension = std::max(0.0f, m_params.tension);
    // Solids (thermal): fixed corotated elasticity, as the Kirchhoff stress
    // over density: 2 mu (F - R) F^T + lambda (J - 1) J, mu and lambda
    // from the solid's wave speed and Poisson ratio.
    const bool thermal = m_params.thermal;
    const float cs2 = m_params.solidSoundSpeed * m_params.solidSoundSpeed, nuP = std::clamp(m_params.solidPoisson, 0.0f, 0.45f);
    const float mu = cs2 / (2.0f * (1.0f + nuP)), lambda = cs2 * nuP / ((1.0f + nuP) * (1.0f - 2.0f * nuP));
    const float solidNu = std::min(std::max(0.0f, m_params.solidDamping), 0.1f * dx * dx / dt);
    // Task 124: where a particle's 3 x 3 x 3 still fits in the grid (cells
    // from node 0). Particles stay inside the walls, two cells in, so this
    // only catches a broken one: a NaN or far-off position from the game,
    // which used to index outside the grid (a write anywhere in memory).
    const glm::vec3 cellLo(0.5f), cellHi = glm::vec3(m_dims) - 1.5625f;
    const glm::vec3 keepLo = m_params.boundsMin, keepHi = m_params.boundsMax;
    // Task 124b: one test per block of kCheckBlock particles; only a block
    // that fails it (a value NaN, infinite or 2^32 and up, so a sum below
    // can overflow only there) takes task 124's per-particle test and
    // repair, with the same result as before for any water. The
    // local position is monotonic in x, so the block's lowest and highest
    // x decide the range test exactly as each particle's own would.
    auto blockSane = [&](size_t b, size_t e) {
        const size_t c = e - b;
        if (anyHuge(&m_x[b].x, 3 * c) || anyHuge(&m_v[b].x, 3 * c) || anyHuge(&m_C[b][0].x, 9 * c) || anyHuge(&m_J[b], c)) return false;
        if (thermal && (anyHuge(&m_F[b][0].x, 9 * c) || anyHuge(&m_T[b], c) || anyHuge(&m_melt[b], c))) return false;
        glm::vec3 xLo = m_x[b], xHi = m_x[b];
        for (size_t p = b + 1; p < e; ++p) {
            xLo = glm::min(xLo, m_x[p]);
            xHi = glm::max(xHi, m_x[p]);
        }
        return !glm::any(glm::lessThan((xLo - m_origin) * invDx, cellLo)) && !glm::any(glm::greaterThan((xHi - m_origin) * invDx, cellHi));
    };
    // Which substeps test at all: the first of a step (the particles may
    // come from the game: add, fill, removeIf, a GPU download), and every
    // one with heat (a body or a heat zone can hand a NaN temperature
    // mid-step). Later liquid substeps take G2P's output, which is sane by
    // construction: velocity and gradient from a sane grid (or put to rest
    // when a node is not, see gridToParticles), the volume clamped, the
    // position a number inside the walls.
    const bool checkParticles = m_particlesUnchecked || thermal;
    m_particlesUnchecked = false;
    auto prepare = [&]<bool kCheck>(size_t begin, size_t end) {
        bool blockOk = true;
        for (size_t p = begin; p < end; ++p) {
            if constexpr (kCheck)
                if ((p - begin) % kCheckBlock == 0) blockOk = blockSane(p, std::min(end, p + kCheckBlock));
            glm::vec3 local = (m_x[p] - m_origin) * invDx;
            bool broken = false;
            if (!blockOk) [[unlikely]] {
                glm::vec3 state = m_x[p] + m_v[p] + m_C[p][0] + m_C[p][1] + m_C[p][2] + glm::vec3(m_J[p]);
                if (thermal) state += m_F[p][0] + m_F[p][1] + m_F[p][2] + glm::vec3(m_T[p] + m_melt[p]);
                broken = !finite3(state) || glm::any(glm::lessThan(local, cellLo)) || glm::any(glm::greaterThan(local, cellHi));
            }
            if (broken) [[unlikely]] {
                // Broken: back inside the walls (NaN at the low one), and at
                // rest if anything else is not a number.
                glm::vec3 x = m_x[p];
                for (int a = 0; a < 3; ++a) x[a] = std::isnan(x[a]) ? keepLo[a] : std::clamp(x[a], keepLo[a], keepHi[a]);
                m_x[p] = x;
                if (!finite3(m_v[p] + m_C[p][0] + m_C[p][1] + m_C[p][2] + glm::vec3(m_J[p]))) {
                    m_v[p] = glm::vec3(0.0f);
                    m_C[p] = glm::mat3(0.0f);
                    m_J[p] = 1.0f;
                }
                if (thermal && !finite3(m_F[p][0] + m_F[p][1] + m_F[p][2] + glm::vec3(m_T[p] + m_melt[p]))) {
                    m_F[p] = glm::mat3(1.0f);
                    m_T[p] = m_params.ambientTemperature;
                    m_melt[p] = m_solid[p] ? 0.0f : 1.0f;
                }
                local = (m_x[p] - m_origin) * invDx;
            }
            m_base[p] = glm::ivec3(glm::floor(local - 0.5f));
            const glm::mat3& C = m_C[p];
            if (thermal && m_solid[p]) {
                const glm::mat3& F = m_F[p];
                const float J = glm::determinant(F);
                const glm::mat3 tau = 2.0f * mu * (F - rotationOf(F)) * glm::transpose(F) + glm::mat3(lambda * (J - 1.0f) * J);
                m_affine[p] = -k * (tau + solidNu * (C + glm::transpose(C))) + C;
                continue;
            }
            const float pressure = c2 * std::max(1.0f - m_J[p], -tension);
            m_affine[p] = k * (glm::mat3(pressure) - nu * (C + glm::transpose(C))) + C;
        }
    };
    if (checkParticles)
        TaskPool::forRanges(m_pool, n, kGrain, [&](size_t begin, size_t end) { prepare.template operator()<true>(begin, end); });
    else
        TaskPool::forRanges(m_pool, n, kGrain, [&](size_t begin, size_t end) { prepare.template operator()<false>(begin, end); });

    // 2. The nodes it touches, and the particles by slab.
    glm::ivec3 lo(INT32_MAX), hi(INT32_MIN);
    for (size_t p = 0; p < n; ++p) {
        lo = glm::min(lo, m_base[p]);
        hi = glm::max(hi, m_base[p]);
    }
    hi += glm::ivec3(2);
    lo = glm::max(lo, glm::ivec3(0));
    hi = glm::min(hi, m_dims - 1);
    m_lo = lo;
    m_hi = hi;
    // Blocks of kSlab x kSlab cells across the water's two longest sides
    // (full height or depth along the third), in four colours by the
    // parity of their two block coordinates: blocks of one colour write
    // nodes far apart, so they run side by side.
    const glm::ivec3 extent = hi - lo;
    const int axisA = extent.x >= extent.y && extent.x >= extent.z ? 0 : (extent.y >= extent.z ? 1 : 2);
    const int axisB = axisA == 0 ? (extent.y >= extent.z ? 1 : 2) : (axisA == 1 ? (extent.x >= extent.z ? 0 : 2) : (extent.x >= extent.y ? 0 : 1));
    const int blocksA = extent[axisA] / kSlab + 1, blocksB = extent[axisB] / kSlab + 1;
    const int blocks = blocksA * blocksB;
    auto blockOf = [&](size_t p) {
        return size_t((m_base[p][axisA] - lo[axisA]) / kSlab) * size_t(blocksB) + size_t((m_base[p][axisB] - lo[axisB]) / kSlab);
    };
    m_slabStart.assign(size_t(blocks) + 1, 0);
    for (size_t p = 0; p < n; ++p) ++m_slabStart[blockOf(p) + 1];
    for (int s = 0; s < blocks; ++s) m_slabStart[size_t(s) + 1] += m_slabStart[size_t(s)];
    m_order.resize(n);
    {
        std::vector<uint32_t>& cursor = m_slabCursor;
        cursor.assign(m_slabStart.begin(), m_slabStart.end() - 1);
        for (size_t p = 0; p < n; ++p) m_order[cursor[blockOf(p)]++] = static_cast<uint32_t>(p);
    }
    const int layers = hi.z - lo.z + 1;
    const size_t rowLen = toIndex(hi.x - lo.x + 1);
    auto node = [&](int x, int y, int z) { return (size_t(z) * size_t(m_dims.y) + size_t(y)) * size_t(m_dims.x) + size_t(x); };

    // 3. Clear the nodes this substep uses.
    TaskPool::forRanges(m_pool, size_t(layers), 1, [&](size_t begin, size_t end) {
        for (size_t l = begin; l < end; ++l)
            for (int y = lo.y; y <= hi.y; ++y) {
                std::memset(&m_grid[node(lo.x, y, lo.z + int(l))], 0, rowLen * sizeof(glm::vec4));
                if (thermal) std::memset(&m_gridHeat[node(lo.x, y, lo.z + int(l))], 0, rowLen * sizeof(float));
            }
    });

    // 4. Particles -> grid, one colour of blocks after another; every node
    //    sums its particles in the same order on any thread count.
    auto scatterSlab = [&](size_t s) {
        for (uint32_t i = m_slabStart[s]; i < m_slabStart[s + 1]; ++i) {
            const uint32_t p = m_order[i];
            const glm::ivec3 base = m_base[p];
            const glm::vec3 fx = (m_x[p] - m_origin) * invDx - glm::vec3(base);
            const glm::vec3 w[3] = { weightsOf(fx.x), weightsOf(fx.y), weightsOf(fx.z) };
            // v + A (node - x): A's columns times the node's offset, built
            // up along the loops instead of a matrix product per node.
            const glm::mat3& A = m_affine[p];
            const glm::vec3 v0 = m_v[p] - A * (fx * dx);
            const glm::vec3 ax = A[0] * dx, ay = A[1] * dx, az = A[2] * dx;
            const size_t strideY = size_t(m_dims.x), strideZ = size_t(m_dims.x) * size_t(m_dims.y);
            const size_t first = node(base.x, base.y, base.z);
            if (thermal) {
                const float T = m_T[p];
                for (int c = 0; c < 3; ++c)
                    for (int b = 0; b < 3; ++b) {
                        float* row = &m_gridHeat[first + size_t(c) * strideZ + size_t(b) * strideY];
                        const float wbc = w[1][b] * w[2][c] * T;
                        for (int a = 0; a < 3; ++a) row[a] += w[0][a] * wbc;
                    }
            }
            for (int c = 0; c < 3; ++c) {
                const glm::vec3 vc = v0 + az * float(c);
                for (int b = 0; b < 3; ++b) {
                    const glm::vec3 vb = vc + ay * float(b);
                    const float wbc = w[1][b] * w[2][c];
                    glm::vec4* row = &m_grid[first + size_t(c) * strideZ + size_t(b) * strideY];
                    for (int a = 0; a < 3; ++a) {
                        const float weight = w[0][a] * wbc;
                        row[a] += glm::vec4(weight * (vb + ax * float(a)), weight);
                    }
                }
            }
        }
    };
    std::vector<uint32_t>& colour = m_colourBlocks;
    for (int c = 0; c < 4; ++c) {
        colour.clear();
        for (int a = c & 1; a < blocksA; a += 2)
            for (int b = c >> 1; b < blocksB; b += 2) {
                const size_t s = size_t(a) * size_t(blocksB) + size_t(b);
                if (m_slabStart[s + 1] > m_slabStart[s]) colour.push_back(static_cast<uint32_t>(s));
            }
        if (m_pool && m_pool->workers() > 1 && colour.size() > 1) m_pool->run(colour.size(), [&](size_t i) { scatterSlab(colour[i]); });
        else
            for (uint32_t s : colour) scatterSlab(s);
    }

    // 5. Grid velocities: momentum / mass, gravity, then bodies and walls
    //    stop what moves into them. What the bodies stop, they receive,
    //    summed per layer and then layer by layer (same order on any
    //    thread count).
    const size_t bodies = m_proxies.size();
    m_layerImpulse.assign(size_t(layers) * bodies * 2, glm::vec3(0.0f));
    m_layerBroken.assign(size_t(layers), 0);
    const glm::vec3 g = m_params.gravity * dt;
    const glm::vec3 wallLo = m_params.boundsMin, wallHi = m_params.boundsMax;
    // Nodes on the wall and past it hold it: particles then stop half a
    // cell short of it instead of piling up flat against it.
    const float wallBand = 0.5f * dx;
    const float wallKeep = 1.0f - std::clamp(m_params.wallFriction, 0.0f, 1.0f);
    const float pm = m_particleMass;
    TaskPool::forRanges(m_pool, size_t(layers), 1, [&](size_t begin, size_t end) {
        for (size_t l = begin; l < end; ++l) {
            const int z = lo.z + int(l);
            glm::vec3* imp = bodies ? &m_layerImpulse[l * bodies * 2] : nullptr;
            for (int y = lo.y; y <= hi.y; ++y) {
                for (int x = lo.x; x <= hi.x; ++x) {
                    glm::vec4& gn = m_grid[node(x, y, z)];
                    if (gn.w <= 0.0f) {
                        gn = glm::vec4(0.0f);
                        if (thermal) m_gridHeat[node(x, y, z)] = 0.0f;
                        continue;
                    }
                    if (thermal) m_gridHeat[node(x, y, z)] /= gn.w; // the nodes' temperature
                    glm::vec3 v = glm::vec3(gn) / gn.w + g;
                    const glm::vec3 pos = m_origin + glm::vec3(x, y, z) * dx;
                    for (size_t b = 0; b < bodies; ++b) {
                        const Proxy& pr = m_proxies[b];
                        glm::vec3 nrm;
                        if (bodyDistance(pos, pr.position, pr.rotation, pr.halfExtents, pr.sphere, nrm) >= kBodyBand * dx) continue;
                        const glm::vec3 r = pos - pr.position;
                        const glm::vec3 vb = pr.velocity + glm::cross(pr.angularVelocity, r);
                        const glm::vec3 vr = v - vb;
                        const float vn = glm::dot(vr, nrm);
                        if (vn >= 0.0f) continue; // leaving the body: free
                        glm::vec3 vt = vr - vn * nrm;
                        const float lt = glm::length(vt);
                        if (pr.friction > 0.0f && lt > 0.0f) vt *= std::max(0.0f, 1.0f + pr.friction * vn / lt);
                        const glm::vec3 vnew = vb + vt;
                        if (pr.invMass > 0.0f) {
                            const glm::vec3 J = (gn.w * pm) * (v - vnew);
                            imp[b * 2] += J;
                            imp[b * 2 + 1] += glm::cross(r, J);
                        }
                        v = vnew;
                    }
                    // Walls: no flow out through them (slip, or friction along them).
                    bool hit[3] = { false, false, false };
                    for (int a = 0; a < 3; ++a) {
                        if ((pos[a] < wallLo[a] + wallBand && v[a] < 0.0f) || (pos[a] > wallHi[a] - wallBand && v[a] > 0.0f)) {
                            v[a] = 0.0f;
                            hit[a] = true;
                        }
                    }
                    if (wallKeep < 1.0f && (hit[0] || hit[1] || hit[2]))
                        for (int a = 0; a < 3; ++a)
                            if (!hit[a]) v[a] *= wallKeep;
                    gn = glm::vec4(v, gn.w);
                }
                // Task 124b: a node no sane step gives (NaN, infinite or
                // 2^32 m/s and up) sends this substep's G2P down the
                // guarded path; one vector test a row.
                if (anyHuge(&m_grid[node(lo.x, y, z)].x, 4 * rowLen)) [[unlikely]]
                    m_layerBroken[l] = 1;
            }
        }
    });
    const bool gridBroken = std::find(m_layerBroken.begin(), m_layerBroken.end(), uint8_t(1)) != m_layerBroken.end();
    if (bodies) {
        m_bodyImpulse.assign(bodies * 2, glm::vec3(0.0f));
        for (int l = 0; l < layers; ++l)
            for (size_t i = 0; i < bodies * 2; ++i) m_bodyImpulse[i] += m_layerImpulse[size_t(l) * bodies * 2 + i];
        std::vector<glm::vec3> lin(bodies), ang(bodies);
        for (size_t b = 0; b < bodies; ++b) {
            lin[b] = m_bodyImpulse[b * 2];
            ang[b] = m_bodyImpulse[b * 2 + 1];
        }
        integrateBodies(dt, lin.data(), ang.data());
    }

    // 6. Grid -> particles: velocity and its gradient (APIC), volume, move;
    //    then out of bodies and inside the walls.
    // J follows the particle's real volume, stretched or squeezed (spray far
    // apart, then landing, comes back to 1): only the pull it gives is capped.
    const float jMin = 0.6f, jMax = 4.0f;
    const float diffuse = std::min(1.0f, 4.0f * std::max(0.0f, m_params.thermalDiffusivity) * invDx * invDx * dt);
    const float ambient = std::min(1.0f, std::max(0.0f, m_params.ambientRate) * dt);
    const float tm = m_params.meltPoint, latent = std::max(1e-3f, m_params.latentHeat);
    const float maxSpeed = m_params.maxSpeed;
    // Task 124b: with every node sane (below 2^32, so nothing here can
    // overflow) the velocity and its gradient a particle takes are sane
    // too: the per-particle test runs only when a node is not.
    auto gridToParticles = [&]<bool kGuard>(size_t begin, size_t end) {
        for (size_t p = begin; p < end; ++p) {
            const glm::ivec3 base = m_base[p];
            const glm::vec3 fx = (m_x[p] - m_origin) * invDx - glm::vec3(base);
            const glm::vec3 w[3] = { weightsOf(fx.x), weightsOf(fx.y), weightsOf(fx.z) };
            // B = sum of w gv (node - x)^T = dx (sum of w gv (a, b, c)^T - v fx^T):
            // three weighted sums instead of an outer product per node.
            glm::vec3 v(0.0f), sa(0.0f), sb(0.0f), sc(0.0f);
            const size_t strideY = size_t(m_dims.x), strideZ = size_t(m_dims.x) * size_t(m_dims.y);
            const size_t first = node(base.x, base.y, base.z);
            float gridT = 0.0f;
            if (thermal)
                for (int c = 0; c < 3; ++c)
                    for (int b = 0; b < 3; ++b) {
                        const float* row = &m_gridHeat[first + size_t(c) * strideZ + size_t(b) * strideY];
                        const float wbc = w[1][b] * w[2][c];
                        for (int a = 0; a < 3; ++a) gridT += w[0][a] * wbc * row[a];
                    }
            for (int c = 0; c < 3; ++c)
                for (int b = 0; b < 3; ++b) {
                    const float wbc = w[1][b] * w[2][c];
                    const glm::vec4* row = &m_grid[first + size_t(c) * strideZ + size_t(b) * strideY];
                    glm::vec3 r(0.0f);
                    for (int a = 0; a < 3; ++a) {
                        const glm::vec3 wv = (w[0][a] * wbc) * glm::vec3(row[a]);
                        r += wv;
                        sa += wv * float(a);
                    }
                    v += r;
                    sb += r * float(b);
                    sc += r * float(c);
                }
            const glm::mat3 B = dx * (glm::mat3(sa, sb, sc) - glm::outerProduct(v, fx));
            const glm::mat3 Cg = (4.0f * invDx * invDx) * B;
            float J = m_J[p] * (1.0f + dt * (Cg[0][0] + Cg[1][1] + Cg[2][2]));
            J = std::clamp(J, jMin, jMax);
            if (thermal && m_solid[p]) {
                // A solid follows its own deformation; a badly crushed one
                // (a body landed hard on it) is put back to a sane shape.
                glm::mat3 F = (glm::mat3(1.0f) + dt * Cg) * m_F[p];
                const float det = glm::determinant(F);
                if (!(det > 0.2f && det < 5.0f)) F = rotationOf(F);
                m_F[p] = F;
                J = glm::determinant(F);
            }
            // Task 124 (as mpm_g2p.comp): a particle this step broke goes to
            // rest where it was, before a body or a wall test sees a NaN.
            glm::mat3 C = Cg;
            if constexpr (kGuard) {
                if (!finite3(v + C[0] + C[1] + C[2] + glm::vec3(J))) {
                    v = glm::vec3(0.0f);
                    C = glm::mat3(0.0f);
                    J = 1.0f;
                    if (thermal && m_solid[p]) m_F[p] = glm::mat3(1.0f);
                }
            }
            glm::vec3 x = m_x[p] + dt * v;
            // A particle the grid still carries into a body is put back on
            // its surface, and the body gets the momentum it stops (most of
            // the pressure a body feels arrives this way).
            int32_t hit = -1;
            glm::vec3 hitJ(0.0f), hitL(0.0f);
            for (size_t b = 0; b < bodies; ++b) {
                const Proxy& pr = m_proxies[b];
                glm::vec3 nrm;
                const float d = bodyDistance(x, pr.position, pr.rotation, pr.halfExtents, pr.sphere, nrm);
                if (d >= 0.0f) continue;
                x -= nrm * d;
                const glm::vec3 vb = pr.velocity + glm::cross(pr.angularVelocity, x - pr.position);
                const float vn = glm::dot(v - vb, nrm);
                if (vn < 0.0f) {
                    v -= vn * nrm;
                    if (pr.invMass > 0.0f) {
                        hit = static_cast<int32_t>(b);
                        hitJ = (pm * vn) * nrm;
                        hitL = glm::cross(x - pr.position, hitJ);
                    }
                }
            }
            if (thermal) {
                // Heat: from the neighbours (through the grid), the air,
                // heat zones and hot or cold bodies close by.
                float T = m_T[p];
                T += (gridT - T) * diffuse;
                if (ambient > 0.0f) T += (m_params.ambientTemperature - T) * ambient;
                for (const MpmHeatZone& z : m_heatZones)
                    if (x.x >= z.min.x && x.y >= z.min.y && x.z >= z.min.z && x.x <= z.max.x && x.y <= z.max.y && x.z <= z.max.z)
                        T += (z.temperature - T) * std::min(1.0f, z.rate * dt);
                for (size_t b = 0; b < bodies; ++b) {
                    const Body& body = m_bodies[b];
                    if (body.heatRate <= 0.0f) continue;
                    const Proxy& pr = m_proxies[b];
                    glm::vec3 nrm;
                    if (bodyDistance(x, pr.position, pr.rotation, pr.halfExtents, pr.sphere, nrm) < dx)
                        T += (body.temperature - T) * std::min(1.0f, body.heatRate * dt);
                }
                // Latent heat: at the melting point, heat goes into melting
                // (or comes out of setting) before the temperature moves on.
                float melt = m_melt[p];
                if (T > tm && melt < 1.0f) {
                    const float take = std::min(T - tm, (1.0f - melt) * latent);
                    melt += take / latent;
                    T -= take;
                } else if (T < tm && melt > 0.0f) {
                    const float give = std::min(tm - T, melt * latent);
                    melt -= give / latent;
                    T += give;
                }
                if (m_solid[p] && melt >= 1.0f) {
                    m_solid[p] = 0; // melted: flows from now on, keeping its volume
                    m_F[p] = glm::mat3(1.0f);
                } else if (!m_solid[p] && melt <= 0.0f) {
                    m_solid[p] = 1; // set: holds the shape it has now, at the squeeze it has now
                    m_F[p] = glm::mat3(std::cbrt(J));
                }
                m_T[p] = T;
                m_melt[p] = melt;
            }
            m_hitBody[p] = hit;
            m_hitImpulse[p] = hitJ;
            m_hitAngular[p] = hitL;
            // "Not at or above the low wall", so a NaN (a broken body's
            // push) lands on the wall too: after this every particle is a
            // number inside the walls (task 124b leans on it).
            for (int a = 0; a < 3; ++a) {
                if (!(x[a] >= wallLo[a])) {
                    x[a] = wallLo[a];
                    v[a] = std::max(v[a], 0.0f);
                } else if (x[a] > wallHi[a]) {
                    x[a] = wallHi[a];
                    v[a] = std::min(v[a], 0.0f);
                }
            }
            float speed = glm::length(v);
            if (speed > maxSpeed) {
                v *= maxSpeed / speed;
                speed = maxSpeed;
            }
            m_x[p] = x;
            m_v[p] = v;
            m_C[p] = C;
            m_J[p] = J;
            m_speed[p] = speed;
        }
    };
    if (gridBroken) [[unlikely]]
        TaskPool::forRanges(m_pool, n, kGrain, [&](size_t begin, size_t end) { gridToParticles.template operator()<true>(begin, end); });
    else
        TaskPool::forRanges(m_pool, n, kGrain, [&](size_t begin, size_t end) { gridToParticles.template operator()<false>(begin, end); });
    float fastest = 0.0f;
    for (size_t p = 0; p < n; ++p) fastest = std::max(fastest, m_speed[p]);
    if (bodies) {
        // What the particles stopped, in particle order (the same on any
        // thread count); the bodies take it now, without moving.
        std::vector<glm::vec3> lin(bodies, glm::vec3(0.0f)), ang(bodies, glm::vec3(0.0f));
        for (size_t p = 0; p < n; ++p) {
            if (m_hitBody[p] < 0) continue;
            lin[size_t(m_hitBody[p])] += m_hitImpulse[p];
            ang[size_t(m_hitBody[p])] += m_hitAngular[p];
        }
        integrateBodies(0.0f, lin.data(), ang.data());
    }
    m_lastMaxSpeed = fastest;
}

} // namespace kke
