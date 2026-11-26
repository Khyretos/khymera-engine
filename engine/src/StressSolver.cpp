// Credit: see kke/StressSolver.h.
#include "kke/StressSolver.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kke {

namespace {

// [r]x [r]x as a matrix (r x (r x v) = this * v).
glm::mat3 crossSquared(const glm::vec3& r) {
    const glm::mat3 c(glm::vec3(0.0f, r.z, -r.y), glm::vec3(-r.z, 0.0f, r.x), glm::vec3(r.y, -r.x, 0.0f)); // columns
    return c * c;
}

double dot1(const glm::vec3& a, const glm::vec3& b) { return double(a.x) * double(b.x) + double(a.y) * double(b.y) + double(a.z) * double(b.z); }

} // namespace

void StressSolver::prepare() {
    m_resume = false;
    const size_t n = nodes.size();
    m_invMass.assign(n, 0.0f);
    m_invInertia.assign(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const Node& nd = nodes[i];
        if (nd.anchor) continue;
        const float m = std::max(nd.mass, 1e-3f);
        const float s = std::max(nd.size, 1e-3f);
        m_invMass[i] = 1.0f / m;
        m_invInertia[i] = 6.0f / (m * s * s); // a cube: I = m s^2 / 6
    }
    m_prep.assign(bonds.size(), Prepared{});
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Bond& b = bonds[k];
        Prepared& p = m_prep[k];
        if (b.broken || b.a == b.b || b.a >= n || b.b >= n) continue;
        const float ima = m_invMass[b.a], imb = m_invMass[b.b];
        if (ima == 0.0f && imb == 0.0f) continue; // anchor to anchor: nothing to carry
        p.active = true;
        p.ra = b.centre - nodes[b.a].position;
        p.rb = b.centre - nodes[b.b].position;
        const glm::mat3 k3 = glm::mat3(ima + imb) - m_invInertia[b.a] * crossSquared(p.ra) - m_invInertia[b.b] * crossSquared(p.rb);
        const float ka = m_invInertia[b.a] + m_invInertia[b.b];
        p.linearInverse = glm::inverse(k3);
        p.angularInverse = ka > 0.0f ? 1.0f / ka : 0.0f;
        p.wl = std::max(b.area * std::max(b.stiffness, 1e-3f), 1e-6f);
    }
}

void StressSolver::resetForces() {
    m_resume = false;
    for (Bond& b : bonds) b.force = b.torque = glm::vec3(0.0f);
}

double StressSolver::apply(const std::vector<glm::vec3>& x, std::vector<glm::vec3>& y) {
    const size_t n = nodes.size();
    m_dv.assign(n, glm::vec3(0.0f));
    m_dw.assign(n, glm::vec3(0.0f));
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) continue;
        const Bond& b = bonds[k];
        const glm::vec3& f = x[2 * k];
        const glm::vec3& t = x[2 * k + 1];
        m_dv[b.b] += m_invMass[b.b] * f;
        m_dw[b.b] += m_invInertia[b.b] * (glm::cross(p.rb, f) + t);
        m_dv[b.a] -= m_invMass[b.a] * f;
        m_dw[b.a] -= m_invInertia[b.a] * (glm::cross(p.ra, f) + t);
    }
    double xy = 0.0;
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Prepared& p = m_prep[k];
        if (!p.active) {
            y[2 * k] = y[2 * k + 1] = glm::vec3(0.0f);
            xy += dot1(x[2 * k], y[2 * k]);
            xy += dot1(x[2 * k + 1], y[2 * k + 1]);
            continue;
        }
        const Bond& b = bonds[k];
        y[2 * k] = (m_dv[b.b] + glm::cross(m_dw[b.b], p.rb)) - (m_dv[b.a] + glm::cross(m_dw[b.a], p.ra));
        y[2 * k + 1] = m_dw[b.b] - m_dw[b.a];
        xy += dot1(x[2 * k], y[2 * k]);
        xy += dot1(x[2 * k + 1], y[2 * k + 1]);
    }
    return xy;
}

StressSolver::Result StressSolver::solve(int maxIterations, float tolerance) {
    Result res;
    if (m_prep.size() != bonds.size() || m_invMass.size() != nodes.size()) prepare();
    const size_t m = bonds.size() * 2;
    const float g = std::max(glm::length(gravity), 1e-6f);
    float meanArea = 0.0f;
    size_t active = 0;
    for (size_t k = 0; k < bonds.size(); ++k)
        if (m_prep[k].active) {
            meanArea += m_prep[k].wl;
            ++active;
        }
    meanArea = active ? meanArea / float(active) : 1.0f;
    // The turning left is measured as motion at the edge of the joint.
    m_lever.resize(bonds.size());
    for (size_t k = 0; k < bonds.size(); ++k) m_lever[k] = std::sqrt(std::max(bonds[k].area, 1e-8f));
    auto residualOf = [&](const std::vector<glm::vec3>& r) {
        float worst = 0.0f;
        for (size_t k = 0; k < bonds.size(); ++k) {
            if (!m_prep[k].active) continue;
            worst = std::max({ worst, glm::length(r[2 * k]), glm::length(r[2 * k + 1]) * m_lever[k] });
        }
        return worst / g;
    };
    // z = P r, returning r . z (summed in order).
    auto precondition = [&](const std::vector<glm::vec3>& r, std::vector<glm::vec3>& z) {
        double rz = 0.0;
        for (size_t k = 0; k < bonds.size(); ++k) {
            const Prepared& p = m_prep[k];
            // Scaled by stiffness: conjugate gradients only ever add
            // multiples of these, so stiff joints end up carrying more.
            const float wl = p.wl / meanArea;
            z[2 * k] = p.active ? (wl * p.linearInverse) * r[2 * k] : glm::vec3(0.0f);
            z[2 * k + 1] = p.active ? (wl * wl * p.angularInverse) * r[2 * k + 1] : glm::vec3(0.0f);
            rz += dot1(r[2 * k], z[2 * k]);
            rz += dot1(r[2 * k + 1], z[2 * k + 1]);
        }
        return rz;
    };
    auto store = [&] {
        for (size_t k = 0; k < bonds.size(); ++k) {
            Bond& b = bonds[k];
            if (!m_prep[k].active) {
                b.force = b.torque = glm::vec3(0.0f);
                continue;
            }
            b.force = m_x[2 * k];
            b.torque = m_x[2 * k + 1];
        }
    };
    if (!m_resume || m_x.size() != m) {
        m_x.assign(m, glm::vec3(0.0f));
        m_rhs.assign(m, glm::vec3(0.0f));
        m_r.resize(m);
        m_z.resize(m);
        m_p.resize(m);
        m_ap.resize(m);
        // One second of gravity on every node that can move: the bonds must undo it.
        for (size_t k = 0; k < bonds.size(); ++k) {
            if (!m_prep[k].active) continue;
            const Bond& b = bonds[k];
            const glm::vec3 va = nodes[b.a].anchor ? glm::vec3(0.0f) : gravity;
            const glm::vec3 vb = nodes[b.b].anchor ? glm::vec3(0.0f) : gravity;
            m_rhs[2 * k] = -(vb - va);
            m_x[2 * k] = warmStart ? b.force : glm::vec3(0.0f);
            m_x[2 * k + 1] = warmStart ? b.torque : glm::vec3(0.0f);
        }
        apply(m_x, m_ap);
        for (size_t i = 0; i < m; ++i) m_r[i] = m_rhs[i] - m_ap[i];
        res.residual = residualOf(m_r);
        if (res.residual <= tolerance) {
            res.converged = true;
            store();
            return res;
        }
        m_rz = precondition(m_r, m_z);
        m_p = m_z;
        m_resume = true;
    }
    res.residual = residualOf(m_r);
    for (int it = 0; it < maxIterations && res.residual > tolerance; ++it) {
        const double pap = apply(m_p, m_ap);
        if (!(pap > 1e-30)) break;
        const float alpha = float(m_rz / pap);
        // The step and the residual in one pass over the bonds.
        float worst = 0.0f;
        for (size_t k = 0; k < bonds.size(); ++k) {
            for (size_t i = 2 * k; i < 2 * k + 2; ++i) {
                m_x[i] += alpha * m_p[i];
                m_r[i] -= alpha * m_ap[i];
            }
            if (m_prep[k].active) worst = std::max({ worst, glm::length(m_r[2 * k]), glm::length(m_r[2 * k + 1]) * m_lever[k] });
        }
        res.iterations = it + 1;
        res.residual = worst / g;
        if (res.residual <= tolerance) break;
        const double rzNew = precondition(m_r, m_z);
        const float beta = float(rzNew / std::max(m_rz, 1e-300));
        m_rz = rzNew;
        for (size_t i = 0; i < m; ++i) m_p[i] = m_z[i] + beta * m_p[i];
    }
    res.converged = res.residual <= tolerance;
    if (res.converged) m_resume = false; // the next call starts from these forces
    store();
    return res;
}

StressSolver::Load StressSolver::load(uint32_t index) const {
    Load l;
    if (index >= bonds.size()) return l;
    const Bond& b = bonds[index];
    if (b.broken) return l;
    const float area = std::max(b.area, 1e-6f);
    const float s3 = area * std::sqrt(area); // a square joint's side cubed
    const float push = glm::dot(b.force, b.normal);          // > 0: b is held up / pushed away from a
    const float slide = glm::length(b.force - push * b.normal);
    const float twist = std::fabs(glm::dot(b.torque, b.normal));
    const float bend = glm::length(b.torque - glm::dot(b.torque, b.normal) * b.normal);
    const float bending = bend / (s3 / 6.0f);                 // M / section modulus
    l.compression = std::max(push, 0.0f) / area + bending;
    l.tension = std::max(-push, 0.0f) / area + bending;
    l.shear = slide / area + twist / (0.208f * s3);
    const StressLimits& lim = b.limits;
    l.ratio = std::max({ l.compression / std::max(lim.compression, 1e-3f), l.tension / std::max(lim.tension, 1e-3f), l.shear / std::max(lim.shear, 1e-3f) });
    return l;
}

std::vector<uint32_t> StressSolver::overloaded(size_t max, float within) const {
    std::vector<std::pair<float, uint32_t>> over;
    for (uint32_t k = 0; k < bonds.size(); ++k) {
        if (bonds[k].broken || k >= m_prep.size() || !m_prep[k].active) continue;
        const float r = load(k).ratio;
        if (r > 1.0f) over.emplace_back(r, k);
    }
    std::sort(over.begin(), over.end(), [](const auto& x, const auto& y) { return x.first > y.first || (x.first == y.first && x.second < y.second); });
    std::vector<uint32_t> out;
    for (const auto& [r, k] : over) {
        if (out.size() >= max || r < over.front().first * within) break;
        out.push_back(k);
    }
    return out;
}

std::vector<uint8_t> StressSolver::supported() const {
    std::vector<uint8_t> on(nodes.size(), 0);
    std::vector<std::vector<uint32_t>> adj(nodes.size());
    for (const Bond& b : bonds) {
        if (b.broken || b.a >= nodes.size() || b.b >= nodes.size()) continue;
        adj[b.a].push_back(b.b);
        adj[b.b].push_back(b.a);
    }
    std::vector<uint32_t> stack;
    for (uint32_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].anchor) {
            on[i] = 1;
            stack.push_back(i);
        }
    while (!stack.empty()) {
        const uint32_t v = stack.back();
        stack.pop_back();
        for (uint32_t u : adj[v])
            if (!on[u]) {
                on[u] = 1;
                stack.push_back(u);
            }
    }
    return on;
}

} // namespace kke
